# 01. Mimari

Bu belge sistemin bütününü anlatır: hangi parçalar var, bir mesaj hangi işlevlerden geçiyor, veriler nerede tutuluyor, hangi işler aynı anda çalışıyor. Ayrıntılar sonraki belgelerdedir.


## 1. Sistem ne yapıyor

ESP32, bir DC fan ya da motor üzerindeki titreşimi (g), akımı (mA) ve sıcaklığı (°C) her saniye ölçer. Ölçümleri MQTT ile Mosquitto broker'ına gönderir. Eşik denetimini ESP32 kendisi yapar; eşik aşılırsa yerel LED'i yakar ve sunucuya bir alarm mesajı gönderir.

Sunucu bu mesajları alır, denetler, SQLite veritabanına yazar ve bir web paneline anında iletir. Panelden cihaza üç komut gönderilebilir: yeniden kalibrasyon, sıcaklık eşiği, motor hızı (PWM).


## 2. Dört ana parça

- **ESP32 (ya da simülatör):** Ölçüm üretir, MQTT'ye yayınlar, komut konusunu dinler. Simülatör, donanım olmadan aynı mesajları üreten konsol uygulamasıdır (`src/Iot26.Simulator`).
- **Mosquitto:** MQTT broker'ı. Yalnızca şifreli kullanıcıları kabul eder: sunucu `backend`, cihazlar `esp32` kullanıcısıyla bağlanır.
- **Sunucu:** Tek bir ASP.NET Core uygulaması (`src/Iot26.Server`). Hem MQTT istemcisi hem web sunucusu olarak çalışır. Veritabanı aynı süreçte, bir SQLite dosyasıdır.
- **Tarayıcı:** Paneli (`wwwroot/index.html`) açar. Geçmiş veriyi REST API'den çeker, yeni olayları SSE bağlantısından alır.


## 3. Sunucunun içindeki parçalar

Sunucu tek bir süreçtir ama içinde birbirinden bağımsız çalışan birkaç iş vardır. Her biri bir sınıftır:

- **`MqttWorker`** (`Mqtt/MqttWorker.cs`): Arka plan servisi. Mosquitto'ya bağlanır, dört konuya abone olur, bağlantı koparsa yeniden bağlanır. Gelen mesajı işlemez, yalnızca kuyruğa bırakır.
- **`IngestQueue`** (`Ingest/IngestQueue.cs`): `MqttWorker` ile `IngestWorker` arasındaki 10.000 mesajlık kuyruk.
- **`IngestWorker`** (`Ingest/IngestWorker.cs`): Arka plan servisi. Kuyruktan sırayla okur ve her mesajı `IngestService`'e verir.
- **`IngestService`** (`Ingest/IngestService.cs`): İş kuralları. Mesajı `PayloadValidator` ile denetler, veritabanına yazar, alarmları açar ve kapatır, olayı `LiveHub`'a bildirir. MQTT'yi hiç bilmez; bu sayede testlerde doğrudan çağrılır.
- **`DeviceStatusTracker`** (`Ingest/DeviceStatusTracker.cs`): Cihazı çevrimiçi ya da çevrimdışı yapan işlemler. Hem `IngestService` hem `OfflineMonitor` kullanır.
- **Veritabanı sınıfları** (`Data/`): EF Core ile çalışır. `IotDbContext` tabloları tanımlar. `DeviceRepository`, `TelemetryRepository`, `AlarmRepository`, `CommandRepository` her biri bir tablonun işlemlerini içerir ve her işlemde `IDbContextFactory` üzerinden kendi `IotDbContext` nesnesini açar.
- **`LiveHub`** (`Live/LiveHub.cs`): Olayları, `/api/stream` adresine bağlı her tarayıcının kendi kuyruğuna dağıtır.
- **`OfflineMonitor`** (`Monitoring/OfflineMonitor.cs`): Arka plan servisi. İki saniyede bir, 10 saniyedir mesaj gelmeyen çevrimiçi cihazları çevrimdışı yapar.
- **`RetentionWorker`** (`Monitoring/RetentionWorker.cs`): Arka plan servisi. Saatte bir, 7 günden eski telemetriyi siler.
- **`MqttPublisher`** (`Mqtt/MqttPublisher.cs`): Panelden gelen komutu, `MqttWorker` ile aynı MQTT istemcisi üzerinden cihaza gönderir.
- **REST ve SSE uç noktaları** (`Api/`): Tarayıcının çağırdığı adresler.


## 4. Bir telemetri mesajının yolu

ESP32'nin gönderdiği bir ölçümün panelde bir grafik noktasına dönüşene kadar geçtiği adımlar. Her adımda çalışan işlevin adı yazılıdır.

1. ESP32, `iot26/p02/esp32-01/telemetry` konusuna JSON bir mesaj yayınlar (QoS 0).
2. Mosquitto mesajı, bu konuyu kapsayan `iot26/p02/+/telemetry` aboneliği olan sunucuya iletir.
3. MQTTnet, `MqttWorker.OnMessageReceivedAsync` işlevini çağırır. Bu işlev:
   - Konu `iot26/p02/_server/status` ise (sunucunun kendi durum mesajı) mesajı atlar.
   - `Topics.TryParse` ile konuyu cihaz kimliğine ve mesaj türüne ayırır. Konu geçersizse uyarı loglar ve mesajı atlar.
   - Mesaj içeriğini yeni bir bayt dizisine kopyalar.
   - Bir `IncomingMessage` oluşturur (cihaz kimliği, tür, içerik, alış zamanı) ve `IngestQueue.Writer.TryWrite` ile kuyruğa bırakır.
   - Veritabanına dokunmadan hemen döner.
4. `IngestWorker.ExecuteAsync` kuyruktan mesajı okur ve `IngestService.HandleAsync` işlevine verir.
5. `HandleAsync`, mesaj türüne göre `HandleTelemetryAsync` işlevini çağırır. Bu işlev sırasıyla:
   - `PayloadValidator.TryParseTelemetry` ile JSON'u okur ve değerleri denetler. Geçersizse uyarı loglar ve `IngestResult.Rejected` döner.
   - `ResolveTimestamp` ile ölçüm zamanını belirler: cihazın `ts` değeri güvenilirse onu, değilse sunucunun alış zamanını kullanır.
   - `CheckSequence` ile `seq` değerini bir öncekiyle karşılaştırır ve paket kaybı ya da cihazın yeniden başlaması varsa log yazar.
   - `TelemetryRepository.InsertAsync` ile ölçümü `telemetry` tablosuna yazar.
   - `DeviceRepository.MarkSeenAsync` ile cihazın `last_seen` değerini günceller. Cihaz tabloda yoksa ekler. Cihazın güncel durumunu geri döndürür.
   - Cihazın durumu `online` değilse `DeviceStatusTracker.SetOnlineAsync` ile çevrimiçi yapar.
   - `CloseAlarmsWithLostEndAsync` ile bitiş mesajı artık gelmeyecek alarmları kapatır. Örneğin cihaz alarm sürerken yeniden başlamışsa eski alarm "bitişi bilinmiyor" olarak kapanır.
   - `AlarmRepository.RaisePeaksFromTelemetryAsync` ile cihazın açık alarmlarının tepe değerini günceller.
   - `LiveHub.Publish` ile olayı canlı akışa bırakır.
6. `LiveHub.Publish`, olayı bağlı her tarayıcının kendi kuyruğuna yazar.
7. Her bağlı tarayıcı için ayrı çalışan `StreamEndpoint.StreamAsync` işlevi kendi kuyruğundan olayı okur ve yanıta şu metni yazar:
   ```
   event: telemetry
   data: {"device_id":"esp32-01","data":{...ölçüm...}}
   ```
8. Tarayıcıda `app.js` içindeki `connectLiveStream` işlevinin `telemetry` dinleyicisi olayı alır. Olay seçili cihaza aitse `addTelemetryPoint` ile grafiklere nokta ekler, `showReadings` ile anlık değerleri yazar, `updateStatusDisplay` ile durum rozetini günceller.


## 5. Bir komutun yolu

1. Panelde **Kalibre Et** düğmesine basılır. `app.js` içindeki `sendCommand("calibrate")` çalışır.
2. Tarayıcı `POST /api/devices/esp32-01/commands` adresine `{"cmd":"calibrate"}` gönderir.
3. `DeviceEndpoints.PostCommandAsync`:
   - Cihaz kayıtlı değilse 404 döner.
   - `CommandValidator.TryValidate` ile komut adını ve parametreleri denetler. Geçersizse 400 döner.
   - `IMqttPublisher.PublishCommandAsync` işlevini çağırır.
4. `MqttPublisher.PublishCommandAsync`:
   - MQTT bağlı değilse `MqttNotConnectedException` fırlatır. Uç nokta bunu 503 yanıtına çevirir.
   - `c-` ve 8 onaltılık karakterden oluşan bir komut kimliği üretir.
   - Komutu önce `commands` tablosuna yazar, sonra `iot26/p02/esp32-01/cmd` konusuna QoS 1 ile yayınlar.
5. Uç nokta 202 ve `{"id":"c-..."}` döner. Panel kısa bir bildirim gösterir.
6. Cihaz (ya da simülatör) `cmd` konusundan komutu alır ve uygular. Cihazın komutu onaylaması bu sürümde yoktur.


## 6. Cihazın çevrimdışı olduğu iki yoldan anlaşılır

- **Son vasiyet mesajıyla:** Cihaz bağlanırken broker'a `iot26/p02/{id}/status` konusu için `offline` içerikli, saklı (retain) bir son vasiyet mesajı bırakır. Bağlantı düzgün kapatılmadan koparsa (elektrik kesintisi, ağ kopması) broker bu mesajı yayınlar. Sunucu bunu sıradan bir durum mesajı olarak alır; `IngestService.HandleStatusAsync` cihazı çevrimdışı yapar. Broker kopmayı, cihazın canlılık süresi (keep-alive, 15 saniye) dolunca fark eder; bu yüzden bu yol gecikebilir.
- **Sessizlikten:** `OfflineMonitor` iki saniyede bir `DeviceStatusTracker.MarkSilentDevicesOfflineAsync` işlevini çağırır. Durumu `online` olup son mesajı 10 saniyeden eski olan cihazlar çevrimdışı yapılır. Bu yol, son vasiyet mesajının gecikmesi ya da hiç gelmemesi (cihaz bağlantıyı düzgün kapatıp sustuysa) için yedektir.

Cihaz yeniden mesaj gönderirse iki yolda da durum geri döner: `status` konusuna `online` gelirse ya da telemetri gelirse `DeviceStatusTracker.SetOnlineAsync` çalışır.

**Çevrimdışı olmak alarm olarak kaydedilmez (24 Aralık 2026).** İlk sürümde sunucu bunun için ayrı bir "offline" alarmı açıyordu. Kart yeniden başlatıldığında bu alarm yanlış süre gösteriyordu. RST bağlantıyı haber vermeden keser; broker eski bağlantının koptuğunu ancak kart yeniden bağlanınca anlar ve son vasiyet mesajını o anda yayınlar. Sonuçta 9 saniyelik kesinti, 0 saniyelik bir alarm olarak kaydediliyordu. Şimdi alarm yalnızca eşiği aşan bir ölçüm demektir. Cihazın o anki durumu panelde rozetle ve gri bildirimle gösterilir. Geçmişteki kesintiler ölçümlerin arasındaki boşluktan bulunur (sorgu 05-VERITABANI.md içinde) ve panelin geçmiş grafiğinde kesik çizgi olarak görünür.


## 7. Neden araya kuyruk konuldu

MQTTnet, gelen mesajları tek bir iş parçacığında sırayla `OnMessageReceivedAsync` işlevine verir ve bir sonraki mesajı ancak bu işlev bitince okur. Veritabanına yazma işi bu işlevin içinde yapılsaydı, veritabanı yavaşladığında MQTT bağlantısı da yavaşlardı. Uzun bir yavaşlamada broker'ın canlılık denetimi bile aksayabilirdi.

Bu yüzden `OnMessageReceivedAsync` yalnızca mesajı kopyalayıp kuyruğa bırakır. Veritabanına yazma işini `IngestWorker` kendi hızında yapar.

Kuyruğun sınırı 10.000 mesajdır. Kuyruk dolarsa en eski mesaj atılır ve yeni mesaj eklenir (`BoundedChannelFullMode.DropOldest`). Atılan mesaj sayısı `IngestQueue.DroppedCount` sayacında tutulur ve `/api/health` yanıtında `dropped_messages` olarak görünür.


## 8. Aynı anda çalışan işler

Sunucu açıkken şu işler birbirinden bağımsız ve aynı anda çalışır:

- MQTTnet'in mesaj alma iş parçacığı (`MqttWorker.OnMessageReceivedAsync` burada çalışır).
- `MqttWorker.ExecuteAsync` bağlantı döngüsü (her saniye bağlantıyı denetler).
- `IngestWorker.ExecuteAsync` (kuyruktan okur). Tek bir okuyucu olduğu için cihaz mesajları geliş sırasıyla, birer birer işlenir.
- `OfflineMonitor.ExecuteAsync` (iki saniyede bir).
- `RetentionWorker.ExecuteAsync` (saatte bir).
- Her HTTP isteği ve her açık SSE bağlantısı.

Bu işlerin aynı veriye aynı anda dokunduğu yerler ve oradaki önlemler:

- **Alarm tablosuna iki işin aynı anda yazması:** Olmaz. Alarmları yalnızca `IngestService` değiştirir ve mesajları birer birer işler. `ux_alarm_open` kısmi benzersiz indeksi, kodda bir hata olsa bile aynı cihaz ve tür için ikinci bir açık alarmı veritabanı düzeyinde reddeder.
- **Aynı cihaz aynı anda iki kez eklenmek istenirse:** `DeviceRepository` önce güncellemeyi dener, satır yoksa ekler. Arada başka bir iş aynı cihazı eklediyse birincil anahtar ikinci eklemeyi reddeder ve güncelleme yeniden yapılır.
- **`OfflineMonitor` cihazı çevrimdışı yaparken aynı anda o cihazdan telemetri gelirse:** `DeviceRepository.TrySetOfflineIfSilentAsync` durumu yalnızca `status = 'online' AND last_seen < sınır` koşulu sağlanıyorsa değiştirir. EF Core'un `ExecuteUpdateAsync` işlevi bu koşulu tek bir `UPDATE` komutunun içine yazar. Bu yüzden arada `last_seen` güncellenmişse cihaz çevrimdışı yapılmaz.
- **Panelden aynı anda iki komut gelirse:** `MqttPublisher` bir `SemaphoreSlim(1, 1)` ile komutları sıraya sokar; ikinci komut birincinin yayını bitince gönderilir.
- **SQLite'a aynı anda iki bağlantı yazmak isterse:** Her bağlantıda `PRAGMA busy_timeout=5000` ayarlanır; bekleyen bağlantı hata vermek yerine 5 saniyeye kadar bekler. Veritabanı WAL kipindedir; yazma sürerken okuma devam edebilir.


## 9. Açılış ve kapanış sırası

`Program.cs` arka plan servislerini şu sırayla kaydeder:

1. `DatabaseInitializer`
2. `IngestWorker`
3. `MqttWorker`
4. `OfflineMonitor`
5. `RetentionWorker`

.NET bu servislerin `StartAsync` işlevlerini kayıt sırasıyla ve bir öncekinin bitmesini bekleyerek çağırır. `DatabaseInitializer.StartAsync` EF Core migration'larını uygulayıp şemayı kurana kadar bekler; bu yüzden diğer servisler başladığında tablolar hazırdır. Diğer dört servis `BackgroundService` olduğu için `StartAsync` işlevleri ana döngüyü başlatıp hemen döner; bu dördü fiilen aynı anda çalışmaya başlar.

Şemanın neden `Program.cs` içinde `app.Run()` satırından önce değil de ayrı bir servis olarak kurulduğu: API testlerindeki `WebApplicationFactory`, `Program.cs`'i `builder.Build()` satırına kadar çalıştırır ve sonrasını çalıştırmaz. Şema kurulumu `Build()` satırından sonra yazılsaydı testlerde hiç çalışmazdı.

Kapanışta `MqttWorker.StopAsync` önce bağlantı döngüsünü durdurur (`base.StopAsync`), sonra `iot26/p02/_server/status` konusuna `offline` yayınlar ve bağlantıyı düzgün kapatır. Sıra ters olsaydı, bağlantı kapandıktan sonra döngü bunu kopma sanıp yeniden bağlanabilirdi.


## 10. Veritabanı

Tek bir SQLite dosyası, dört tablo. Veritabanına EF Core ile erişilir. Tablolar `Data/IotDbContext.cs` içinde tanımlıdır, şemayı `src/Iot26.Server/Migrations/` klasöründeki migration'lar kurar. Tablo ve sütun adları şartnamedeki şemayla aynıdır. EF Core ayrıca uygulanmış migration'ların listesini tuttuğu `__EFMigrationsHistory` tablosunu oluşturur.

**`devices`: her cihaz için bir satır**
- `id`: cihaz kimliği, örnek `esp32-01`.
- `first_seen`: cihazdan ilk mesajın geldiği an.
- `last_seen`: cihazdan son mesajın sunucuya ulaştığı an. Sunucu saatidir, cihazın gönderdiği `ts` değil. Çevrimdışı denetimi bu değeri sunucu saatiyle karşılaştırır; cihazın saati yanlış olsa bile denetim doğru çalışır.
- `status`: `online`, `offline` ya da henüz durum bilinmiyorsa `unknown`.
- `calib_json`: son kalibrasyon sonucunun JSON metni.

**`telemetry`: her ölçüm için bir satır**
- `device_id`, `ts` (ölçüm zamanı), `seq`, `vib_rms_g`, `current_ma`, `temp_c`, `pwm`, `state`.
- `vib_rms_g`, `current_ma` ve `temp_c` boş olabilir. Boş değer, o anda sensörün arızalı olduğunu ve ölçüm yapılamadığını gösterir.
- `(device_id, ts)` üzerinde bir indeks vardır; grafik sorguları bu indeksi kullanır.
- 7 günden eski satırlar saatte bir silinir.

**`alarms`: her alarm için bir satır**
- `type`: `vibration`, `current` ya da `temperature`. Üçünü de cihaz bildirir.
- `started_at`, `ended_at`: `ended_at` boşsa alarm devam ediyor demektir.
- `end_unknown`: 1 ise cihaz alarmın bittiğini bildirmedi ve gerçek bitiş zamanı bilinmiyor. `ended_at` bu durumda sunucunun kaydı kapattığı andır. Bu sütun şartnamenin şemasında yoktur.
- `peak_value`: alarm süresince görülen en yüksek değer. `threshold`: cihazın bildirdiği eşik.
- Kural: aynı cihaz ve aynı tür için aynı anda yalnızca bir açık alarm bulunur. Bu kuralı `ux_alarm_open` adlı kısmi benzersiz indeks sağlar: indeks yalnızca `ended_at` boş olan satırları kapsar ve ikinci bir açık alarmın eklenmesini reddeder. Bu indeks şartnamenin şemasında yoktur.
- `(device_id, started_at)` üzerinde bir indeks vardır (`ix_alarm_dev`).
- Alarmlar silinmez.

**`commands`: panelden gönderilen her komut için bir satır**
- `id` (`c-` ile başlayan kimlik), `device_id`, `ts`, `cmd`, `params_json`.
- Komut yayından önce yazılır. Bu yüzden tablo gönderilmeye çalışılan komutları gösterir; cihaza ulaştığını kanıtlamaz.


## 11. Üç farklı zaman

Kodda üç ayrı zaman kavramı vardır ve her biri farklı yerde kullanılır:

- **Cihaz zamanı (`ts`):** ESP32'nin saatiyle ölçüm anı. ESP32 saatini sunucunun `/api/health` yanıtındaki `Date` başlığından alır. `telemetry.ts`, cihazdan gelen alarmların `started_at` ve `ended_at` değerleri buradan gelir. `0`, eksik ya da 1 Ocak 2020'den eskiyse güvenilmez sayılır ve yerine alış zamanı kullanılır (`IngestService.ResolveTimestamp`).
- **Alış zamanı (`IncomingMessage.ReceivedAt`):** Mesajın sunucuya ulaştığı an. `devices.last_seen` her zaman budur.
- **Şimdiki zaman (`TimeProvider.GetUtcNow`):** Çevrimdışı denetimi, eski veri silme, komut zamanı ve API'nin varsayılan zaman aralığı buradan hesaplanır.

Sunucu saati her yerde `TimeProvider` üzerinden okunur, doğrudan `DateTime.Now` kullanılmaz. Testlerde yerine `FakeTimeProvider` verilir ve zaman testin istediği kadar ilerletilir.


## 12. Ayarlar

`appsettings.json` üç bölüm içerir: `Mqtt` (adres, port, kullanıcı, istemci kimliği), `Storage` (veritabanı yolu, saklama günü), `Monitor` (çevrimdışı sayılma süresi).

- Her bölüm bir sınıfa bağlanır: `MqttOptions`, `StorageOptions`, `MonitorOptions` (`Options/` klasörü).
- Sınıflardaki `[Required]` ve `[Range]` işaretleri açılışta denetlenir (`ValidateDataAnnotations().ValidateOnStart()`). Eksik ya da aralık dışı bir ayar varsa uygulama açılmaz ve hangi ayarın hatalı olduğunu yazar.
- Ortam değişkenleri `appsettings.json` değerlerini ezer. `Mqtt__Host` gibi çift alt çizgi, `Mqtt:Host` ayarına karşılık gelir. Docker'da ayarlar `.env` dosyasından ortam değişkeni olarak gelir.
- MQTT şifresi `appsettings.json` içinde yoktur. Geliştirmede `dotnet user-secrets` ile kullanıcı klasörüne, Docker'da `.env` dosyasına yazılır.


## 13. Hata yönetimi

Temel kural: cihazdan gelen bozuk bir mesaj servisi durduramaz.

- `PayloadValidator` hiçbir durumda istisna fırlatmaz. Bozuk JSON, yanlış tip ya da mantıksız değer için `false` ve Türkçe bir sebep döndürür. `IngestService` sebebi uyarı olarak loglar.
- `MqttWorker.OnMessageReceivedAsync` bütün gövdesini `try/catch` içine alır; hiçbir istisna MQTTnet'e geri dönmez.
- `IngestWorker` tek bir mesajda oluşan istisnayı loglar ve sonraki mesaja geçer.
- `OfflineMonitor` ve `RetentionWorker` her turu `try/catch` içinde çalıştırır; bir turdaki hata sonraki turu engellemez.
- API hataları ProblemDetails biçiminde döner: bilinmeyen cihaz 404, geçersiz istek 400, MQTT bağlı değilse 503.


## 14. Dış bağımlılıklar

- **MQTTnet 5.2:** MQTT istemcisi. Kütüphanenin kendi yeniden bağlanan "managed" istemcisi kullanılmadı; şartname gereği yeniden bağlanma `MqttWorker` içinde elle yazıldı.
- **Microsoft.EntityFrameworkCore.Sqlite 10.0.16:** EF Core ve SQLite sağlayıcısı. SQLite bağlantısını sağlayan Microsoft.Data.Sqlite bu paketle birlikte gelir. İlk sürümde Dapper kullanılıyordu; 20 Aralık 2026'da EF Core'a geçildi.
- **Microsoft.EntityFrameworkCore.Design 10.0.16 ve `dotnet-ef` aracı:** Yalnızca geliştirme sırasında migration üretmek için. Yayınlanan programa girmez.
- **Chart.js 4.4.1:** Paneldeki grafikler. Dosya sunucunun kendi klasöründedir (`wwwroot/lib/chart.js/chart.umd.js`); panel internet gerektirmez. Ayrıntı 09-PANEL.md içinde.
- Testlerde: xUnit, `Microsoft.AspNetCore.Mvc.Testing` (WebApplicationFactory), `Microsoft.Extensions.TimeProvider.Testing` (FakeTimeProvider).
