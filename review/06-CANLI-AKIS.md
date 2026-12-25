# 06. Canlı Akış: `Live/LiveHub.cs` ve `Api/StreamEndpoint.cs`

Panel yeni ölçümleri ve alarmları sayfayı yenilemeden görür. Bunu iki parça sağlar:

- `LiveHub`: sunucunun içinde olayları toplayan ve bağlı her tarayıcıya dağıtan sınıf.
- `StreamEndpoint`: `GET /api/stream` adresi. Her tarayıcı için açık kalan bir HTTP yanıtına olayları SSE biçiminde yazar.


## `LiveHub`

**`LiveEvent` (record):** `Type` (olay türü), `DeviceId`, `Data` (içerik nesnesi).

**`LiveEventTypes`:** Dört olay türü: `telemetry`, `alarm`, `status`, `calib`.

**Yapı:** Her bağlı tarayıcı için ayrı bir kuyruk vardır. Kuyruklar bir sözlükte tutulur:
```csharp
private readonly ConcurrentDictionary<Guid, Channel<LiveEvent>> _subscribers = new();
```
Her kuyruğun kapasitesi 100 olaydır (`SubscriberQueueCapacity`) ve doluysa en eski olay atılır.

**`Subscribe()`:** Yeni bir kuyruk oluşturur, rastgele bir `Guid` ile sözlüğe ekler ve `(Id, Reader)` döndürür.

**`Unsubscribe(id)`:** Kuyruğu sözlükten çıkarır ve yazma tarafını kapatır.

**`Publish(type, deviceId, data)`:** Olayı sözlükteki bütün kuyruklara `TryWrite` ile bırakır. Hiç beklemez.

**Neden her tarayıcının kendi kuyruğu var:** Tek bir ortak kuyruk olsaydı, yavaş bir tarayıcı (zayıf ağ, arka planda bekleyen sekme) kuyruğu doldurur ve diğer tarayıcıları da bekletirdi. Daha kötüsü, `Publish` çağrısı `IngestService` içinde yapıldığı için veri kaydı da yavaşlardı. Ayrı ve sınırlı kuyruklarda yavaş bir tarayıcı yalnızca kendi eski olaylarını kaybeder.

**`Publish` çağrılan yerler:**
- `IngestService.HandleTelemetryAsync`: `telemetry` olayı, içerik `TelemetryRow`.
- `IngestService.HandleAlarmAsync`: `alarm` olayı, içerik `AlarmRow`.
- `IngestService.HandleCalibAsync`: `calib` olayı, içerik `CalibPayload`.
- `DeviceStatusTracker`: `status` olayı (içerik `{ "status": ... }`). Panel cihazın çevrimdışı olduğunu ve geri geldiğini bu olaydan öğrenir.


## `StreamEndpoint`

**`StreamAsync(HttpContext, LiveHub, jsonOptions)`:** Her `/api/stream` isteği için ayrı çalışır ve tarayıcı bağlantıyı kapatana kadar sürer.

1. Yanıt başlıklarını yazar:
   - `Content-Type: text/event-stream`: tarayıcının bunu SSE olarak tanıması için.
   - `Cache-Control: no-cache`.
   - `X-Accel-Buffering: no`: araya nginx gibi bir vekil sunucu konursa yanıtı biriktirmesin diye.
2. `liveHub.Subscribe()` ile kendi kuyruğunu alır.
3. Hemen `": connected\n\n"` yazar ve gönderir. Tarayıcı bağlantının açıldığını ilk olayı beklemeden anlar. API testi de aboneliğin kurulduğunu bu satırdan anlar.
4. Döngü:
   - `WaitForEventOrPingTimeoutAsync` ile kuyrukta olay olmasını en fazla 15 saniye bekler.
   - 15 saniye içinde olay gelmezse `": ping\n\n"` yazar. `:` ile başlayan satır SSE'de yorumdur; tarayıcı onu olay saymaz. Amacı, aradaki vekil sunucuların boş duran bağlantıyı kesmemesidir.
   - Olay varsa kuyrukta bekleyen bütün olayları yazar, sonra tek seferde gönderir (`FlushAsync`).
5. Tarayıcı bağlantıyı kapatınca `HttpContext.RequestAborted` iptal edilir; döngü biter.
6. `finally` bloğunda `liveHub.Unsubscribe` çağrılır. Bağlantı nasıl biterse bitsin kuyruk sözlükten çıkarılır.

**Bir olayın yanıta yazılan biçimi:**
```
event: telemetry
data: {"device_id":"esp32-01","data":{"device_id":"esp32-01","ts":1797551219128,"seq":11,"vib_rms_g":0.0345,...}}

```
`event:` satırı olay türünü, `data:` satırı JSON içeriği taşır. Boş satır olayın bittiğini gösterir. JSON, `LiveEventBody(DeviceId, Data)` nesnesinden üretilir ve REST API ile aynı JSON ayarlarını (snake_case) kullanır.

**`WaitForEventOrPingTimeoutAsync`:** Tarayıcının iptal sinyaline bağlı yeni bir iptal kaynağı oluşturur ve 15 saniye sonra kendiliğinden iptal olacak şekilde ayarlar. `reader.WaitToReadAsync` bu kaynakla beklenir. Süre dolarsa `false`, olay varsa `true` döner. Tarayıcı bağlantıyı kapattıysa istisna dışarı çıkar ve `StreamAsync` döngüsünü bitirir.


## Tarayıcı tarafı

`app.js` içindeki `connectLiveStream` işlevi `new EventSource("/api/stream")` ile bağlanır ve dört olay türü için ayrı dinleyici ekler. Bağlantı koparsa `EventSource` birkaç saniye sonra kendisi yeniden bağlanır; bunun için kod yazılmadı. Ayrıntı 09-PANEL.md içinde.


## İncelerken bakılacaklar

- Her bekleme turunda yeni bir iptal kaynağı (`CancellationTokenSource`) oluşturulur ve `using` ile atılır. Olay çok sık geldiğinde bu küçük bir ek yüktür; birkaç tarayıcı için önemsizdir.
- Sunucu yeniden başlarsa tarayıcı kopma ile yeniden bağlanma arasında gelen olayları kaybeder. SSE'nin olay kimliğiyle kaldığı yerden devam etme özelliği (`Last-Event-ID`) kullanılmadı. Panel bu açığı, cihaz seçilince geçmişi REST API'den yeniden yükleyerek ve alarm tablosunu on saniyede bir yenileyerek kapatır.
- Kimlik doğrulama yoktur. `/api/stream` adresine erişebilen herkes bütün cihazların verisini görür. Şartnamede yetkilendirme istenmedi.
