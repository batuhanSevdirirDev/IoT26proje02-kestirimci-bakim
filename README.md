# IoT26proje02: Kestirimci Bakım Sistemi

Bir DC fanın titreşimini, akımını ve sıcaklığını izleyen, normalden sapmayı kendi üzerinde fark edip alarm veren ESP32 cihazı ile bu verileri kaydeden ve gösteren sunucu.

**eMuderris ve Talebeleri:** Muhammed Mustafa Kaya, Batuhan Sevdirir, Esmer Ediş, İsmail Eren Demir, Muhammed Emin Gerçekçioğlu, Zeynep Gökbulut

Projenin sayfası: [eMuderris, Projelerimiz](https://sites.google.com/view/emuderris/projelerimiz#h.3lawqysawbbi)

**Sistemi tanımak için önce [`SISTEM-REHBERI.md`](SISTEM-REHBERI.md) belgesini okuyun.** Kod bilmeden okunabilir: sistemin işleyişi, bağlantılar, alarm kararı, panelin kullanımı, çalıştırma ve sık sorunlar.

```
Sensörler ve fan --- ESP32 ---(Wi-Fi, MQTT)--- Mosquitto --- Sunucu (.NET, SQLite) --- Web paneli
```

**Cihaz** (`firmware/`): Her saniye ölçüm yapar. İlk 10 saniyede normal çalışmayı öğrenir ve eşikleri hesaplar. Art arda 3 ölçüm eşiği aşarsa alarm başlatır ve kartın LED'ini yakar.

**Sunucu** (`src/Iot26.Server/`):

- Mosquitto'ya kendi yazdığı bir MQTT istemcisiyle bağlanır (Node-RED ya da hazır platform yoktur).
- Gelen ölçümleri denetler ve SQLite veritabanına yazar.
- Cihazın bildirdiği alarmları kaydeder. Cihaz sessiz kalırsa onu çevrimdışı sayar ve panelde gösterir.
- Canlı ve geçmiş grafikleri gösteren bir web paneli sunar.
- Panelden cihaza komut gönderir: kalibrasyon, sıcaklık eşiği, motor hızı (PWM).

Eşik denetimi ESP32'nin üzerinde yapılır. İnternet kopsa da cihazdaki LED uyarısı çalışmaya devam eder.


**Klasörler:**

- `firmware/`: ESP32 yazılımı (PlatformIO), donanım testleri ve belgeleri.
- `src/Iot26.Server/`: sunucu ve web paneli.
- `src/Iot26.Simulator/`: ESP32 yerine mesaj üreten program. Donanım olmadan denemek için.
- `src/Iot26.Contracts/`: MQTT konu adları ve mesaj tipleri.
- `tests/`: sunucunun testleri.
- `review/`: sunucu kodunun açıklaması. Okumaya `review/00-OKUMA-SIRASI.md` dosyasından başlayın.

**Kart olmadan hızlı deneme:** Bölüm 2'yi yapın, sunucuyu bölüm 4'teki gibi açın, simülatörü bölüm 5'teki komutla başlatın.


## 1. Gerekenler

- **.NET 10 SDK.** Kurulu olup olmadığını `dotnet --list-sdks` komutuyla görebilirsiniz.
- **Mosquitto.** İki yoldan biri yeterli:
  - Docker Desktop (önerilen, Mosquitto'yu ayrıca kurmak gerekmez).
  - Windows ya da Linux'a doğrudan kurulmuş Mosquitto 2.x.
- **PlatformIO.** Yalnız ESP32 yazılımını derlemek için (VS Code eklentisi ya da `pio` komutu).
- **Tarayıcı.** Panel internet gerektirmez. Grafik kütüphanesi Chart.js 4.4.1, sunucunun kendi dosyaları arasındadır (`src/Iot26.Server/wwwroot/lib/chart.js/`).


## 2. Şifreleri hazırlama

Mosquitto'da iki kullanıcı vardır: sunucunun kullandığı `backend` ve cihazların kullandığı `esp32`. Şifresiz bağlantı kabul edilmez.

1. `.env.example` dosyasını `.env` adıyla kopyalayın ve iki `change-me` şifresini değiştirin.
   - `Mqtt__Password`: `backend` kullanıcısının şifresi.
   - `MQTT_ESP32_PASS`: `esp32` kullanıcısının şifresi.
2. Mosquitto'nun şifre dosyasını (`mosquitto/config/passwd`) üretin:
   - Windows: `powershell -ExecutionPolicy Bypass -File scripts\make_passwd.ps1`
   - Linux / macOS: `sh scripts/make_passwd.sh`

Docker kuruluysa betikler `mosquitto_passwd` programını Docker'ın içinde çalıştırır. Docker yoksa Windows betiği bilgisayara kurulu `mosquitto_passwd.exe` programını kullanır.

`.env` ve `passwd` dosyaları `.gitignore` içindedir; depoya girmezler.


## 3. Docker ile çalıştırma

```
docker compose up -d --build
```

- Panel: http://localhost:8080
- MQTT: 1883 numaralı port
- Veritabanı dosyası: `data/iot.db`

Sunucunun ayarları `.env` dosyasından gelir. Docker'da sunucu Mosquitto'ya `mosquitto` adıyla bağlanır (`Mqtt__Host=mosquitto`).


## 4. Docker olmadan çalıştırma (geliştirme)

**Kısa yol (Windows):** İlk kurulum bir kez yapıldıktan sonra `baslat.bat` dosyasına çift tıklamak yeterlidir. Mosquitto'yu ve sunucuyu ayrı pencerelerde açar, sunucu hazır olunca paneli tarayıcıda gösterir. Aşağıdaki adımlar ilk kurulumu ve komutları anlatır.

Mosquitto iki yoldan biriyle açılır.

- **Docker'da yalnızca Mosquitto:** `docker compose up -d mosquitto`
- **Bilgisayara kurulu Mosquitto:** Depo kök klasöründen şu komutu çalıştırın:
  ```
  mosquitto -c mosquitto/config/mosquitto.local.conf -v
  ```
  Windows'ta Mosquitto kurulumu bir Windows servisi de açar. Bu servis 1883 portunu tutar ve şifresiz bağlantıya izin veren varsayılan ayarla çalışır. Önce bu servisi yönetici olarak açılmış bir PowerShell penceresinde kapatın:
  ```
  Stop-Service mosquitto
  Set-Service mosquitto -StartupType Manual
  ```

Sunucunun `backend` şifresi koda ya da `appsettings.json` dosyasına yazılmaz. Geliştirmede .NET'in kullanıcı sırları (user-secrets) özelliğiyle bir kez kaydedilir. Bu kayıt depo klasörüne değil, kullanıcı klasörüne yazılır.

```
dotnet user-secrets set "Mqtt:Password" "<.env içindeki Mqtt__Password>" --project src/Iot26.Server
dotnet run --project src/Iot26.Server
```

- Panel: http://localhost:8080
- Veritabanı dosyası: `src/Iot26.Server/data/iot.db`


## 5. Simülatör: donanım olmadan deneme

Simülatör ESP32'nin birebir aynı mesajlarını gönderir: aynı konular, aynı JSON alanları, aynı son vasiyet mesajı (LWT). İlk 10 saniye kalibrasyon yapar, sonra eşikleri (ortalama + 3 × standart sapma) yayınlar ve normal akışa geçer.

```
dotnet run --project src/Iot26.Simulator -- --device esp32-sim --scenario normal --pass <esp32 şifresi>
```

Şifre `--pass` ile verilmezse `MQTT_ESP32_PASS` ortam değişkeninden okunur. Diğer seçenekler: `--host` (varsayılan `localhost`), `--port` (varsayılan `1883`), `--user` (varsayılan `esp32`).

Senaryolar:

- **normal:** Titreşim yaklaşık 0,035 g, akım yaklaşık 180 mA. Sıcaklık 28 °C'den 35 °C'ye yavaşça çıkar.
- **imbalance:** 30. saniyede titreşim 4 katına çıkar, 60. saniyede normale döner. Bir titreşim alarmı açılır ve sonra kapanır.
- **overload:** 30. saniyeden sonra akım saniyede 2 mA, sıcaklık saniyede 0,3 °C artar. Önce akım alarmı, yaklaşık bir dakika sonra sıcaklık alarmı açılır.
- **dropout:** 20. saniyede cihaz susar. Bağlantıyı normal biçimde kapattığı için broker "offline" mesajı yayınlamaz. Sunucu cihazın koptuğunu yalnızca sessizlikten anlar ve yaklaşık 10 saniye içinde cihazı çevrimdışı gösterir.
- **sensor-fault:** Sıcaklık sensörü ilk 20 saniye hiç ölçüm vermez. Titreşim sensörü 40. saniyede kopar, 60. saniyede geri gelir. Panelde kırmızı "Sensör Arızası" uyarısı görünür ve diğer ölçümler akmaya devam eder.

Alarm kuralı cihazdakiyle aynıdır: art arda 3 ölçüm eşiği aşarsa alarm başlar, art arda 3 ölçüm eşiğin altında kalırsa alarm biter.

Simülatör `cmd` konusunu dinler ve gelen komutları uygular. Panelden **Kalibre Et** düğmesine basınca simülatör 10 saniye yeniden kalibrasyon yapar.


## 6. ESP32 yazılımı ve bağlantı bilgileri

**Karta yükleme:**

1. `firmware/include/secrets.example.h` dosyasını aynı klasöre `secrets.h` adıyla kopyalayın. Wi-Fi ağının şifresini (`AP_PASSWORD`, en az 8 karakter) ve MQTT şifresini (`MQTT_PASSWORD`, `.env` içindeki `MQTT_ESP32_PASS` ile aynı) yazın.
2. `firmware` klasöründe `pio run -e device_real_sensors -t upload` komutunu çalıştırın. Sensörler bağlı değilse `device_real_sensors` yerine `device` yazın; bu hedef sahte ölçüm üretir.
3. Bilgisayarı ESP32'nin kurduğu `IoT26-esp32-01` ağına bağlayın. ESP32 sunucuyu bu ağdaki cihazlar arasında kendisi bulur; IP adresi yazılmaz.

Sunucunun ESP32'den erişilebilmesi için `--urls http://0.0.0.0:8080` ile açılması ve Windows Güvenlik Duvarı'nda 1883 ile 8080 portlarına izin verilmesi gerekir. `baslat.bat` sunucuyu bu adresle açar. Güvenlik duvarı komutları `firmware/UCTAN-UCA-DOGRULAMA.md` bölüm 1'dedir. Pinler `firmware/include/pins.h` dosyasında, yazılımın mimarisi `firmware/CIHAZ-YAZILIMI-MIMARISI.md` belgesindedir.

**MQTT bağlantısı:**

- **Port:** 1883.
- **Kullanıcı:** `esp32`, şifre `.env` içindeki `MQTT_ESP32_PASS`.
- **İstemci kimliği:** Cihaz kimliğiyle aynı, örneğin `esp32-01`. Kimlik yalnızca küçük harf, rakam ve tire içerir, 3 ile 32 karakter arasıdır.
- **Son vasiyet mesajı (LWT):** Konu `iot26/p02/{id}/status`, içerik `offline`, QoS 1, retain açık.

Konular (`{id}` yerine cihaz kimliği yazılır):

- `iot26/p02/{id}/telemetry`: cihazdan sunucuya, her saniye, QoS 0.
- `iot26/p02/{id}/alarm`: cihazdan sunucuya, alarm başladığında ve bittiğinde, QoS 1.
- `iot26/p02/{id}/status`: cihazdan sunucuya, düz metin `online` ya da `offline`, QoS 1, retain açık.
- `iot26/p02/{id}/calib`: cihazdan sunucuya, kalibrasyon sonucu, QoS 1, retain açık.
- `iot26/p02/{id}/cmd`: sunucudan cihaza, komutlar, QoS 1.

Mesajların JSON alanları `src/Iot26.Contracts/Payloads.cs` dosyasında tanımlıdır ve `review/02-SOZLESME.md` belgesinde açıklanır. Örnek telemetri:

```json
{ "seq": 1234, "ts": 1734480000123, "vib_rms_g": 0.042, "current_ma": 187.5, "temp_c": 31.6, "pwm": 60, "state": "normal" }
```

Bir sensör ölçüm veremiyorsa mesaj yine gönderilir. O sensörün değeri yazılmaz, adı `sensor_faults` listesine eklenir (`vibration`, `current`, `temperature`). Titreşim sensörü koptuğunda:

```json
{ "seq": 1235, "ts": 1734480001123, "current_ma": 187.5, "temp_c": 31.6, "pwm": 60, "state": "normal", "sensor_faults": ["vibration"] }
```

Listede adı olmayan bir sensörün değeri eksikse sunucu mesajı reddeder. Arıza yoksa `sensor_faults` alanı yazılmaz.

`ts` milisaniye cinsinden Unix zamanıdır. ESP32 saatini sunucunun `/api/health` yanıtındaki `Date` başlığından alır; internet ve NTP gerekmez. Saat henüz alınmadıysa `0` gönderir. Sunucu 1 Ocak 2020'den eski bir zamanı da güvenilmez sayar ve yerine mesajı aldığı anı kullanır.


## 7. Mimari özeti

Sunucu tek bir ASP.NET Core uygulamasıdır. İçinde birlikte çalışan parçalar şunlardır:

- **MqttWorker:** Mosquitto'ya bağlanır, dört konuya abone olur. Bağlantı koparsa yeniden bağlanır; bekleme süresi 1 saniyeden başlar, her denemede ikiye katlanır, en fazla 30 saniye olur. Gelen mesajı hiç işlemeden 10.000 mesajlık bir kuyruğa bırakır.
- **IngestWorker ve IngestService:** Kuyruktaki mesajları sırayla okur, denetler ve veritabanına yazar. Bozuk bir mesaj loglanıp atlanır; servis durmaz.
- **LiveHub ve /api/stream:** Kaydedilen her olayı panele Server-Sent Events (SSE) ile anında iletir.
- **OfflineMonitor:** İki saniyede bir, 10 saniyedir mesaj gelmeyen çevrimiçi cihazları çevrimdışı yapar.
- **RetentionWorker:** Saatte bir, 7 günden eski telemetriyi siler. Alarmlar silinmez.
- **REST API ve panel:** `wwwroot` klasöründeki tek sayfalık panel ve `/api` altındaki uç noktalar.
- **Veritabanı:** SQLite, EF Core 10 ile. Tablolar `src/Iot26.Server/Data/IotDbContext.cs` içinde tanımlıdır. Şemayı `src/Iot26.Server/Migrations/` klasöründeki migration'lar kurar; uygulama açılışta eksik migration'ları kendisi uygular.

Sunucu kodunun ayrıntılı anlatımı `review/` klasöründedir; okumaya `review/00-OKUMA-SIRASI.md` dosyasından başlayın.

REST uç noktaları:

- `GET /api/health`: MQTT bağlantısı, veritabanı durumu, kuyruk dolduğu için atılan mesaj sayısı.
- `GET /api/devices`: cihazlar, durumları, son ölçümleri ve kalibrasyonları.
- `GET /api/devices/{id}/telemetry?from=&to=&limit=`: ölçümler. Varsayılan aralık son 10 dakikadır, en fazla 5000 satır döner. Aralık 6 saatten uzunsa ölçümler dakika dakika ortalanır. Sensör arızalıysa o ölçüm `null` döner.
- `GET /api/devices/{id}/history?from=&to=`: bir zaman aralığının grafiği. Aralığın tamamı döner; uzun aralıkta her satır daha uzun bir süreyi en düşük, ortalama ve en yüksek değerle özetler.
- `GET /api/devices/{id}/alarms?active=&from=&to=&limit=`: alarm geçmişi, varsayılan son 50 alarm.
- `POST /api/devices/{id}/commands`: komut gönderir, gövde örneği `{ "cmd": "set_pwm", "params": { "pwm": 80 } }`. İzin verilen komutlar `calibrate`, `set_threshold` (`temp` 20 ile 100 arası) ve `set_pwm` (`pwm` 0 ile 100 arası tam sayı). MQTT bağlı değilse 503 döner.
- `GET /api/stream`: canlı olay akışı (SSE).

Panelde belirli bir cihazı açmak için adrese cihaz kimliği eklenebilir: `http://localhost:8080/?device=esp32-01`


## 8. Testler

```
dotnet test
```

Testler broker gerektirmez. Her test kendi geçici SQLite dosyasını açar ve sonunda siler.

Cihaz yazılımının testleri de kart olmadan, bilgisayarda çalışır (`firmware` klasöründe):

```
pio test -e native -e native_app
```


## 8.1 Veritabanı şemasını değiştirme

Şema elle yazılan bir SQL dosyasında değil, EF Core migration'larındadır. Migration aracı (`dotnet-ef`) depoya yerel araç olarak kuruludur; yeni bir bilgisayarda depo kök klasöründe bir kez şu komutu çalıştırın:

```
dotnet tool restore
```

Şemayı değiştirmek için önce `src/Iot26.Server/Data/` altındaki tablo sınıfını ya da `IotDbContext.OnModelCreating` içeriğini değiştirin, sonra yeni bir migration üretin:

```
dotnet tool run dotnet-ef migrations add <DegisiklikAdi> --project src/Iot26.Server --output-dir Migrations
```

Uygulama bir sonraki açılışta yeni migration'ı veritabanına kendisi uygular. Üretilen SQL'i görmek için:

```
dotnet tool run dotnet-ef migrations script --project src/Iot26.Server
```


## 9. Sorun giderme

**Sunucu açılırken "table ... already exists" hatası veriyor.**
Veritabanı dosyası, EF Core'a geçmeden önceki sürümle (`schema.sql`) oluşturulmuş. O dosyada EF Core'un migration geçmişi tablosu yoktur. Eski dosyayı silin ya da başka bir adla saklayın; uygulama açılışta yenisini oluşturur.

**Sunucu açılmıyor: "DataAnnotation validation failed for 'MqttOptions' ... The Password field is required".**
Şifre tanımlı değil. Geliştirmede 4. bölümdeki `dotnet user-secrets set` komutunu çalıştırın. Docker'da `.env` dosyasındaki `Mqtt__Password` satırını denetleyin.

**Logda "MQTT'ye bağlanılamadı ... not authorised" yazıyor.**
`passwd` dosyası `.env` ile uyuşmuyor. Şifreyi değiştirdiyseniz 2. bölümdeki betiği yeniden çalıştırın ve Mosquitto'yu yeniden başlatın.

**Bilgisayara kurulu Mosquitto açılmıyor: "Only one usage of each socket address".**
1883 portunu Windows'un Mosquitto servisi tutuyor. 4. bölümdeki `Stop-Service` komutlarını yönetici olarak çalıştırın.

**ESP32 bağlanamıyor ama simülatör bağlanıyor.**
Windows Güvenlik Duvarı'nda 1883 portu için gelen bağlantı kuralı ekleyin. Bilgisayarın ESP32'nin `IoT26-esp32-01` ağına bağlı olduğunu denetleyin.

**Linux'ta Docker ile sunucu veritabanını oluşturamıyor ("unable to open database file").**
.NET konteyneri 1654 numaralı kullanıcıyla çalışır. `data` klasörüne bu kullanıcının yazabilmesi için bir kez `sudo chown 1654 data` çalıştırın.

**Panelde grafikler boş.**
Grafik çerçeveleri var ama çizgi yoksa son 5 dakikada cihazdan ölçüm gelmemiştir; eski kayıtlar için grafiklerin üstündeki **1 Saat** gibi bir aralık seçin. Grafik çerçeveleri de yoksa tarayıcının geliştirici konsolunda (F12) `lib/chart.js/chart.umd.js` dosyasının yüklenip yüklenmediğine bakın. Sağ üstteki "Canlı" göstergesi kırmızıysa tarayıcı `/api/stream` adresine bağlanamıyordur.
