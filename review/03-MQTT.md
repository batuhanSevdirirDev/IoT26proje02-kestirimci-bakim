# 03. MQTT Katmanı: `src/Iot26.Server/Mqtt/`

Bu klasör sunucunun Mosquitto ile konuştuğu tek yerdir. Dört dosya vardır:

- `MqttWorker.cs`: bağlantıyı kuran, açık tutan ve mesajları alan arka plan servisi.
- `MqttPublisher.cs`: panelden gelen komutları cihaza gönderen sınıf.
- `MqttConnectionState.cs`: bağlantının açık olup olmadığını sağlık uç noktasına bildiren küçük sınıf.
- `IncomingMessage.cs`: alınan ve konusu ayrıştırılmış mesajın tipi.

Uygulamada tek bir `IMqttClient` nesnesi vardır. `Program.cs` onu şöyle kaydeder:
```csharp
builder.Services.AddSingleton<IMqttClient>(_ => new MqttClientFactory().CreateMqttClient());
```
`MqttWorker`, `MqttPublisher` ve `MqttConnectionState` aynı nesneyi kurucularında alır.


## `MqttWorker`

`BackgroundService` sınıfından türer. Kurucusu şunları alır: `IMqttClient`, `IngestQueue`, MQTT ayarları, `TimeProvider`, logger.

**Süre sabitleri:**
- `InitialRetryDelay = 1 sn`: ilk başarısız denemeden sonraki bekleme.
- `MaxRetryDelay = 30 sn`: beklemenin üst sınırı.
- `ConnectionCheckInterval = 1 sn`: bağlantı açıkken döngünün denetim aralığı.
- `KeepAlivePeriod = 15 sn`: broker ile canlılık denetimi aralığı.
- `ConnectTimeout = 10 sn`: tek bir bağlanma denemesinin süre sınırı. MQTTnet'in varsayılanı 100 saniyedir; o kadar uzun bir denemede döngü takılı kalırdı.

### `ExecuteAsync`: bağlantı döngüsü

Servisin ana işlevi. Önce iki olay işleyicisini bağlar (`OnMessageReceivedAsync`, `OnDisconnectedAsync`), bağlantı ayarlarını bir kez hazırlar (`BuildClientOptions`), sonra uygulama kapanana kadar aşağıdaki döngüyü çalıştırır. Bu, döngünün kısaltılmış hâlidir: gerçek kodda log satırı ve bekleme süresinin hesabı açık yazılıdır, burada yorum satırı olarak gösterildi.

```csharp
while (!stoppingToken.IsCancellationRequested)
{
    if (!client.IsConnected)
    {
        try
        {
            await ConnectAndSubscribeAsync(clientOptions, stoppingToken);
            retryDelay = InitialRetryDelay;          // bağlantı kuruldu, bekleme 1 saniyeye döner
        }
        catch (Exception ex) when (!stoppingToken.IsCancellationRequested)
        {
            // uyarı logu: "{RetryDelaySeconds} sn sonra tekrar denenecek"
            await Task.Delay(retryDelay, timeProvider, stoppingToken);
            // bekleme ikiye katlanır, en fazla 30 saniye olur
            continue;
        }
    }
    await Task.Delay(ConnectionCheckInterval, timeProvider, stoppingToken);
}
```

Bekleme süreleri sırasıyla 1, 2, 4, 8, 16, 30, 30... saniye olur. Bağlantı kurulunca 1 saniyeye döner.

**Yeniden bağlanma yalnızca bu döngüde yapılır.** Bağlantı koptuğunda MQTTnet `DisconnectedAsync` olayını tetikler. Yeniden bağlanma bu olayın içinde yapılsaydı, olay her başarısız denemede yeniden tetiklenip kendini çağırabilirdi ve döngüyle birlikte aynı anda iki bağlanma denemesi başlayabilirdi. MQTTnet'in kendi belgesi, `ConnectAsync` ve `DisconnectAsync` işlevlerinin aynı anda çağrılmaması gerektiğini söyler.

### `BuildClientOptions`

Bağlantı ayarlarını hazırlar:
- Adres, port, kullanıcı adı ve şifre `MqttOptions` sınıfından gelir.
- İstemci kimliği `iot26-server`.
- `WithCleanSession(true)`: broker eski abonelikleri hatırlamaz. Bu yüzden her bağlantıdan sonra yeniden abone olunur.
- Son vasiyet mesajı: konu `iot26/p02/_server/status`, içerik `offline`, QoS 1, retain açık. Sunucu düzgün kapanmadan bağlantısı koparsa broker bunu yayınlar.

### `ConnectAndSubscribeAsync`

1. `client.ConnectAsync` ile bağlanır. Kullanıcı adı ya da şifre yanlışsa MQTTnet istisna fırlatır; döngü bunu başarısız deneme sayar.
2. `SubscribeAsync` ile dört konuya abone olur.
3. `PublishServerStatusAsync("online")` ile sunucunun durumunu saklı mesaj olarak yayınlar.

2. ya da 3. adım başarısız olursa `DisconnectQuietlyAsync` ile bağlantı kapatılır ve istisna yeniden fırlatılır. Kapatılmasaydı `client.IsConnected` değeri `true` kalırdı; döngü bağlantının açık olduğunu görüp beklemeye devam ederdi ve abonelik olmadığı için hiç mesaj gelmezdi.

### `SubscribeAsync`

`Topics.ServerSubscriptions` içindeki dört filtreye QoS 1 ile abone olur. Broker her filtre için ayrı bir sonuç kodu döndürür. Kod 128 ya da üstüyse abonelik reddedilmiştir ve `InvalidOperationException` fırlatılır. Şu anki Mosquitto ayarında yetki listesi (ACL) olmadığı için abonelik reddedilmez; bu denetim ileride yetki listesi eklenirse sessiz bir hatayı önler.

### `OnMessageReceivedAsync`

Broker bir mesaj ilettiğinde MQTTnet bu işlevi çağırır. İşlev hızlı dönmelidir, çünkü MQTTnet bir sonraki mesajı ancak bu işlev bitince okur. Yaptığı işler:

1. Konu `Topics.ServerStatus` ise döner. `iot26/p02/+/status` filtresi sunucunun kendi durum konusunu da kapsadığı için bu mesaj da gelir.
2. `Topics.TryParse` başarısızsa uyarı loglar ve döner.
3. `eventArgs.ApplicationMessage.Payload.ToArray()` ile içeriği yeni bir diziye kopyalar. MQTTnet içeriği kendi tamponunda tutar ve işlev bitince tamponu başka mesaj için kullanabilir.
4. `new IncomingMessage(deviceId, kind, payload, timeProvider.GetUtcNow())` oluşturur ve `queue.Writer.TryWrite` ile kuyruğa bırakır.

Bütün gövde `try/catch` içindedir; istisna loglanır, MQTTnet'e geri dönmez.

### `OnDisconnectedAsync`

Yalnızca log yazar. Bir bağlanma denemesi başarısız olduğunda da MQTTnet bu olayı tetikler; bu yüzden log yalnızca `eventArgs.ClientWasConnected` doğruysa, yani kurulu bir bağlantı koptuğunda yazılır.

### `StopAsync`

Uygulama kapanırken çağrılır:
1. `base.StopAsync`: bağlantı döngüsünü durdurur.
2. Bağlantı açıksa `offline` durumunu yayınlar. Düzgün kapanışta broker son vasiyet mesajını göndermediği için bu elle yapılır.
3. `NormalDisconnection` sebebiyle bağlantıyı kapatır.

Şartname sırayı "yayınla, bağlantıyı kapat, `base.StopAsync`" olarak veriyordu. Bu sırada, bağlantı kapandıktan sonra döngü en fazla bir saniye içinde bunu kopma sanıp yeniden bağlanabilirdi. Bu yüzden döngü önce durduruldu.


## `MqttPublisher`

**`IMqttPublisher` arayüzü:** Tek işlevi vardır: `PublishCommandAsync(deviceId, cmd, parameters, cancellationToken)`. API testlerinde bu arayüzün sahte bir sürümü (`FakeMqttPublisher`) kullanılır.

**`MqttNotConnectedException`:** MQTT bağlı değilken komut gönderilmeye çalışıldığında fırlatılır. `DeviceEndpoints.PostCommandAsync` bunu yakalar ve 503 döner.

**`PublishCommandAsync` sırası:**
1. `_publishLock.WaitAsync()`: aynı anda gelen komutlar sıraya girer.
2. `client.IsConnected` yanlışsa `MqttNotConnectedException`.
3. `NewCommandId()` ile kimlik üretir: `"c-" + RandomNumberGenerator.GetHexString(8, lowercase: true)`. Örnek: `c-8f2a01bc`.
4. `CommandRepository.InsertAsync` ile komutu `commands` tablosuna yazar.
5. Komutu JSON'a çevirip `iot26/p02/{id}/cmd` konusuna QoS 1, retain kapalı olarak yayınlar.
6. Yayın sonucu başarısızsa `InvalidOperationException`.
7. Kimliği döndürür. `finally` bloğunda kilidi bırakır.

Veritabanına yazma yayından önce yapılır (şartname böyle istiyor). Yayın başarısız olursa satır tabloda kalır. Bu yüzden `commands` tablosu cihaza ulaşan komutları değil, gönderilmeye çalışılan komutları gösterir.


## `MqttConnectionState`

`IMqttConnectionState` arayüzünün tek özelliği `IsConnected`'dır ve `client.IsConnected` değerini olduğu gibi döndürür. Sağlık uç noktası MQTT istemcisinin kendisine değil bu arayüze bağlıdır; testlerde yerine sahte bir sürüm verilebilir.


## `IncomingMessage`

```csharp
public sealed record IncomingMessage(string DeviceId, MessageKind Kind, byte[] Payload, DateTimeOffset ReceivedAt);
```
İçerik ham bayt olarak taşınır. JSON'a çevirme işi bilerek `IngestService`'e bırakıldı; böylece MQTT mesaj alma işlevi hiçbir ağır iş yapmaz.


## İncelerken bakılacaklar

- Bağlanamama logunda yalnızca `ex.Message` yazılır, istisnanın tam yığın bilgisi yazılmaz. Broker kapalıyken her denemede uzun bir yığın bilgisi logu doldururdu.
- Deneme sırasında broker'ın işlemi sonlandırıldığında MQTTnet kopma sebebini `NormalDisconnection` olarak bildirdi. Bu, MQTTnet'in sebep kodunu nasıl belirlediğine bağlıdır ve log metninde yanıltıcı olabilir.
- `MqttPublisher` kendi kilidini kullanır; `MqttWorker`'ın yayınladığı durum mesajı bu kilidi kullanmaz. MQTTnet'in belgelerine göre `PublishAsync` aynı anda birden fazla kez çağrılabilir; kilit yalnızca komutların sırasını korumak içindir.
- Bu sınıfların gerçek bir broker'la davranışı birim testleriyle değil, elle yapılan uçtan uca denemeyle doğrulandı (bkz. 11-TESTLER.md ve 13-ACIK-KONULAR.md).
