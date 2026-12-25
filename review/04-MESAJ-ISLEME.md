# 04. Mesaj İşleme: `src/Iot26.Server/Ingest/`

Bu klasör, kuyruğa bırakılan bir mesajın denetlenip veritabanına yazılmasını ve iş kurallarının uygulanmasını içerir. Beş dosya vardır:

- `IngestQueue.cs`: MQTT ile mesaj işleme arasındaki kuyruk.
- `IngestWorker.cs`: kuyruktan okuyan arka plan servisi.
- `PayloadValidator.cs`: JSON'u okuyan ve değerleri denetleyen işlevler.
- `IngestService.cs`: mesaj türüne göre iş kuralları.
- `DeviceStatusTracker.cs`: çevrimiçi/çevrimdışı geçişleri.


## `IngestQueue`

`Channel<IncomingMessage>` nesnesini ve atılan mesaj sayacını içerir.

```csharp
var options = new BoundedChannelOptions(Capacity)        // Capacity = 10_000
{
    FullMode = BoundedChannelFullMode.DropOldest,
    SingleReader = true,
};
_channel = Channel.CreateBounded<IncomingMessage>(options, _ => Interlocked.Increment(ref _droppedCount));
```

- Kuyruk doluyken yeni mesaj gelirse en eski mesaj atılır. Canlı izlemede yeni ölçüm eskisinden daha değerlidir.
- `CreateBounded` işlevinin ikinci parametresi, bir mesaj atıldığında çağrılan işlevdir. Burada sayaç bir artırılır. `DropOldest` kipinde `TryWrite` her zaman `true` döndürdüğü için atılan mesajı saymanın tek yolu budur.
- `SingleReader = true`: kuyruğu yalnızca `IngestWorker` okur. Bu bilgi, kuyruğun iç işleyişini biraz hızlandırır.
- `Writer`, `Reader` ve `DroppedCount` dışarı açıktır.


## `IngestWorker`

`BackgroundService`. Kuyruktan `await foreach` ile okur ve her mesajı `IngestService.HandleAsync` işlevine verir.

- Bir mesajda istisna oluşursa hata loglanır ve sonraki mesaja geçilir.
- Uygulama kapanırken oluşan `OperationCanceledException` beklenen bir durumdur, yutulur.
- Tek okuyucu olduğu için mesajlar geliş sırasıyla, birer birer işlenir. Aynı cihazın iki mesajı asla aynı anda işlenmez.


## `PayloadValidator`

Statik bir sınıftır. Dört işlevin hepsi aynı biçimdedir:
```csharp
bool TryParseXxx(byte[] payload, out XxxPayload? value, out string? error)
```
Ya geçerli nesneyi döndürür ya da reddetme sebebini Türkçe bir cümleyle döndürür. Hiçbir işlev istisna fırlatmaz.

Ortak yardımcı `TryDeserialize<T>`: `JsonSerializer.Deserialize` çağrısını `try/catch (JsonException)` içine alır. Bozuk JSON ve yanlış tipteki alan (sayı yerine metin gibi) bu yoldan reddedilir. Sonuç `null` ise (içerik `null` metniyse) "mesaj boş" sebebiyle reddeder.

### `TryParseTelemetry`

- **Zorunlu alanlar:** `vib_rms_g`, `current_ma`, `temp_c`, `state`. Biri eksikse sebep olarak alan adı yazılır.
- **Arızalı sensör:** Adı `sensor_faults` listesinde olan sensörün değeri zorunlu değildir ve aralık denetiminden geçmez. Mesajda bir değer varsa boşaltılır, çünkü cihaz yazılımının 24 Aralık 2026'dan önceki sürümleri sensör koptuktan sonra da son geçerli değeri gönderiyordu. Bu işlevden sonra boş bir ölçüm her zaman "sensör arızalı" demektir.
- **`sensor_faults`:** varsa yalnızca `vibration`, `current` ve `temperature` içerebilir. Tanınmayan bir ad mesajın reddedilmesine yol açar; böylece bir yazım hatası arızayı gizlemez.
- **`vib_rms_g`:** sonlu sayı (NaN ve sonsuz değil) ve sıfır ya da pozitif. RMS değeri negatif olamaz. Şartnamede bu kural yazmıyordu; eklendi.
- **`current_ma`:** sonlu ve sıfır ya da pozitif.
- **`temp_c`:** sonlu ve -50 ile 250 arasında (uçlar dahil).
- **`state`:** `calibrating`, `normal`, `warning`, `alarm` değerlerinden biri.
- **İsteğe bağlı alanlar:** `seq` varsa negatif olamaz, `ts` varsa negatif olamaz, `pwm` varsa 0 ile 100 arasında olmalı.
- **Fazladan alanlar:** Tanınmayan alanlar (örneğin `rssi`) yok sayılır, mesaj reddedilmez.

### `TryParseAlarm`

- `type`: `vibration`, `current`, `temperature`.
- `event`: `start` ya da `end`.
- `value` ve `threshold` isteğe bağlıdır; varsa sonlu olmalı.
- `ts` varsa negatif olamaz.

### `TryParseCalib`

- `vib.threshold`, `current.threshold`, `temp.threshold` zorunludur. Panel eşik çizgisini çizmek için üçüne de ihtiyaç duyar.
- Her kanaldaki `mean`, `std`, `threshold` varsa sonlu olmalı.

### `TryParseStatus`

Durum mesajı JSON değil, düz metindir.
- İçerik UTF-8 olarak çözülür. Kodlayıcı `throwOnInvalidBytes: true` ile oluşturulur; geçersiz baytlarda sessizce `?` üretmek yerine hata verir ve mesaj reddedilir.
- Baştaki ve sondaki boşluklar atılır.
- Sonuç tam olarak `online` ya da `offline` olmalı. Büyük harf (`ONLINE`) ya da tırnaklı (`"online"`) değerler reddedilir.


## `IngestService`

MQTT'yi bilmeyen iş kuralları sınıfı. Kurucusu dört veritabanı sınıfından üçünü (`DeviceRepository`, `TelemetryRepository`, `AlarmRepository`), `DeviceStatusTracker`, `LiveHub` ve logger alır.

**`IngestResult` (enum):** `HandleAsync` işlevinin sonucu. `Accepted` (işlendi), `Rejected` (bozuk olduğu için reddedildi), `Ignored` (sunucunun işlemediği tür, örneğin `cmd`). Testler mesajın kabul edilip edilmediğini buradan okur.

**`HandleAsync`:** Mesaj türüne göre dört işlevden birini çağırır.

**`EarliestTrustedDeviceTimestampMs = 1_577_836_800_000`** (1 Ocak 2020 00:00 UTC) ve **`ResolveTimestamp(deviceTs, receivedAtMs)`:**
```csharp
deviceTimestampMs is long ts && ts >= EarliestTrustedDeviceTimestampMs ? ts : receivedAtMs;
```
Saatini alamamış bir cihaz açılıştan beri geçen süreyi gönderebilir (projenin ESP32 yazılımı bu durumda `0` gönderir); bu değer 1970 yılına denk gelir. Böyle bir ölçüm 1970 tarihiyle kaydedilseydi grafikte görünmez ve saklama servisi onu hemen silerdi. Şartname yalnızca `0` ya da eksik değer için alış zamanını istiyordu; 2020 sınırı eklendi.

### `HandleTelemetryAsync`

Sırasıyla:
1. `PayloadValidator.TryParseTelemetry`. Geçersizse `LogRejected` ve `Rejected`.
2. Bir `TelemetryRow` oluşturur. Arızalı sensörün ölçümü boş kalır, `0` yapılmaz.
3. `CheckSequence(row)` ve `LogSensorFaultChange(deviceId, sensorFaults)`. Birincisi paket kaybını ve cihazın yeniden başladığını bulur. İkincisi arızalı sensörler değiştiğinde tek bir log satırı yazar ("Sensör arızası: esp32-01 vibration" ya da "Sensör arızası bitti: esp32-01"). Arıza sürerken her saniye yazmaz.
4. `telemetry.InsertAsync(row)`.
5. `devices.MarkSeenAsync(deviceId, receivedAtMs)`. Bu işlev cihazın güncel durumunu döndürür.
6. Durum `online` değilse `statusTracker.SetOnlineAsync`. Bu adım şartnamede yoktu. Eklenmeseydi, kısa bir ağ kesintisinde `OfflineMonitor` cihazı çevrimdışı yaptıktan sonra cihaz yeniden bağlanmadan veri göndermeye devam ettiğinde panel veri akarken "Çevrimdışı" gösterirdi. Durum mesajı hiç göndermeyen bir cihaz da (`unknown`) ilk telemetrisinde çevrimiçi olur.
7. `CloseAlarmsWithLostEndAsync`: bitiş mesajı artık gelmeyecek alarmları kapatır (aşağıda anlatılıyor). Bu adım tepe değerlerden önce yapılır; sıra ters olsaydı yeniden başlayan cihazın ilk ölçümü eski alarmın tepe değerini yükseltebilirdi.
8. `alarms.RaisePeaksFromTelemetryAsync(deviceId, vib, current, temp)`. Boş ölçümün alarmına dokunulmaz.
9. `liveHub.Publish("telemetry", deviceId, row)`.

Bu adımlar ayrı veritabanı bağlantılarıyla ve bir işlem (transaction) içine alınmadan çalışır. Sunucu adımların ortasında kapanırsa, örneğin ölçüm yazılıp `last_seen` güncellenmemiş olabilir.

### `HandleAlarmAsync`

1. `PayloadValidator.TryParseAlarm`.
2. `ResolveTimestamp` ile olay zamanını belirler.
3. `devices.MarkSeenAsync`.
4. Mesaj, cihazın bir önceki alarm mesajıyla birebir aynıysa tekrardır; bilgi logu yazılır ve atlanır (`IsRepeatedAlarmMessage`).
5. Olay `start` ise:
   - Aynı türde, bu alarmdan önce başlamış bir açık alarm varsa "bitişi bilinmiyor" olarak kapatılır (`CloseWithUnknownEndAsync`). Cihaz, süren bir alarmın bitişini bildirmeden aynı türde yeni alarm başlatmaz; böyle bir açık alarmın bitiş mesajı kaybolmuştur.
   - Sonra `alarms.OpenOrRaisePeakAsync` çağrılır. Açık alarm yoksa yenisi açılır ve uyarı logu yazılır. Başlangıç zamanı aynı olan açık alarm varsa yenisi açılmaz, yalnızca değer daha büyükse tepe değeri güncellenir ve bilgi logu yazılır. İki durumda da alarm canlı akışa gönderilir.
6. Olay `end` ise `alarms.CloseOpenAsync`. Açık alarm yoksa (sunucu, alarmın başladığı sırada kapalıysa başlangıç mesajını hiç almamış olabilir) bilgi logu yazılır ve hiçbir şey değişmez.

### `IsRepeatedAlarmMessage`

Alarm mesajları QoS 1 ile gelir. QoS 1'de aynı mesaj birden fazla kez teslim edilebilir. Cihaz bir olayın onayını almadan sıradakini göndermez; bu yüzden tekrar her zaman aslının hemen arkasından gelir. İşlev her cihazın son alarm mesajını bellekte tutar ve yeni mesajı onunla karşılaştırır. `AlarmPayload` bir `record` olduğu için `==` bütün alanları karşılaştırır.

Neden başlangıç zamanını karşılaştırmak yetmiyor: Cihaz saatini henüz bilmiyorsa mesajda zaman yoktur ve yerine alış zamanı yazılır. Aynı mesajın iki teslimi iki farklı zaman alır. 24 Aralık 2026'da kartta bu yüzden 0 saniyelik fazladan bir titreşim alarmı kaydedildi; işlev o denemeden sonra eklendi. Aynı gün cihaz yazılımı da düzeltildi: olayın zamanını kendisi yazıyor ve aynı olayı gereksiz yere iki kez göndermiyor.

### `HandleStatusAsync`

1. `PayloadValidator.TryParseStatus`.
2. `online` ise `statusTracker.SetOnlineAsync`.
3. `offline` ise uyarı logu ve `statusTracker.SetOfflineAsync`.

### `HandleCalibAsync`

1. `PayloadValidator.TryParseCalib`.
2. Okunan nesneyi `JsonSerializer.Serialize(payload, Json.Options)` ile yeniden JSON'a çevirir. Gelen metin olduğu gibi saklanmaz; böylece veritabanında yalnızca tanınan alanlar ve geçerli JSON bulunur.
3. `devices.SetCalibAsync`.
4. `liveHub.Publish("calib", deviceId, payload)`.

### `CheckSequence`

Her cihazın `seq` taşıyan son ölçümü bellekte bir `ConcurrentDictionary<string, TelemetryRow>` içinde tutulur. Sunucu yeniden başlayınca bu bilgi kaybolur.
- Yeni değer öncekinden küçükse cihaz yeniden başlamıştır: "Cihaz yeniden başlamış" bilgi logu yazılır ve yeniden başlamadan önceki son ölçüm döndürülür. Diğer durumlarda işlev boş döner.
- Yeni değer öncekinin bir fazlasından büyükse: "Telemetri paketi kaybı" uyarı logu, eksik paket sayısıyla.
- Aynı değer tekrar gelirse log yazılmaz.

Mesajı reddetmez.

### `CloseAlarmsWithLostEndAsync`

Cihaz süren alarmlarını ve henüz göndermediği mesajları yalnızca RAM'de tutar. Alarm sürerken yeniden başlarsa (RST ya da elektrik kesintisi) o alarmın bitiş mesajını hiç göndermez. Bu işlev 24 Aralık 2026'da eklendi. Önceden böyle bir alarm, cihaz "normal" durumda çalışırken bile panelde "Sürüyor" görünüyordu ve aynı türdeki sonraki alarm ayrı kaydedilmiyordu.

İki denetim yapar:
1. **Cihaz yeniden başlamış (`seq` küçülmüş):** Bundan önce başlamış alarmlar hemen kapatılır. Yeniden başladıktan sonra oluşan bir alarmın mesajı ilk ölçümden önce gelebilir; o alarm, yeniden başlamadan önceki son ölçümden sonra başladığı için kapatılmaz.
2. **Cihaz 15 saniyedir "alarm" durumu bildirmiyor (`AlarmEndGracePeriodMs`):** Süren alarmı yoktur; açık kalmış alarmlar kapatılır. `seq` değerinin yetmediği durumlar içindir:
   - Sunucu da yeniden başlamıştır ve önceki `seq` değerini bilmiyordur.
   - Cihaz yeniden başlamadan önce çok kısa çalışmıştır. İkinci açılışta bağlanması daha uzun sürerse gönderdiği ilk `seq` öncekinden küçük olmaz.
   - Bitiş mesajı sunucu kapalıyken gönderilmiştir. Sunucu temiz oturumla bağlandığı için broker bu mesajı saklamaz.

Neden 15 saniye: Cihaz önce "normal" durumlu ölçümü, hemen ardından bitiş mesajını gönderir. Broker onayı gelmezse mesajı 10 saniye sonra yeniden gönderir. Süre bu yeniden denemeyi de kapsar.

Süre, sunucunun saatiyle değil ölçümlerin zaman damgasıyla hesaplanır. Bağlantı kopukken saklanan ölçümler sonradan gelir ve kopukluk sırasında başlamış bir alarmdan öncesine ait olabilir; bu ölçümler o alarmı kapatmaz.

### `CloseWithUnknownEndAsync`

Kapatma işini yapan ortak işlev. `alarms.CloseWithUnknownEndAsync` ile alarmları kapatır, her biri için sebebiyle birlikte uyarı logu yazar ve alarmı canlı akışa gönderir. Örnek log: "Alarm, bitiş mesajı gelmeden kapatıldı: esp32-01 vibration. Sebep: cihaz yeniden başladı."


## `DeviceStatusTracker`

Çevrimiçi/çevrimdışı geçişleri hem `IngestService` hem `OfflineMonitor` tarafından yapıldığı için tek sınıfta toplandı.

**`SetOnlineAsync(deviceId, atMs)`:**
1. `devices.SetOnlineAsync`: durum `online`, `last_seen` güncellenir.
2. Canlı akışa `status` olayı gönderilir.

**`SetOfflineAsync(deviceId, atMs)`:**
1. `devices.SetOfflineAsync`: durum `offline`. `last_seen` değiştirilmez, çünkü `offline` mesajını cihaz değil broker gönderir.
2. Canlı akışa `status` olayı gönderilir.

**`MarkSilentDevicesOfflineAsync(silentBeforeMs)`:** `OfflineMonitor`'ün her turda çağırdığı işlev.
1. `devices.GetSilentOnlineDevicesAsync(silentBeforeMs)`: durumu `online` ve son mesajı sınırdan eski cihazların listesi.
2. Her cihaz için `devices.TrySetOfflineIfSilentAsync`. Liste alındıktan sonra cihazdan yeni mesaj gelmişse bu işlev koşulu yeniden denetler, hiçbir şey değiştirmez ve `false` döner; o cihaz atlanır.
3. Durum değiştiyse uyarı logu yazılır ve canlı akışa `status` olayı gönderilir.
4. Çevrimdışı yapılan cihaz sayısını döndürür.

Çevrimdışı olmanın neden alarm olarak kaydedilmediği 01-MIMARI.md bölüm 6'da.

**`StatusEventData`:** Canlı akıştaki `status` olayının içeriği: `{ "status": "online" }`.


## İncelerken bakılacaklar

- Saklı (retain) durum mesajları ve sunucunun kendi kapalı kaldığı süre, cihazın durumunun birkaç saniye yanlış görünmesine yol açabiliyor. Ayrıntı ve önerilen düzeltme 13-ACIK-KONULAR.md içinde.
- Bir telemetri mesajı en az üç veritabanı bağlantısı açar (ölçüm ekleme, `last_seen` güncelleme, tepe değer güncelleme). Cihaz 15 saniyedir alarm bildirmiyorsa açık kalmış alarm aramak için bir bağlantı daha açılır. Saniyede bir mesaj gönderen birkaç cihaz için sorun değildir. Cihaz sayısı çok artarsa bu adımlar tek bir işlem içinde toplanabilir.
- Telemetriden gelen tepe değer güncellemesi canlı akışa gönderilmez. Panel alarm tablosunu on saniyede bir ve her alarm olayında yeniden yükler; tepe değer tabloda en fazla on saniye geriden gelir.
