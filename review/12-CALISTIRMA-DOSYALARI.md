# 12. Proje, Ayar ve Çalıştırma Dosyaları

Kod dışındaki dosyalar: derleme ayarları, uygulama ayarları, Mosquitto ayarı, şifre betikleri ve Docker dosyaları.


## Derleme

**`Directory.Build.props`:** Depodaki bütün projelere uygulanır.
- `TargetFramework` = `net10.0`.
- `Nullable` = `enable`: bir değişkenin boş olabileceği tipte açıkça belirtilir (`string?`); derleyici boş olabilecek değerin denetimsiz kullanımında uyarır.
- `TreatWarningsAsErrors` = `true`: her uyarı derlemeyi durdurur. Kod uyarısız derleniyor.
- `ImplicitUsings` = `enable`: sık kullanılan `using` satırları otomatik eklenir.

**`Iot26.sln`:** Dört projeyi içerir. .NET 10 varsayılan olarak yeni `.slnx` biçimini üretir; şartname `Iot26.sln` istediği için eski biçim seçildi.

**Proje dosyaları ve paketler:**
- `Iot26.Contracts.csproj`: paket yok.
- `Iot26.Server.csproj`: `MQTTnet` 5.2.0.1603, `Microsoft.EntityFrameworkCore.Sqlite` 10.0.16, `Microsoft.EntityFrameworkCore.Design` 10.0.16. Geliştirme şifresi için `UserSecretsId` (`iot26-proje02-server`).
  - `Design` paketi `PrivateAssets=all` ile eklendi. Yalnızca `dotnet ef migrations add` komutu için gerekir; yayınlanan programa ve bu projeye başvuran test projesine geçmez.
  - İlk sürümdeki `Microsoft.Data.Sqlite` ve `Dapper` başvuruları ile gömülü `schema.sql` kaynağı 20 Aralık 2026'da kaldırıldı. Microsoft.Data.Sqlite artık EF Core'un SQLite paketiyle dolaylı olarak gelir; testlerdeki `SqliteConnection.ClearAllPools` çağrısı bu yolla çalışır.
- `Iot26.Simulator.csproj`: `MQTTnet`.
- `Iot26.Server.Tests.csproj`: `Microsoft.NET.Test.Sdk`, `xunit`, `xunit.runner.visualstudio`, `Microsoft.AspNetCore.Mvc.Testing`, `Microsoft.Extensions.TimeProvider.Testing`. Şartnamedeki paket listesinde `Microsoft.NET.Test.Sdk` ve `xunit.runner.visualstudio` yoktu; testlerin `dotnet test` ile çalışabilmesi için ikisi de gereklidir.

**`dotnet-tools.json`:** Depoya kurulu yerel araçların listesi. İçinde yalnızca `dotnet-ef` 10.0.16 vardır. .NET 10 bu dosyayı kök klasöre koyar; eski sürümler `.config/dotnet-tools.json` yolunu kullanırdı. Başka bir bilgisayarda depo kök klasöründe bir kez `dotnet tool restore` çalıştırmak aracı kurar. Araç şöyle çağrılır:
```
dotnet tool run dotnet-ef migrations add <Ad> --project src/Iot26.Server --output-dir Migrations
dotnet tool run dotnet-ef migrations script --project src/Iot26.Server
```

**`src/Iot26.Server/Migrations/`:** `dotnet ef` aracının ürettiği şema adımları: `InitialCreate` (ilk şema), `AllowMissingSensorValues` (arızalı sensörün değeri boş olabilir), `AddAlarmEndUnknown` (`end_unknown` sütunu), `RemoveOfflineAlarms` (eski çevrimdışı alarmlarını siler). Her adımın bir de `.Designer.cs` dosyası vardır. `IotDbContextModelSnapshot.cs` modelin son hâlini tutar. Bu dosyalar elle düzenlenmez; şema değişikliği tablo sınıfları ya da `IotDbContext.OnModelCreating` üzerinden yapılır ve yeni bir migration üretilir.


## Uygulama ayarları

**`src/Iot26.Server/appsettings.json`:**
- `Logging`: log düzeyleri. `Console.FormatterName = "simple"` ve `TimestampFormat = "HH:mm:ss "` ile her log satırının başına saat yazılır. Şartnamede yoktu; denemede bir olayın ne zaman olduğunu logdan okuyabilmek için eklendi.
  - `Microsoft.EntityFrameworkCore` = `Warning`. Bu satır olmasaydı EF Core çalıştırdığı her SQL komutunu bilgi düzeyinde loglardı ve her telemetri mesajı log'a birkaç satır eklerdi. Bir sorgunun ürettiği SQL'i görmek gerekirse geçici olarak `Information` yapılabilir.
- `Mqtt`: `Host = localhost`, `Port = 1883`, `Username = backend`, `ClientId = iot26-server`. Şifre yok.
- `Storage`: `DbPath = data/iot.db`, `RetentionDays = 7`.
- `Monitor`: `OfflineAfterSeconds = 10`.

**`src/Iot26.Server/Properties/launchSettings.json`:** Yalnızca `dotnet run` ile kullanılır. Adres `http://localhost:8080`, ortam `Development`. Docker'da bu dosya kullanılmaz; orada port `ASPNETCORE_HTTP_PORTS=8080` ile verilir.

**`.env.example`:** Şartnamedeki şablonun aynısı. Docker'daki sunucu ayarları ve iki MQTT kullanıcısının şifreleri. Kopyası olan `.env` depoya girmez.


## Mosquitto

**`mosquitto/config/mosquitto.conf`:** Docker için. Şartnamedekinin aynısı: 1883 portunda bütün ağ arayüzlerinde dinler, şifresiz bağlantıya izin vermez, şifre dosyası `/mosquitto/config/passwd`, kalıcılık açık.

**`mosquitto/config/mosquitto.local.conf`:** Bilgisayara kurulu Mosquitto için. Yollar Docker içindeki tam yollar yerine depo kök klasörüne göre göreli yazıldı (`mosquitto/config/passwd`). Bu yüzden komut depo kök klasöründen çalıştırılmalı. Şartnamede yoktu; Docker'sız geliştirme için eklendi.

1883 portunu Windows'un Mosquitto servisi tutuyorsa önce o servis durdurulmalı (README, bölüm 4). Dosya 24 Aralık 2026'da 1883 portunda, gerçek kartla kullanıldı. Klasör yolunda "ı" gibi bir harf varsa tam yol Mosquitto'da sorun çıkarabilir; göreli yolda sorun görülmedi.


## Şifre betikleri

İkisi de `.env` dosyasından dört değeri okur (`Mqtt__Username`, `Mqtt__Password`, `MQTT_ESP32_USER`, `MQTT_ESP32_PASS`), biri boşsa durur, şifrelerden biri hâlâ `change-me` ise uyarır ve `mosquitto/config/passwd` dosyasını baştan üretir.

**`scripts/make_passwd.sh` (Linux/macOS):** `mosquitto_passwd` programını `eclipse-mosquitto:2` Docker görüntüsünün içinde çalıştırır. Şifreler komut satırına yazılmaz, ortam değişkeniyle (`docker run -e`) konteynere aktarılır; böylece makinedeki işlem listesinde görünmezler. Dosyanın sahibi konteynerdeki `mosquitto` kullanıcısı yapılır ve izni `0700` olur.

**`scripts/make_passwd.ps1` (Windows):** Docker kuruluysa aynı yolu izler. Docker yoksa bilgisayara kurulu `mosquitto_passwd.exe` programını kullanır. Dosya BOM'lu UTF-8 olarak kaydedildi; Windows PowerShell 5.1, BOM'suz dosyalardaki Türkçe karakterleri bozuk okur.

Windows betiğinin yerel `mosquitto_passwd.exe` yolu denendi ve çalıştı. İki betiğin Docker yolu denenmedi.


## Docker

**`src/Iot26.Server/Dockerfile`:** İki aşamalı.
1. `mcr.microsoft.com/dotnet/sdk:10.0` görüntüsünde önce yalnızca proje dosyaları kopyalanıp paketler indirilir (kod değişip proje dosyaları değişmediğinde Docker bu adımı önbellekten kullanır), sonra kod kopyalanıp `dotnet publish` çalışır.
2. `mcr.microsoft.com/dotnet/aspnet:10.0` görüntüsüne yalnızca yayın klasörü kopyalanır. Port 8080.

Derleme bağlamı depo kök klasörüdür, çünkü sunucu `Iot26.Contracts` projesine ve kökteki `Directory.Build.props` dosyasına ihtiyaç duyar.

**`docker-compose.yml`:** İki servis.
- `mosquitto`: `eclipse-mosquitto:2`, port 1883, ayar, veri ve log klasörleri bağlanır.
- `server`: yukarıdaki Dockerfile ile derlenir, port 8080, ayarlar `env_file: .env`, veri klasörü `./data:/data`, `mosquitto` servisinden sonra başlar.

**`.dockerignore`:** `bin`, `obj`, `.env`, `data`, `mosquitto` ve `tests` klasörleri derleme bağlamına gönderilmez. `bin` ve `obj` gönderilseydi bilgisayardaki derleme çıktıları konteynerdeki derlemeye karışabilirdi.

Geliştirme bilgisayarında Docker kurulu olmadığı için Dockerfile ve compose dosyası hiç çalıştırılmadı.

Linux'ta bilinen bir izin konusu: .NET 8 ve sonrasının resmî görüntüleri uygulamayı 1654 numaralı kullanıcıyla çalıştırır. Bilgisayardaki `data` klasörüne bu kullanıcının yazma izni yoksa SQLite dosyayı oluşturamaz. README'de `sudo chown 1654 data` çözümü yazılı.


## `.gitignore`

Derleme çıktıları (`bin`, `obj`), gizli bilgiler (`.env`, `mosquitto/config/passwd`) ve çalışma sırasında oluşan veriler (`mosquitto/data`, `mosquitto/log`, en üstteki `data` klasörü, `*.db` dosyaları) depoya girmez. ESP32 yazılımının kendi `.gitignore` dosyası vardır (`firmware/.gitignore`); derleme çıktılarını, seri ekran kayıtlarını (`logs/`) ve şifrelerin bulunduğu `include/secrets.h` dosyasını dışarıda tutar.

`.gitattributes` satır sonlarını belirler: `.sh` dosyaları LF, `.bat` ve `.ps1` dosyaları CRLF ile alınır.

`/data/` satırının başındaki `/` gereklidir. Yalnızca `data/` yazılırsa git, büyük-küçük harf ayırmayan Windows'ta `src/Iot26.Server/Data` kaynak klasörünü de yok sayar ve depo derlenmez. 24 Aralık 2026'da düzeltildi. Geliştirme veritabanı da bu klasörde durur (`iot.db`); onu `*.db` satırları dışarıda tutar.
