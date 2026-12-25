# 05. Veritabanı: `src/Iot26.Server/Data/` ve `Migrations/`

Veritabanı SQLite'tır ve EF Core (Entity Framework Core 10) ile kullanılır. İlk sürümde SQL komutları Dapper ile elle yazılmıştı; 20 Aralık 2026'da EF Core'a geçildi. Şartname "SQL açıkça görünsün diye EF Core yok" diyordu; bu kuraldan bilerek ayrılındı (bkz. 13-ACIK-KONULAR.md).

Dosyalar:

- `IotDbContext.cs`: dört tablo, sütun adları ve indeksler.
- `Entities/`: tablo sınıfları: `Device`, `TelemetryRecord`, `Alarm`, `CommandRecord`.
- `IotDatabase.cs`: bağlantı metni ve EF Core ayarları. Uygulama, testler ve migration aracı aynı ayarı buradan alır.
- `SqliteErrors.cs`: reddedilen bir eklemenin "aynı satır zaten var" hatası olup olmadığını ayırt eder.
- `DatabaseInitializer.cs`: açılışta migration'ları uygulayan servis.
- `IotDbContextDesignTimeFactory.cs`: yalnızca `dotnet ef` aracının kullandığı sınıf.
- `DeviceRepository.cs`, `TelemetryRepository.cs`, `AlarmRepository.cs`, `CommandRepository.cs`: her biri bir tablonun işlemleri.
- `src/Iot26.Server/Migrations/`: `dotnet ef` aracının ürettiği şema adımları.


## Genel yapı

**Dışarıya açık işlevler ilk sürümle aynıdır.** Dört tablo sınıfının adları, işlev adları, parametreleri ve dönüş tipleri değişmedi. Bu yüzden `IngestService`, `DeviceStatusTracker`, `MqttPublisher`, `RetentionWorker` ve API uç noktaları EF Core'a geçişte hiç değişmedi.

**İki ayrı tip grubu vardır:**
- **Tablo sınıfları** (`Data/Entities/`): EF Core'un tabloya eşlediği sınıflar. Yalnızca `Data/` klasörünün içinde kullanılır.
- **Dışarıya verilen tipler**: `DeviceRow`, `TelemetryRow`, `AlarmRow`, `CommandRow`. Uygulamanın geri kalanı, API yanıtları ve canlı akış bunları kullanır.

Tablo sınıfları sorgudan okunduktan sonra her depo sınıfındaki `ToRow` işleviyle dışarıya verilen tipe çevrilir. İki grubun ayrı tutulmasının sebebi: `telemetry` tablosunda `id` sütunu var, ama `TelemetryRow` tipinde yok. Aynı tip kullanılsaydı API yanıtına ve canlı akışa fazladan bir `id` alanı eklenirdi.

**Her işlem kendi `IotDbContext` nesnesini açar.** `DbContext` aynı anda iki iş tarafından kullanılamaz. Bizim tablo sınıflarımız ise tek nesne olarak (`Singleton`) çalışır ve aynı anda birden fazla yerden çağrılır (`IngestWorker`, `OfflineMonitor`, HTTP istekleri). Bu yüzden tablo sınıfları `IotDbContext` nesnesini değil, `IDbContextFactory<IotDbContext>` üretecini alır. Her işlev şöyle başlar:
```csharp
await using IotDbContext db = await contextFactory.CreateDbContextAsync(cancellationToken);
```
`await using`, işlev bitince nesnenin ve bağlantının kapatılmasını sağlar. Microsoft.Data.Sqlite bağlantıları kendi içinde bir havuzda tuttuğu için her işlemde yeni bağlantı açmak pahalı değildir.

**Okumalar izlemesizdir.** Bütün okuma sorgularında `AsNoTracking()` kullanılır. EF Core'un okunan nesneleri değişiklik için izlemesine gerek yoktur; nesneler hemen dışarıya verilen tipe çevrilir.

**Koşullu güncellemeler tek komuttur.** `ExecuteUpdateAsync` ve `ExecuteDeleteAsync` nesneleri belleğe okumadan tek bir `UPDATE` ya da `DELETE` komutu üretir. `Where` koşulu bu komutun içinde kalır. İlk sürümdeki "koşul aynı komutun içinde denetlenir" güvencesi bu yöntemle korunur.


## `IotDbContext`

Dört tabloyu `DbSet` olarak açar: `Devices`, `Telemetry`, `Alarms`, `Commands`.

`OnModelCreating` içinde her tablo ve sütun şartnamedeki adla açıkça eşlenir:
```csharp
telemetry.ToTable("telemetry");
telemetry.Property(t => t.DeviceId).HasColumnName("device_id");
telemetry.HasIndex(t => new { t.DeviceId, t.Ts }).HasDatabaseName("ix_tel_dev_ts");
```
Adları otomatik dönüştüren bir ek paket kullanılmadı; her eşleme kodda görünür.

Özel ayarlar:
- **`devices.id` ve `commands.id`:** `ValueGeneratedNever()`. Kimliği cihaz ya da sunucu verir, veritabanı üretmez.
- **`devices.status`:** `HasDefaultValue("unknown")`. Şemadaki varsayılan değer korunur.
- **`telemetry.id` ve `alarms.id`:** `long` tipinde birincil anahtar. EF Core bunları SQLite'ta `AUTOINCREMENT` olarak oluşturur.
- **`telemetry.vib_rms_g`, `telemetry.current_ma`, `telemetry.temp_c`:** boş olabilir (`double?`). Boş değer sensör arızası demektir. `0` geçerli bir ölçümdür, örneğin fan dururken akım.
- **Tek açık alarm kuralı (`ux_alarm_open`):**
  ```csharp
  alarm.HasIndex(a => new { a.DeviceId, a.Type })
      .IsUnique()
      .HasFilter("ended_at IS NULL")
      .HasDatabaseName(OpenAlarmUniqueIndexName);
  ```
  Bu indeks yalnızca `ended_at` boş olan satırları kapsar (SQLite'ta "kısmi indeks"). Kapanmış alarmlar indekse girmez; aynı cihaz ve türde istendiği kadar kapanmış alarm olabilir. Ama ikinci bir açık alarm eklenmek istenirse SQLite eklemeyi reddeder. İlk sürümde bu kural yalnızca bir SQL komutunun yazılış biçimiyle sağlanıyordu; artık veritabanının kendisi sağlıyor. Şartnamenin şemasında bu indeks yoktur.


## Tablo sınıfları (`Entities/`)

- **`Device`:** `Id`, `FirstSeen`, `LastSeen`, `Status` (varsayılan `"unknown"`), `CalibJson`. Aynı dosyadaki `DeviceStatuses.Unknown` sabiti `"unknown"` değerini tutar.
- **`TelemetryRecord`:** `Id`, `DeviceId`, `Ts`, `Seq`, `VibRmsG`, `CurrentMa`, `TempC`, `Pwm`, `State`.
- **`Alarm`:** `Id`, `DeviceId`, `Type`, `StartedAt`, `EndedAt`, `EndUnknown`, `PeakValue`, `Threshold`.
- **`CommandRecord`:** `Id`, `DeviceId`, `Ts`, `Cmd`, `ParamsJson`.

Hepsi düz sınıflardır; özellikleri `get; set;` biçimindedir, çünkü EF Core okunan değerleri bu özelliklere yazar.


## Şema ve migration

Şema artık bir `.sql` dosyasında değil, `src/Iot26.Server/Migrations/` klasöründeki migration'lardadır. İlk migration `20261220174356_InitialCreate` adını taşır ve `dotnet ef migrations add InitialCreate` komutuyla üretildi.

Bu migration'ın ürettiği SQL, ilk sürümdeki `schema.sql` ile aynı tabloları, sütunları ve iki indeksi oluşturur. İki fark vardır:
- `ux_alarm_open` benzersiz kısmi indeksi.
- `__EFMigrationsHistory` tablosu. EF Core hangi migration'ların bu veritabanına uygulandığını burada tutar.

İkinci migration `20261223234738_AllowMissingSensorValues` (24 Aralık 2026), `telemetry` tablosundaki üç ölçüm sütununu boş olabilir yapar. SQLite var olan bir sütunun bu özelliğini değiştiremediği için EF Core tabloyu yeni tanımla baştan kurar, satırları ona kopyalar ve eski tabloyu siler. Bu sırada logda bir kez "cannot be executed in a transaction" uyarısı görünür. Sebebi, EF Core'un tabloyu kopyalarken yabancı anahtar denetimini kapatan `PRAGMA foreign_keys` komutudur; bu şemada yabancı anahtar yoktur ve komutun bir etkisi olmaz. Migration, 2744 ölçüm içeren gerçek veritabanının kopyasında denendi: satır sayısı, değerlerin toplamları ve indeksler aynı kaldı.

Üçüncü migration `20261224004116_AddAlarmEndUnknown` (24 Aralık 2026), `alarms` tablosuna `end_unknown` sütununu ekler. Değer 1 ise cihaz alarmın bittiğini bildirmemiştir ve gerçek bitiş zamanı bilinmez. Var olan alarmlarda değer 0 olur. SQLite sütunu tabloyu baştan kurmadan ekler; satırlar ve indeksler değişmez. Gerçek veritabanına uygulandı: 45 alarm ve 2744 ölçüm aynı kaldı.

Dördüncü migration `20261224013052_RemoveOfflineAlarms` (24 Aralık 2026), `type` değeri `offline` olan alarmları siler. Çevrimdışı olmak artık alarm olarak kaydedilmediği için bu satırları kapatacak kod kalmadı; durmaları hâlinde sonsuza kadar açık görünürlerdi. Tablonun yapısı değişmez. Silinen satırlar geri getirilemez; gerçek veritabanının yedeği migration'dan önce alındı.

Üretilen SQL'i görmek için depo kök klasöründe:
```
dotnet tool run dotnet-ef migrations script --project src/Iot26.Server
```

İleride şema değişirse: tablo sınıfı ya da `OnModelCreating` değiştirilir, sonra `dotnet tool run dotnet-ef migrations add <Ad> --project src/Iot26.Server --output-dir Migrations` ile yeni bir migration üretilir. Uygulama açılışta onu kendisi uygular.

`dotnet-ef` aracı depoya yerel araç olarak kuruludur; sürümü kök klasördeki `dotnet-tools.json` dosyasında yazılıdır (10.0.16). Başka bir bilgisayarda bir kez `dotnet tool restore` çalıştırmak yeterlidir.


## `IotDatabase`

Statik sınıftır. Bağlantı ayarlarının tek kaynağıdır.

- **`ResolvePath(dbPath, contentRootPath)`:** Ayardaki yol göreli ise uygulamanın içerik klasörüne göre tam yola çevirir. Dosyanın klasörü yoksa oluşturur; klasör yoksa SQLite dosyayı oluşturamaz. `dotnet run` ile içerik klasörü `src/Iot26.Server` olduğu için veritabanı `src/Iot26.Server/data/iot.db` olur.
- **`BuildConnectionString(fullPath)`:** `Data Source=<yol>;Cache=Shared`.
- **`Configure(options, connectionString)`:** EF Core ayarları:
  - `UseSqlite(connectionString)`.
  - `AddInterceptors(BusyTimeoutInterceptor)`: EF Core her bağlantıyı açtıktan sonra `SqliteBusyTimeoutInterceptor` sınıfını çağırır. Bu sınıf `PRAGMA busy_timeout=5000;` çalıştırır. Bu ayar bağlantıya özeldir, bu yüzden her açılışta yeniden yapılır. Başka bir bağlantı o anda yazıyorsa bu bağlantı hata vermek yerine 5 saniyeye kadar bekler.
  - `ConfigureWarnings(...)`: EF Core'un iki olayı (`SaveChangesFailed` ve `CommandError`) "hata" yerine "Debug" düzeyinde loglanır. Sebep: `DeviceRepository`, aynı cihazı iki işin aynı anda eklemesi durumunda reddedilen eklemeyi yakalar ve güncellemeye geçer; bu normal bir durumdur. EF Core reddi istisna fırlatmadan önce kendisi "hata" düzeyinde loglar ve ayar yapılmasaydı loglarda yanlış hata satırları görünürdü. Yakalanmayan gerçek bir veritabanı hatası kaybolmaz; istisna çağıran koda ulaşır ve `IngestWorker` onu yığın bilgisiyle loglar.

`Program.cs` bu sınıfı şöyle kullanır:
```csharp
builder.Services.AddDbContextFactory<IotDbContext>((services, options) =>
{
    StorageOptions storage = services.GetRequiredService<IOptions<StorageOptions>>().Value;
    string contentRoot = services.GetRequiredService<IHostEnvironment>().ContentRootPath;
    string databasePath = IotDatabase.ResolvePath(storage.DbPath, contentRoot);
    IotDatabase.Configure(options, IotDatabase.BuildConnectionString(databasePath));
});
```


## `DatabaseInitializer`

`IHostedService`. Diğer bütün arka plan servislerinden önce kaydedildiği için tablolar hazır olmadan hiçbir servis veritabanına yazmaz (bkz. 01-MIMARI.md, açılış sırası). `StartAsync` sırasıyla:
1. `db.Database.MigrateAsync()`: bu veritabanına henüz uygulanmamış migration'ları uygular. Boş bir dosyada bütün tabloları oluşturur; güncel bir veritabanında hiçbir şey yapmaz.
2. `PRAGMA journal_mode=WAL;`: WAL kipinde bir bağlantı yazarken diğerleri okumaya devam edebilir. Bu ayar dosyaya kaydedilir.
3. Veritabanı dosyasının yolunu loglar.

İlk sürümün `schema.sql` dosyasıyla oluşturulmuş bir veritabanında `MigrateAsync` "tablo zaten var" hatası verir, çünkü o dosyada `__EFMigrationsHistory` tablosu yoktur. Geçiş sırasında taşınacak veri yoktu; bütün deneme veritabanları geçici klasördeydi.


## `IotDbContextDesignTimeFactory`

Yalnızca `dotnet ef migrations add` komutu kullanır. Bu sınıf olmasaydı araç `IotDbContext` nesnesini oluşturmak için `Program.cs`'i çalıştırırdı; o da MQTT şifresi gibi ayarları isterdi. Migration üretmek için veritabanına bağlanılmadığından buradaki dosya adı (`design-time.db`) yalnızca biçim içindir.


## `SqliteErrors.IsDuplicateRow`

`DbUpdateException` hatasının içindeki SQLite hatasına bakar. Ayrıntılı hata kodu `1555` (birincil anahtar ihlali) ya da `2067` (benzersiz indeks ihlali) ise `true` döner. Bu, eklenmek istenen satırın bir eşinin veritabanında zaten olduğu anlamına gelir. `DeviceRepository` ve `AlarmRepository` bu durumu yakalar ve normal akışın bir parçası olarak işler.


## `DeviceRepository`

EF Core'da "satır varsa güncelle, yoksa ekle" işini tek komutta yapan bir karşılık yoktur. İlk sürümde bu iş `INSERT ... ON CONFLICT DO UPDATE` ile tek komutta yapılıyordu. Artık dört yazma işlevi bunu `UpdateOrInsertAsync` yardımcısıyla üç adımda yapar:

1. `updateExisting` ile cihazın satırı güncellenir (`ExecuteUpdateAsync`). Bir satır değiştiyse iş biter.
2. Hiç satır değişmediyse cihaz tabloda yoktur; `createNew` ile oluşturulan satır eklenir (`SaveChangesAsync`).
3. 1. ve 2. adım arasında başka bir iş aynı cihazı eklediyse ekleme birincil anahtar yüzünden reddedilir (`SqliteErrors.IsDuplicateRow`). Bu durumda eklenemeyen nesne izlemeden çıkarılır ve güncelleme bir kez daha yapılır.

Adımlar ayrı komutlardır, ama birincil anahtar aynı kimlikle ikinci bir satırı engellediği için cihaz iki kez eklenmez. Uygulamada yeni cihazı yalnızca `IngestWorker` eklediği için 3. adıma pratikte hiç gelinmemesi beklenir. Adım yine de doğruluk için yazıldı.

`last_seen` değeri hiçbir durumda geriye gitmez. Güncellemede şu ifade kullanılır; EF Core bunu SQL'de `CASE WHEN` olarak yazar:
```csharp
.SetProperty(d => d.LastSeen, d => d.LastSeen > seenAtMs ? d.LastSeen : seenAtMs)
```

İşlevler:
- **`MarkSeenAsync(deviceId, seenAtMs)`:** `last_seen` değerini ilerletir; cihaz yoksa ekler. Ardından cihazın durumunu ayrı bir sorguyla okuyup döndürür. İlk sürümde durum aynı komutta `RETURNING status` ile geliyordu.
- **`SetOnlineAsync(deviceId, atMs)`:** Durumu `online` yapar ve `last_seen` değerini ilerletir.
- **`SetOfflineAsync(deviceId, atMs)`:** Durumu `offline` yapar. `last_seen` değiştirilmez; `offline` mesajını cihaz değil broker gönderir ya da kararı sunucu verir.
- **`SetCalibAsync(deviceId, calibJson, atMs)`:** `calib_json` değerini yazar ve `last_seen` değerini ilerletir.
- **`TrySetOfflineIfSilentAsync(deviceId, silentBeforeMs)`:** Tek bir `ExecuteUpdateAsync`:
  ```csharp
  db.Devices
      .Where(d => d.Id == deviceId && d.Status == StatusValues.Online && d.LastSeen < silentBeforeMs)
      .ExecuteUpdateAsync(setters => setters.SetProperty(d => d.Status, StatusValues.Offline), ...);
  ```
  Değişen satır sayısı 1 ise `true` döner. Koşul `UPDATE` komutunun içinde olduğu için, denetim ile yazma arasında yeni bir telemetri gelirse cihaz yanlışlıkla çevrimdışı yapılmaz.
- **`GetSilentOnlineDevicesAsync`, `GetAllAsync`, `GetAsync`:** İzlemesiz okumalar. `GetAllAsync` kimliğe göre sıralar.


## `TelemetryRepository`

- **`InsertAsync(row)`:** Bir `TelemetryRecord` ekler.
- **`GetRangeAsync(deviceId, fromMs, toMs, limit)`:** Aralıktaki ölçümleri `ts` ve `id` alanlarına göre yeniden eskiye sıralar, ilk `limit` kadarını alır, sonra listeyi ters çevirip eskiden yeniye döndürür. Aralıkta limitten fazla ölçüm varsa en yenileri döner, çünkü panel son durumu göstermek ister. Aynı `ts` değerine sahip iki satır olabileceği için `id` de sıralamaya eklenir.
- **`GetMinuteAveragesAsync(deviceId, fromMs, toMs, limit)`:** Ölçümleri dakika dakika ortalar:
  ```csharp
  .GroupBy(t => t.Ts / MillisecondsPerMinute)
  .Select(minute => new
  {
      MinuteNumber = minute.Key,
      VibRmsG = minute.Average(t => t.VibRmsG),
      CurrentMa = minute.Average(t => t.CurrentMa),
      TempC = minute.Average(t => t.TempC),
      Pwm = minute.Average(t => t.Pwm),
  })
  ```
  `t.Ts / 60000` tam sayı bölmesidir; aynı dakikaya düşen ölçümler aynı dakika numarasını alır. Dönen satırın `ts` değeri o dakikanın başlangıcıdır (`MinuteNumber * 60000`), `seq` ve `state` boştur.
  - Ortalama PWM C# tarafında tam sayıya yuvarlanır. `MidpointRounding.AwayFromZero` kullanılır: 0,5 yukarı yuvarlanır, ilk sürümdeki SQLite `ROUND` işlevi gibi. .NET'in varsayılanı 0,5'i en yakın çift sayıya yuvarlar.
- **`GetSummariesAsync(deviceId, fromMs, toMs, bucketMs)`:** Panelin geçmiş grafiği için. Aralığı `bucketMs` uzunluğundaki dilimlere ayırır (`GROUP BY ts / bucketMs`) ve her dilim için bir `TelemetrySummaryRow` döndürür: ilk ve son ölçümün zamanı, her kanalın en düşük, ortalama ve en yüksek değeri (`ValueSummary`). Yalnızca ortalama dönseydi birkaç saniye süren bir alarmın tepe değeri uzun aralıkta kaybolurdu. Ölçüm olmayan dilim için satır dönmez. Bir haftalık yapay veride (604.800 ölçüm) en uzun sorgu yaklaşık 1 saniye sürdü.
- **`GetLatestAsync(deviceId)`:** En son ölçüm. `(device_id, ts)` indeksini kullanır.
- **`DeleteOlderThanAsync(cutoffMs)`:** `ExecuteDeleteAsync` ile tek bir `DELETE` komutu. Silinen satır sayısını döndürür.


## `AlarmRepository`

**`OpenOrRaisePeakAsync(deviceId, type, startedAtMs, value, threshold)`:** Aynı türde açık alarm yoksa yeni alarm açar, varsa yalnızca tepe değerini yükseltir. `(alarm, created)` döndürür. Açık alarm önce okunur, sonra eklenir ya da güncellenir. Alarmları yalnızca `IngestService` değiştirdiği ve mesajlar birer birer işlendiği için okuma ile yazma arasında başka bir iş araya giremez. İlk sürümde "offline" alarmını `OfflineMonitor` de açabildiği için burada bir yeniden deneme döngüsü vardı; o alarm kaldırılınca döngüye gerek kalmadı.

**`CloseOpenAsync(deviceId, type, endedAtMs)`:** Açık alarmı kapatır ve kapatılan alarmı döndürür. Açık alarm yoksa `null`. Adımlar:
1. Açık alarmın kimliğini bulur.
2. O alarmı kapatır:
   ```csharp
   db.Alarms
       .Where(a => a.Id == openAlarmId && a.EndedAt == null)
       .ExecuteUpdateAsync(setters => setters
           .SetProperty(a => a.EndedAt, a => (long?)(a.StartedAt > endedAtMs ? a.StartedAt : endedAtMs)), ...);
   ```
   "Hâlâ açık" koşulu komutun içindedir; arada başka bir iş kapattıysa hiçbir satır değişmez ve `null` döner. Bitiş zamanı olarak başlangıç ile verilen zamanın büyüğü yazılır: başlangıç cihaz saatinden, bitiş sunucu saatinden gelebilir ve aradaki küçük fark yüzünden eksi süreli alarm oluşmamalı.
3. Kapatılan alarmı okuyup döndürür. İlk sürümde bu satır aynı komutta `RETURNING` ile geliyordu.

**`CloseWithUnknownEndAsync(deviceId, type, startedBeforeMs, closedAtMs)`:** Bitiş mesajı gelmeyecek alarmları kapatır ve kapatılanları döndürür. Yalnızca `startedBeforeMs` anından önce başlamış açık alarmlar kapatılır. `type` boşsa cihazın bütün açık alarmlarına bakılır. `ended_at` sütununa kaydın kapatıldığı an, `end_unknown` sütununa 1 yazılır. Ne zaman çağrıldığı 04-MESAJ-ISLEME.md içinde.

**`RaisePeaksFromTelemetryAsync(deviceId, vibRmsG, currentMa, tempC)`:** Her alarm türü için ayrı bir `ExecuteUpdateAsync` çalışır (`RaisePeakAsync` yardımcısı): titreşim alarmı `vib_rms_g` ile, akım alarmı `current_ma` ile, sıcaklık alarmı `temp_c` ile karşılaştırılır. Yalnızca yeni değer eski tepe değerinden büyükse yazılır. Ölçüm boşsa (sensör arızalıysa) o tür için komut çalışmaz. Güncellenen alarm sayılarının toplamını döndürür. İlk sürümde üç tür tek bir `CASE` komutundaydı; okunması kolay olsun diye üç kısa komuta bölündü.

**`ListAsync(deviceId, activeOnly, limit, fromMs, toMs)`:** Alarmları başlangıç zamanına (eşitlikte `id` değerine) göre yeniden eskiye sıralı döndürür. `activeOnly` doğruysa sorguya `EndedAt == null` koşulu eklenir. `fromMs` ve `toMs` verilirse yalnızca bir kısmı bile o aralığa denk gelen alarmlar döner; açık alarm sonraki bütün aralıklara girer.

**`OpenAlarm(db, deviceId, type)` (özel):** Cihazın verilen türdeki açık alarmını seçen sorgu. Yukarıdaki işlevlerin hepsi bu sorguyu kullanır.


## Kesintileri ölçümlerden bulmak

Cihazın ne zaman veri göndermediği ayrı bir tabloda tutulmaz. Art arda iki ölçüm arasındaki süreden bulunur. Aşağıdaki sorgu 3 saniyeden uzun boşlukları listeler:
```sql
SELECT device_id,
       datetime(previous_ts / 1000, 'unixepoch', 'localtime') AS last_before,
       datetime(ts / 1000, 'unixepoch', 'localtime')          AS first_after,
       (ts - previous_ts) / 1000.0                            AS gap_seconds,
       (seq - previous_seq) * 1000 < ts - previous_ts - 2000  AS restarted
FROM (SELECT device_id, ts, seq,
             LAG(ts)  OVER (PARTITION BY device_id ORDER BY ts, id) AS previous_ts,
             LAG(seq) OVER (PARTITION BY device_id ORDER BY ts, id) AS previous_seq
      FROM telemetry)
WHERE ts - previous_ts > 3000
ORDER BY ts DESC;
```
`restarted` 1 ise ölçüm numarası (`seq`) geçen süre kadar artmamıştır, yani cihaz yeniden başlamıştır. 0 ise cihaz çalışmaya devam etmiş, yalnızca bağlantı kopmuş ve o sıradaki birkaç ölçüm kaybolmuştur.

Bilinen sınır: Bağlantı koptuğunda cihaz ölçmeye devam ediyorsa ölçümleri saklar ve bağlanınca gönderir. O zaman veride boşluk kalmaz ve kopma bu sorguda görünmez ya da olduğundan kısa görünür. Kopmanın kendisi sunucu logunda yazar ("Cihaz sessiz kaldı, çevrimdışı sayıldı").


## `CommandRepository`

Tek işlevi `InsertAsync`: bir `CommandRecord` ekler.


## İncelerken bakılacaklar

- **Tek komuttan çok komuta geçen yerler:** `MarkSeenAsync` (güncelleme, gerekirse ekleme, sonra durum okuma), `OpenOrRaisePeakAsync` ve `CloseOpenAsync`. `MarkSeenAsync` işlevinin doğruluğu birincil anahtara ve `UPDATE` komutundaki koşullara dayanıyor. Alarm işlevlerininki ise alarmları tek bir işin, sırayla değiştirmesine dayanıyor; başka bir iş alarm yazmaya başlarsa bu işlevler yeniden düşünülmeli.
- **Bir telemetri mesajı daha çok komut çalıştırır:** ölçüm ekleme, `last_seen` güncelleme, durum okuma ve üç tepe değer güncellemesi. Her bağlantıdaki `busy_timeout` ayarı sayılmazsa ilk sürümde aynı iş üç komuttu, şimdi altı komut. Saniyede bir mesaj gönderen birkaç cihaz için bu sorun değildir.
- **`Cache=Shared`:** Şartname bu bağlantı ayarını istiyor. Microsoft'un belgeleri paylaşımlı önbellek kipini önermiyor; bu kipte kilit çakışması "meşgul" yerine "kilitli" hatası olarak gelir. Microsoft.Data.Sqlite bu durumda da komutu yeniden dener. Denemelerde kilit hatası görülmedi, ama yoğun yükte sınanmadı.
- **`DeleteOlderThanAsync`:** `ts` sütununda tek başına bir indeks yok. Silme saatte bir bütün tabloyu tarar. Çok sayıda cihazda yavaşlarsa `ts` üzerine indeks eklenebilir; bunun için yeni bir migration gerekir.
- **EF Core'un kendi logları:** `appsettings.json` içinde `Microsoft.EntityFrameworkCore` için log düzeyi `Warning` yapıldı. Yapılmasaydı EF Core çalıştırdığı her SQL komutunu bilgi düzeyinde loglardı ve her telemetri mesajı log'a birkaç satır eklerdi. Bir sorgunun ürettiği SQL'i görmek gerekirse bu düzey geçici olarak `Information` yapılabilir.
