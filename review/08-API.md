# 08. Program Girişi ve REST API

Bu belge `Program.cs`, `Options/` klasörü ve `Api/` klasöründeki REST uç noktalarını anlatır. SSE uç noktası (`StreamEndpoint`) 06-CANLI-AKIS.md içinde.


## `Program.cs`

Uygulamanın giriş noktası. Kısa tutuldu; yalnızca servis kayıtları ve uç noktaların bağlanması vardır. Sırasıyla:

1. **Ayarlar:** Üç ayar sınıfı `appsettings.json` bölümlerine bağlanır ve açılışta denetlenir:
   ```csharp
   builder.Services.AddOptions<MqttOptions>().Bind(builder.Configuration.GetSection(MqttOptions.SectionName))
       .ValidateDataAnnotations().ValidateOnStart();
   ```
2. **JSON ayarı:** API yanıtlarındaki alan adları snake_case yazılır (`ConfigureHttpJsonOptions`). `AddProblemDetails` ile hata yanıtları standart biçimde döner.
3. **Saat:** `builder.Services.AddSingleton(TimeProvider.System)`. Bütün sınıflar saati bu nesneden okur.
4. **Veritabanı:** `AddDbContextFactory<IotDbContext>` ile EF Core'un `DbContext` üreteci kaydedilir. Bağlantı metni `StorageOptions.DbPath` ayarından `IotDatabase.ResolvePath` ve `IotDatabase.BuildConnectionString` ile üretilir (ayrıntı 05-VERITABANI.md içinde). Ardından dört tablo sınıfı kaydedilir.
5. **Mesaj işleme ve canlı yayın:** `IngestQueue`, `LiveHub`, `DeviceStatusTracker`, `IngestService`.
6. **MQTT:** Tek `IMqttClient`, `IMqttConnectionState`, `IMqttPublisher`.
7. **Arka plan servisleri:** `DatabaseInitializer`, `IngestWorker`, `MqttWorker`, `OfflineMonitor`, `RetentionWorker` (sıranın önemi 01-MIMARI.md içinde).
8. `app.UseDefaultFiles()` ve `app.UseStaticFiles()`: `/` adresi `wwwroot/index.html` dosyasını döndürür.
9. `app.MapGroup("/api")` altında üç grup uç nokta: `MapHealthEndpoint`, `MapDeviceEndpoints`, `MapStreamEndpoint`.

Bütün servisler `Singleton` kaydedilir. Hiçbiri istek başına durum tutmaz; her veritabanı işlemi üreteçten kendi `IotDbContext` nesnesini alır ve iş bitince atar.


## Ayar sınıfları (`Options/`)

- **`MqttOptions`:** `Host` (zorunlu), `Port` (1 ile 65535 arası), `Username` (zorunlu), `Password` (zorunlu, koda yazılmaz), `ClientId` (varsayılan `iot26-server`).
- **`StorageOptions`:** `DbPath` (zorunlu, varsayılan `data/iot.db`), `RetentionDays` (1 ile 3650 arası, varsayılan 7).
- **`MonitorOptions`:** `OfflineAfterSeconds` (3 ile 3600 arası, varsayılan 10).

Şifre verilmezse uygulama açılmaz ve şu biçimde bir hata yazar: `DataAnnotation validation failed for 'MqttOptions' members: 'Password' with the error: 'The Password field is required.'`


## Uç noktaların yazılış biçimi

Her dosyada bir uzantı işlevi vardır (`MapDeviceEndpoints`, `MapHealthEndpoint`, `MapStreamEndpoint`). Uç nokta işlevleri `private static` ve parametrelerini .NET'ten alır: adres parametreleri (`id`), sorgu parametreleri (`from`, `to`, `limit`), istek gövdesi (`CommandRequest`) ve servisler (`DeviceRepository` gibi) aynı parametre listesinde durur. Minimal API hangisinin nereden geleceğini tipinden ve adından anlar.

Hatalar `Results.Problem(...)` ile döner. Yardımcı işlevler:
- `DeviceNotFound(id)`: 404, başlık "Cihaz bulunamadı".
- `BadRequest(detail)`: 400, başlık "Geçersiz istek".


## `HealthEndpoint`: `GET /api/health`

```json
{ "mqtt_connected": true, "db_ok": true, "dropped_messages": 0 }
```
- `mqtt_connected`: `IMqttConnectionState.IsConnected`.
- `db_ok`: EF Core'un `Database.CanConnectAsync` işlevi. Veritabanına bağlanmayı dener; bağlanamazsa istisna fırlatmaz, `false` döndürür.
- `dropped_messages`: `IngestQueue.DroppedCount`.

Her zaman 200 döner, sağlık durumu gövdededir. Panel MQTT göstergesini bu yanıttan boyar.


## `DeviceEndpoints`

### `GET /api/devices`: `GetDevicesAsync`

Bütün cihazları döndürür. Her cihaz için:
```json
{ "id": "esp32-01", "status": "online", "first_seen": ..., "last_seen": ...,
  "calib": { ...kalibrasyon JSON'u... }, "last_telemetry": { ...son ölçüm... } }
```
- `calib`: `devices.calib_json` metni `ParseCalib` ile JSON nesnesine çevrilir. Metin bozuksa `null` döner; bozuk bir kayıt bütün listeyi bozmaz.
- `last_telemetry`: her cihaz için ayrı bir `TelemetryRepository.GetLatestAsync` sorgusu. Arızalı sensörün ölçümü `null` olur; alan yanıttan çıkarılmaz.

### `GET /api/devices/{id}/telemetry?from=&to=&limit=`: `GetTelemetryAsync`

1. Cihaz yoksa 404.
2. `to` verilmezse şimdiki zaman, `from` verilmezse `to` eksi 10 dakika.
3. `from > to` ise 400.
4. `limit` 1'den küçükse 400. Verilmezse ya da 5000'den büyükse 5000 kullanılır.
5. Aralık 6 saatten uzunsa `GetMinuteAveragesAsync`, değilse `GetRangeAsync`.

Arızalı sensörün ölçümü `null` döner. Dakikalık ortalama yalnızca dolu değerlerden alınır; bütün dakika boşsa ortalama da `null` olur.

Sabitler: `DefaultTelemetryWindow` (10 dakika), `MinuteAverageThreshold` (6 saat), `MaxTelemetryLimit` (5000).

### `GET /api/devices/{id}/history?from=&to=`: `GetHistoryAsync`

Panelin geçmiş grafiği bu adresi kullanır (24 Aralık 2026'da eklendi, şartnamede yok).
```json
{ "from": ..., "to": ..., "bucket_ms": 5000,
  "rows": [ { "ts": ..., "last_ts": ..., "vib_rms_g": { "min": 0.04, "avg": 0.05, "max": 0.59 },
              "current_ma": { ... }, "temp_c": null } ] }
```
1. Cihaz yoksa 404.
2. `from` ya da `to` verilmezse, ya da `from >= to` ise 400.
3. `ChooseHistoryBucketMs` dilim süresini seçer: aralığı en fazla 720 parçaya (`MaxHistoryPoints`) bölen en kısa süre. 12 dakikaya kadar 1 saniye, yani ölçümlerin kendisi; 1 saat için 5 saniye, 24 saat için 2 dakika, 7 gün için 15 dakika.
4. `TelemetryRepository.GetSummariesAsync`.

`telemetry` adresi neden yetmedi: orada en fazla 5000 satır döner. Saniyede bir ölçümle bu yaklaşık 83 dakikadır; daha uzun aralığın eski kısmı yanıtta yer almaz ve grafikte veri yokmuş gibi görünürdü. `history` adresinde aralığın tamamı her zaman döner, yalnızca ayrıntısı azalır.

### `GET /api/devices/{id}/alarms?active=&from=&to=&limit=`: `GetAlarmsAsync`

1. Cihaz yoksa 404.
2. `limit` 1'den küçükse 400. Verilmezse 50, en fazla 1000.
3. `active=true` ise yalnızca açık alarmlar.
4. `from` ve `to` isteğe bağlıdır; verilirse yalnızca o aralığa denk gelen alarmlar döner. `from > to` ise 400.

Yanıttaki `end_unknown` alanı `true` ise cihaz alarmın bittiğini bildirmemiştir. `ended_at` bu durumda gerçek bitiş değil, sunucunun kaydı kapattığı andır.

### `POST /api/devices/{id}/commands`: `PostCommandAsync`

Gövde örneği: `{ "cmd": "set_pwm", "params": { "pwm": 80 } }`

1. Cihaz yoksa 404.
2. `CommandValidator.TryValidate` başarısızsa 400 ve sebep.
3. `IMqttPublisher.PublishCommandAsync`. Başarılıysa 202 ve `{ "id": "c-..." }`.
4. `MqttNotConnectedException` gelirse uyarı logu ve 503, başlık "MQTT bağlantısı yok".

Gövde JSON olarak okunamazsa (bozuk JSON) Minimal API kendisi 400 döner; bu durumda işlev hiç çağrılmaz.


## `CommandRequest` ve `CommandValidator` (`Api/CommandRequest.cs`)

**`CommandRequest`:** `Cmd` (metin) ve `Params` (`Dictionary<string, JsonElement>`). Parametreler önce `JsonElement` olarak okunur. Doğrudan `double` olarak okunsaydı, `"pwm": "80"` gibi yanlış tipteki bir değer istek çözülürken genel bir hata verirdi. `JsonElement` olarak okununca `CommandValidator` bu durumu bulup anlaşılır bir mesajla 400 döndürebilir.

**`TryValidate` kuralları:**
- **`calibrate`:** parametre almaz. Herhangi bir parametre verilirse 400.
- **`set_threshold`:** yalnızca `temp` parametresini alır. Değer bir sayı olmalı ve 20 ile 100 arasında olmalı.
- **`set_pwm`:** yalnızca `pwm` parametresini alır. Değer bir tam sayı olmalı (`50.5` reddedilir) ve 0 ile 100 arasında olmalı.
- **Diğer komut adları ya da eksik `cmd`:** 400, izin verilen komutların listesiyle.

`HasOnlyKey` yardımcısı, parametre sözlüğünde tam olarak bir anahtar bulunduğunu ve bunun beklenen anahtar olduğunu denetler. Fazladan bir parametre (`{"temp":45,"pwm":3}`) reddedilir.

Sayı denetiminde sıra önemlidir: önce `ValueKind == JsonValueKind.Number` denetlenir, sonra `TryGetDouble` çağrılır. `TryGetDouble`, sayı olmayan bir değerde `false` döndürmez, istisna fırlatır.


## İncelerken bakılacaklar

- `GET /api/devices` her cihaz için ayrı bir son ölçüm sorgusu yapar. Birkaç cihaz için sorun değildir; yüzlerce cihazda tek bir sorguda toplanmalı.
- Kimlik doğrulama ve yetkilendirme yoktur. Sunucuya ağdan erişebilen herkes komut gönderebilir. Şartnamede istenmedi.
- `GET /api/health` her zaman 200 döner. Bir yük dengeleyici ya da izleme aracı sağlığı durum koduna bakarak değerlendiriyorsa bu yanıt yeterli olmaz.
