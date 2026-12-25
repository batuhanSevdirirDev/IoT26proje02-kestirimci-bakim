# İnceleme Belgeleri: Okuma Sırası

Bu klasör, IoT26 Proje 02 sunucusunun kodunu okuyup denetlemek isteyenler için hazırlandı. Belgeler kodun yerini tutmaz. Her belge bir kaynak dosya grubunu anlatır; belgeyi okurken ilgili dosyayı yanında açık tutmanız önerilir.

Belgelerde kod satır numarasıyla değil, dosya ve işlev adıyla anılır. Satır numaraları kod değiştikçe kayar, işlev adları kaymaz.

Belgelerde geçen **şartname**, projenin başında yazılan sunucu gereksinimleri belgesidir ve depoda yer almaz. Şartnameden ayrılınan yerler 13-ACIK-KONULAR.md içinde açıklanır.


## Önerilen sıra

1. **01-MIMARI.md**: Sistemin parçaları, bir mesajın baştan sona izlediği yol, veritabanı tabloları, aynı anda çalışan işler, açılış ve kapanış sırası. Önce bunu okuyun; diğer belgeler bunun üzerine kurulur.
2. **02-SOZLESME.md**: `Iot26.Contracts` projesi. MQTT konu adları ve JSON mesaj tipleri. Sunucu ile simülatörün ortak kullandığı tek kod.
3. **03-MQTT.md**: Mosquitto ile bağlantıyı kuran ve açık tutan `MqttWorker`, komut gönderen `MqttPublisher`.
4. **04-MESAJ-ISLEME.md**: Gelen mesajın kuyruğa girmesi, denetlenmesi ve iş kurallarının uygulanması (`IngestQueue`, `PayloadValidator`, `IngestService`, `DeviceStatusTracker`, `IngestWorker`).
5. **05-VERITABANI.md**: EF Core ile SQLite: tablo tanımları, migration, bağlantı ayarları ve dört tabloya erişen sınıfların her işlemi.
6. **06-CANLI-AKIS.md**: Olayların tarayıcıya anında iletilmesi (`LiveHub`, `/api/stream`).
7. **07-IZLEME-SERVISLERI.md**: Sessiz cihazı çevrimdışı yapan `OfflineMonitor` ve eski veriyi silen `RetentionWorker`.
8. **08-API.md**: `Program.cs` içindeki servis kayıtları ve REST uç noktaları.
9. **09-PANEL.md**: Tarayıcıda çalışan panel (`wwwroot` klasörü).
10. **10-SIMULATOR.md**: ESP32 yerine mesaj üreten konsol uygulaması.
11. **11-TESTLER.md**: Testlerin neyi doğruladığı ve neyi doğrulamadığı.
12. **12-CALISTIRMA-DOSYALARI.md**: Proje dosyaları, ayar dosyaları, Mosquitto ayarı, şifre betikleri, Docker dosyaları.
13. **13-ACIK-KONULAR.md**: Karar bekleyen iki hata, şartnameden ayrılınan yerler, denenmemiş kısımlar.


## Sözlük

Belgelerde geçen terimler ve kodda karşılık geldikleri yerler:

- **MQTT:** Cihazların küçük mesajlar gönderdiği ağ protokolü. Cihazlar birbirine değil, aradaki bir sunucuya bağlanır.
- **Broker:** MQTT mesajlarını alan ve abone olanlara dağıtan sunucu. Bu projede Mosquitto.
- **Konu (topic):** Her MQTT mesajının adresi. Örnek: `iot26/p02/esp32-01/telemetry`. Bir istemci bir konuya abone olursa o konuya gelen her mesajı alır.
- **Konu filtresi ve `+`:** Abonelikte `+` işareti tek bir seviyedeki her değeri kabul eder. `iot26/p02/+/telemetry` filtresi bütün cihazların telemetrisini kapsar.
- **QoS (hizmet kalitesi):** QoS 0 mesajın en fazla bir kez gönderildiğini, kaybolabileceğini söyler. QoS 1 mesajın en az bir kez ulaştırılacağını, gerekirse tekrar gönderileceğini söyler.
- **Retain (saklı mesaj):** Broker bu bayrakla gelen son mesajı saklar ve o konuya sonradan abone olan her istemciye hemen gönderir.
- **Son vasiyet mesajı (LWT, Last Will and Testament):** İstemci bağlanırken broker'a bıraktığı mesaj. Bağlantı düzgün kapatılmadan koparsa broker bu mesajı yayınlar. Bu projede içerik `offline`.
- **MQTTnet:** .NET için MQTT istemci kütüphanesi. Kodda `IMqttClient` arayüzü olarak görünür.
- **SSE (Server-Sent Events):** Tarayıcının açık tuttuğu tek bir HTTP yanıtı. Sunucu bu yanıta olayları metin satırları olarak yazar. Tarayıcıdaki karşılığı `EventSource` nesnesidir.
- **BackgroundService:** .NET'te uygulama açıkken arka planda sürekli çalışan servis sınıfı. `ExecuteAsync` işlevi servisin ana döngüsüdür, `StopAsync` uygulama kapanırken çağrılır.
- **IHostedService:** BackgroundService'in temelindeki arayüz. Uygulama açılırken `StartAsync`, kapanırken `StopAsync` çağrılır.
- **Channel (`System.Threading.Channels`):** İki iş arasında güvenli veri aktaran kuyruk. Bir taraf `Writer` ile yazar, diğer taraf `Reader` ile okur.
- **Servis kaydı (bağımlılık enjeksiyonu):** `Program.cs` içinde `builder.Services.AddSingleton<...>()` satırlarıyla hangi sınıfın nasıl oluşturulacağı bildirilir. Bir sınıf kurucusunda başka bir sınıfı parametre olarak isterse .NET onu otomatik verir. `Singleton`, uygulama boyunca tek bir nesne oluşturulduğu anlamına gelir.
- **EF Core (Entity Framework Core):** .NET'in veritabanı kütüphanesi. Tablolar C# sınıflarıyla tanımlanır, sorgular C# ile (LINQ) yazılır ve kütüphane bunları SQL'e çevirir. İlk sürümde SQL'i elle yazdıran Dapper kullanılıyordu; 20 Aralık 2026'da EF Core'a geçildi.
- **DbContext ve `IDbContextFactory`:** `DbContext`, EF Core'da veritabanıyla bir çalışma oturumunu temsil eden nesnedir; bu projede adı `IotDbContext`. Aynı anda iki iş tarafından kullanılamaz. `IDbContextFactory` her işlem için yeni bir `DbContext` üretir.
- **Migration:** Şemanın adım adım tanımı. `dotnet ef migrations add` komutu, C# tablo tanımlarıyla son migration arasındaki farktan yeni bir adım üretir. Uygulama açılışta henüz uygulanmamış adımları veritabanına uygular.
- **`ExecuteUpdateAsync` ve `ExecuteDeleteAsync`:** EF Core'da satırları belleğe okumadan tek bir `UPDATE` ya da `DELETE` komutu üreten işlevler. `Where` koşulu komutun içinde kalır.
- **Kısmi benzersiz indeks:** Yalnızca belirli bir koşulu sağlayan satırları kapsayan benzersiz indeks. Bu projede `ux_alarm_open` yalnızca açık (`ended_at` boş) alarmları kapsar.
- **WAL (Write-Ahead Logging):** SQLite'ın bir yazma kipi. Bir bağlantı yazarken diğer bağlantıların okumaya devam edebilmesini sağlar.
- **ProblemDetails:** HTTP hata yanıtları için standart JSON biçimi. `title`, `status`, `detail` alanları vardır. İçerik türü `application/problem+json`.
- **TimeProvider ve FakeTimeProvider:** Saati soyutlayan .NET sınıfları. Sunucu saati `TimeProvider` üzerinden okur. Testlerde yerine `FakeTimeProvider` verilir ve saat yalnızca test `Advance` çağırınca ilerler.
- **WebApplicationFactory:** API testlerinde sunucuyu ağ portu açmadan bellekte çalıştıran test sınıfı.
- **Epoch ms:** 1 Ocak 1970 00:00 UTC'den bu yana geçen milisaniye sayısı. Bütün zaman alanları bu biçimdedir.


## Klasör yapısı

```
IoT26proje02/
  Iot26.sln
  Directory.Build.props          bütün projelere uygulanan derleme ayarları
  dotnet-tools.json              depoya kurulu yerel araçlar (dotnet-ef)
  docker-compose.yml
  .env.example                   şifre ve ayar şablonu
  README.md                      kurulum ve çalıştırma
  mosquitto/config/              Mosquitto ayar dosyaları
  scripts/                       şifre dosyası üreten betikler
  src/
    Iot26.Contracts/             konu adları ve mesaj tipleri (sunucu + simülatör)
    Iot26.Server/
      Program.cs                 servis kayıtları ve uç noktalar
      Options/                   ayar sınıfları
      Mqtt/                      Mosquitto bağlantısı ve komut gönderme
      Ingest/                    gelen mesajın denetlenmesi ve işlenmesi
      Data/                      EF Core ile SQLite erişimi
        Entities/                tablo sınıfları
      Migrations/                şema adımları (dotnet ef üretir)
      Live/                      canlı olay dağıtımı
      Monitoring/                çevrimdışı denetimi ve eski veri silme
      Api/                       REST ve SSE uç noktaları
      wwwroot/                   panel (HTML, CSS, JavaScript)
    Iot26.Simulator/             ESP32 yerine mesaj üreten konsol uygulaması
  tests/
    Iot26.Server.Tests/          birim ve API testleri
  firmware/                      ESP32 yazılımı (belgeleri kendi klasöründe)
  review/                        bu belgeler
  baslat.bat                     Windows'ta Mosquitto'yu ve sunucuyu birlikte açar
```
