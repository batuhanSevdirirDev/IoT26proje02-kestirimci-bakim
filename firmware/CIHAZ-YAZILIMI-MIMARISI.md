# IoT26 Proje 02 Cihaz Yazılımı: Yazılım Mimarisi Tasarımı

- **Durum:** Uygulandı. Belge kod yazılmadan önce hazırlandı; bu yüzden bazı yerlerde gelecek zaman kullanır.
- **Tarih:** 20 Aralık 2026
- **Kimin için:** Yazılımı geliştirecek ya da inceleyecek kişiler.
- **Amaç:** ESP32'nin sunucuyla şartnamedeki MQTT sözleşmesine göre konuşan asıl yazılımını tanımlamak. Çevre birimleri henüz tamamlanmadığı için yazılım önce sahte (mock) sensör verisiyle çalışacak ve bütün sistem uçtan uca bu veriyle doğrulanacak. Gerçek sensörler geldikçe sahte kaynakların yerine takılacak.
- **Güncelleme (20 Aralık 2026, aynı gün):** Demo, Wi-Fi yönlendiricisi olmayan bir odada yapılacak. Bu yüzden ağ düzeni değişti:
  - Ağı ESP32 kurar, bilgisayar ona bağlanır. ESP32 sunucunun adresini bağlı cihazlar arasında arayarak bulur.
  - Saat NTP'den değil, sunucunun HTTP yanıtlarındaki `Date` başlığından alınır.
  - Bağlantı yokken telemetri RAM'de saklanır ve bağlanınca gönderilir.
  - Panelin grafik kütüphanesi sunucuya alınır.
  
  Kararlar bölüm 19.1'de, değişen yerler bölüm 4.3, 12, 17.2 ve 21'de.
- **İlgili belgeler (21 Aralık 2026):**
  - `TELEMETRI-ALARM-DEGERLENDIRMESI.md`: Bu tasarımın telemetri ve alarm akışındaki bilinen eksikleri ve önerilen değişiklikler. Kod önce bu tasarım belgesinin (`CIHAZ-YAZILIMI-MIMARISI.md`) bugünkü hâline göre yazılır; değişiklikler denemelerden sonra, karar verilirse uygulanır.
  - `MIMARI-INCELEME.md`: Bu tasarımın ve yazılan kodun eleştirel incelemesi, standartlarla karşılaştırma ve seçilen telemetri/alarm yöntemi.
- **Uygulama durumu (21 Aralık 2026):** Aşama 1-5'in kodu yazıldı ve derlendi; 24 Aralık 2026'da kartta denendi, sonuçlar `UCTAN-UCA-DOGRULAMA.md` bölüm 4'te. Kodun bu belgeden ayrıldığı yerler `MIMARI-INCELEME.md` bölüm 5.16'da. En önemlisi gönderim yöntemidir: `esp_mqtt_client_enqueue` yerine ayrı bir yayın görevi ve `esp_mqtt_client_publish` kullanılıyor (bölüm 12.3 buna göre güncellendi).

Belgede kod satır numarasıyla değil, dosya ve işlev adıyla anılır.


## 0. Geliştirici için okuma notu

1. Önce bu belgenin tamamını, sonra şu dosyaları okuyun:
   - Şartname: projenin başında yazılan sunucu gereksinimleri belgesi. Depoda yer almaz. Cihazı ilgilendiren kısmı, yani MQTT sözleşmesi, bölüm 2'de ve kök `README.md` dosyasında özetlenir.
   - Sunucunun mesaj tipleri ve konu adları: `../src/Iot26.Contracts/Topics.cs`, `../src/Iot26.Contracts/Payloads.cs`.
   - Sunucunun gelen mesajı nasıl denetlediği: `../src/Iot26.Server/Ingest/PayloadValidator.cs`.
   - Sunucu tarafının simülatörü: `../src/Iot26.Simulator/DeviceSimulator.cs`, `ThresholdDetector.cs`, `Scenarios.cs`. Cihazdaki izleme mantığı bunlarla aynı davranmalı (bkz. bölüm 9).
   - Bu klasördeki mevcut sürücüler: `src/mpu6050_raw.*`, `src/current_sensor.*`, `src/fan.*`, `src/i2c_util.*`, `src/vibration.*`, `src/log.*`, `src/relays.*`, `lib/signal_math/*`, `include/pins.h`, `include/config.h`.
2. Bölüm 19'daki kararlar proje ekibine sorulmadan uygulamaya geçilmez. Her kararın yanında önerilen seçenek yazılı.
3. Bölüm 18'deki aşamalar sırayla uygulanır. Bir aşamanın kabul ölçütü sağlanmadan sonrakine geçilmez.
4. Kod kuralları bölüm 15'te. Bu klasördeki mevcut kod bu kurallara uyuyor; yeni kod da aynı biçimde yazılmalı.
5. Mevcut iki test hedefi (`mpu_test`, `fan_current_test`) bozulmamalı. Yeni hedef onların yanına eklenir.


## 1. Kapsam

**Bu yazılımın yaptığı işler:**
- Titreşim, akım ve sıcaklığı ölçer. Her saniye bir telemetri mesajı üretir.
- Açılışta ya da komutla 10 saniyelik kalibrasyon yapar ve titreşim ile akım için eşik hesaplar.
- Eşik denetimini cihazın kendisinde yapar. Art arda 3 ölçüm eşiği aşarsa alarm başlar, art arda 3 ölçüm eşiğin altında kalırsa alarm biter.
- Alarm durumunu kartın LED'iyle gösterir. Bu gösterim Wi-Fi ya da MQTT bağlantısı olmasa da çalışır.
- Fanı PWM ile sürer. Fanın hızını sunucudan gelen komut belirler.
- Sunucuyla MQTT üzerinden şartnamedeki sözleşmeye göre konuşur: telemetri, alarm, durum ve kalibrasyon mesajlarını gönderir; komutları alır.
- Kendi Wi-Fi ağını kurar (erişim noktası kipi). Sunucunun çalıştığı bilgisayar bu ağa bağlanır. ESP32 sunucunun adresini bağlı cihazlar arasında arayarak bulur.
- Saatini sunucudan alır. Bağlantı yokken ölçümleri RAM'de 10 dakikaya kadar saklar ve bağlanınca gönderir.
- Her sensör için gerçek ya da sahte kaynak, derleme sırasında seçilir.

**Bu sürümde olmayanlar:**
- Kablosuz yazılım güncellemesi (OTA).
- TLS ile şifreli MQTT. Şartname ve sunucu şifresiz 1883 portunu kullanıyor.
- Wi-Fi bilgisinin telefondan girilmesi. Ağ adı ve şifre derleme sırasında verilir.
- Komut onayı. Şartname bu sürüm için istemiyor.
- NTP. Demoda internet olmadığı için kullanılmaz; saat sunucudan alınır (bölüm 12.2).
- Ölçümlerin flash belleğe yazılması. Saklama yalnızca RAM'de yapılır; elektrik kesilirse saklananlar kaybolur.


## 2. Sistemdeki yeri ve sunucunun cihazdan beklediği şeyler

Cihaz, Mosquitto broker'ına `esp32` kullanıcısıyla bağlanır. Sunucu aynı broker'a `backend` kullanıcısıyla bağlıdır. Cihaz sunucuyla doğrudan konuşmaz; bütün iletişim broker üzerindendir.

### 2.1 Konular

`{id}` cihaz kimliğidir, örneğin `esp32-01`.

- **`iot26/p02/{id}/telemetry`:** Cihazdan sunucuya, her saniye, QoS 0, retain kapalı.
- **`iot26/p02/{id}/alarm`:** Cihazdan sunucuya, alarm başlayınca ve bitince, QoS 1, retain kapalı.
- **`iot26/p02/{id}/status`:** Cihazdan sunucuya, düz metin `online` ya da `offline`, QoS 1, retain açık. `offline` değerini cihaz değil, son vasiyet mesajı olarak broker yayınlar.
- **`iot26/p02/{id}/calib`:** Cihazdan sunucuya, kalibrasyon sonucu, QoS 1, retain açık.
- **`iot26/p02/{id}/cmd`:** Sunucudan cihaza, komutlar, QoS 1.

### 2.2 Sunucunun reddettiği durumlar

Sunucu (`PayloadValidator`) aşağıdaki durumlarda mesajı **tümüyle** reddeder: ölçüm kaydedilmez, panelde görünmez, yalnızca sunucu loguna bir uyarı düşer. Cihaz bu durumların hiçbirini üretmemelidir.

- **Telemetride zorunlu alanlar:** `vib_rms_g`, `current_ma`, `temp_c`, `state`. Biri eksikse ya da `null` ise mesaj reddedilir. ArduinoJson `NaN` değerini `null` olarak yazar; bu yüzden NaN bir değer gönderilirse alan eksik sayılır. Tek istisna arızalı sensördür: adı `sensor_faults` listesinde olan sensörün değeri eksik olabilir (karar 5, 24 Aralık 2026).
- **`sensor_faults`:** varsa yalnızca `vibration`, `current` ve `temperature` içerebilir.
- **Sayılar sayı olarak yazılmalı.** `"31.6"` gibi tırnaklı bir sayı reddedilir.
- **Değer aralıkları:**
  - `vib_rms_g` sıfır ya da pozitif.
  - `current_ma` sıfır ya da pozitif. Eksi akım reddedilir (bkz. bölüm 8.2 ve karar 6).
  - `temp_c` -50 ile 250 arasında.
  - `pwm` varsa 0 ile 100 arasında tam sayı.
  - `seq` ve `ts` varsa sıfır ya da pozitif.
- **`state`:** `calibrating`, `normal`, `warning`, `alarm` değerlerinden biri.
- **Alarm mesajı:** `type` yalnızca `vibration`, `current` ya da `temperature`; `event` yalnızca `start` ya da `end`.
- **Kalibrasyon mesajı:** `vib.threshold`, `current.threshold` ve `temp.threshold` zorunlu.
- **Cihaz kimliği:** yalnızca küçük harf, rakam ve tire içerebilir ve 3 ile 32 karakter arasında olmalı (`^[a-z0-9-]{3,32}$`). Kimlik geçersizse sunucu o cihazın hiçbir mesajını işlemez.

Sunucu, tanımadığı fazladan alanları yok sayar. Bunu bir test doğruluyor: `PayloadValidatorTests.Telemetry_WithUnknownExtraFields_IsAccepted`.

### 2.3 Sunucunun zaman ve çevrimdışı davranışı

- **`ts` alanı:** 1 Ocak 2020'den eski, `0` ya da eksik bir `ts` güvenilmez sayılır ve yerine sunucunun mesajı aldığı an kullanılır. Cihaz saati henüz alamadıysa (bölüm 12.2) `ts` alanına `0` yazmalı.
- **Çevrimdışı sayılma:** Sunucu, çevrimiçi bir cihazdan 10 saniye hiç mesaj gelmezse onu çevrimdışı sayar. Cihaz yeniden telemetri gönderince sunucu cihazı çevrimiçi yapar. Çevrimdışı olmak 24 Aralık 2026'dan beri alarm olarak kaydedilmiyor.
- **`seq` alanı:** Sunucu `seq` değerinin bir öncekine göre düşmesini "cihaz yeniden başladı", birden fazla artmasını "paket kaybı" olarak loglar. Mesajı reddetmez. Cihaz yeniden başlamışsa sunucu, öncesinden açık kalan alarmları "bitişi bilinmiyor" olarak kapatır (24 Aralık 2026). Bu yüzden `seq` her açılışta sıfırdan başlamalı ve gönderim sırası korunmalıdır.
- **Tekrarlanan alarm olayları:** Aynı alarm için ikinci bir `start` gelirse sunucu yeni alarm açmaz, yalnızca tepe değeri günceller. Tekrarı, mesajın bir önceki alarm mesajıyla birebir aynı olmasından anlar; bu yüzden cihaz bir olayı yeniden gönderirken içeriğini değiştirmemelidir. `ts` değeri daha yeni olan bir `start` ise yeni alarm sayılır ve eskisi "bitişi bilinmiyor" olarak kapatılır. Açık alarm yokken gelen `end` hiçbir şeyi değiştirmez. Bu yüzden cihazın bir alarm olayını iki kez göndermesi zararsızdır (bkz. bölüm 12.6).

### 2.4 Sunucu tarafında bilinen iki açık hata

Bu iki hata `../review/13-ACIK-KONULAR.md` içinde anlatılıyor. Uçtan uca denemelerde beklenen sonucu etkiledikleri için burada da yazılı:

1. Broker ya da sunucu kapalı kalırsa sunucu, çalışan cihazları da 10 saniye sonra çevrimdışı sayar; ilk telemetriyle düzelir.
2. Sunucu yeniden bağlanınca broker'ın sakladığı `online` durum mesajını cihazdan yeni gelmiş gibi işler.

Bölüm 17'deki denemeler bu iki davranışı "sunucu hatası, cihaz hatası değil" diye ayrıca belirtir.


## 3. Donanım ve bugünkü durumu

**Kart:** ESP32-WROOM-32E tabanlı 4 röleli kart, PlatformIO kart adı `esp32dev`. USB yok; yükleme USB-TTL dönüştürücüyle yapılır. Arduino çekirdeği 2.0.17 (`platform = espressif32@6.9.0`), ESP-IDF 4.4 tabanlı.

Pinler `include/pins.h` dosyasındadır ve bu tasarım hiçbir pini değiştirmez. Bütün sistemin bağlantı şeması `README.md` bölüm 1'dedir.

**L9110 fan modülü (GPIO16 INA, GPIO17 INB)**
- Durum: Bağlı ve kartta denendi. `fan_current_test` 11 denetimden geçti, 1 uyarı verdi.
- Sürücü: `src/fan.*`. `analogWrite` ile 8 bit PWM, frekans 1050 Hz (`FAN_PWM_FREQUENCY_HZ`). Çekirdeğin varsayılanı 1000 Hz'tir. Neden değiştirildiği bölüm 7.6'daki uygulama notlarında.

**ACS712 30 A akım sensörü (GPIO34, ESP32'nin kendi ADC'si)**
- Durum: Bağlı ve çalışıyor.
- Sorun 1: Ölçülen akım **eksi** çıkıyor, çünkü IP+ ve IP− uçları ters bağlı. Proje ekibinin kararıyla bağlantı en son düzeltilecek.
- Sorun 2: Sıfır noktası (yaklaşık 2500 mV), ESP32 ADC'sinin doğru ölçtüğü aralığın üst sınırında. Gürültü yaklaşık ±50 mA.
- Sürücü: `src/current_sensor.*`.
- Ölçülen süre: bir `analogReadMilliVolts` çağrısı kartta yaklaşık 170-190 µs sürdü.

**MPU-6050 ivme sensörü (I2C, GPIO21 SDA, GPIO22 SCL, adres 0x68)**
- Durum: Bağlı ve kartta denendi. Modül MPU-6050 diye satılmış, çipin kimliği 0x70, yani MPU-6500. Yazılım ayarları kimliğe göre yapar (`MPU-TESTI.md`).
- Sürücü: `src/mpu6050_raw.*` (kütüphanesiz, klon çiplerle de çalışır), `src/vibration.*`, `src/i2c_util.*`.

**Akım ölçümünün değiştirilmesi (plan)**
- İlk plan, ACS712'nin çıkışını ESP32 ADC'si yerine ADS1115 ile okumaktı (I2C, adres 0x48). 24 Aralık 2026'daki kart denemelerinden sonra bunun yerine INA219 seçildi (karar 14): modül akımı kendisi ölçer ve I2C ile sayı olarak gönderir; ESP32'nin ADC'si ve 30 A'lik ACS712 aradan çıkar.
- Durum: Kodu yazılmadı. O zamana kadar kart her açıldığında ya da RST'den sonra yeniden kalibrasyon yapılır.

**MAX31865 ve PT100 sıcaklık sensörü (SPI: SCK 18, MISO 19, MOSI 13, CS 5)**
- Durum: Bağlı ve kartta denendi (23 Aralık 2026). `pt100_test` 7 denetimden geçti, uyarı vermedi. Kopuk uç denemesi ve termometreyle karşılaştırma yapılmadı. `device_real_sensors` hedefi sıcaklığı bu sensörden okur; 24 Aralık 2026'da kartta denendi. Ayrıntı `PT100-TESTI.md` belgesinde.
- Sürücü: `src/max31865.*` (kütüphanesiz). `pt100_test` ve `Max31865TemperatureSource` kullanır.
- Ayrıntı: 2 telli bağlantı, RNOMINAL 100 Ω. Modülün referans direnci (RREF) 430 Ω; testte ölçümden bulundu, direncin üstündeki 431 yazısı da aynı değeri gösteriyor.

**Kart üstü LED (GPIO23)**
- Durum: Cihazın durumunu gösterir (bölüm 10).

**Harici LED (GPIO4, 220 Ω ile)**
- Durum: Kullanılmıyor. Kodda kapalıdır (`LINK_LED_INSTALLED` 0); bağlantının durumu seri ekrandaki durum satırından izlenir.

**Röleler (GPIO32, 33, 25, 26)**
- Durum: Kullanılmıyor. Açılışta çıkış yapılıp LOW tutulur (`relaysBegin`).

**Besleme**
- Fan ve L9110 ayrı bir adaptörden beslenir.
- ESP32 USB-TTL dönüştürücüden beslenir. ACS712 kartın 5 V pininden, MPU ve MAX31865 3V3 pininden beslenir.
- ESP32'nin GND'si, L9110'un GND'si ve fan adaptörünün eksi ucu breadboard'da bir noktada birleşir. Sensör modüllerinin GND'si doğrudan ESP32'nin GND pinine gider. Fanın akımı bir modülün GND kablosundan geçerse ölçüm bozulur: 23 Aralık 2026'da MAX31865'in SPI haberleşmesi bu yüzden bozuluyordu (`PT100-TESTI.md`, bölüm 5).
- ACS712'nin VCC ucu 5 V'a bağlıdır; ölçülen sıfır noktası da (yaklaşık 2500 mV) buna uyar. 3,3 V'a bağlanırsa `config.h` içindeki ACS712 sabitleri yanlış kalır.

**Wi-Fi:** ESP32 yalnızca 2,4 GHz'te çalışır. Demoda ağı ESP32 kurar (bölüm 12.1).

**Sunucunun çalıştığı bilgisayar:** İki Wi-Fi bağdaştırıcısı varsa ikisi de aynı anda ESP32'nin ağına bağlanabilir. Adres bulma yöntemi buna dayanıklıdır (bölüm 12.1), ama tek bağdaştırıcı kullanmak önerilir.


## 4. Mimarinin özeti

Yazılım dört katmandan oluşur. Her katman yalnızca altındaki katmanı kullanır.

1. **Sürücüler:** Donanımla doğrudan konuşan kod (`src/` kökündeki dosyalar). Tasarım sırasında eksik olan MAX31865 sürücüsü sonradan yazıldı (`src/max31865.*`).
2. **Sensör kaynakları:** Her ölçüm türü için tek bir arayüz (titreşim, akım, sıcaklık). Her arayüzün bir sahte, bir ya da daha fazla gerçek uygulaması vardır. Hangisinin kullanılacağı derleme bayrağıyla seçilir. Üst katmanlar verinin sahte mi gerçek mi olduğunu bilmez.
3. **İzleme mantığı:** Kalibrasyon, eşik denetimi, cihaz durumunun belirlenmesi, komutların denetlenmesi. Arduino'ya bağlı olmayan saf C++ koddur ve bilgisayarda birim testiyle sınanabilir (`lib/device_logic/`).
4. **Uygulama ve haberleşme:** Ölçümleri izleme mantığına veren, LED'i ve fanı yöneten, MQTT mesajlarını üreten ve gelen komutları işleyen kod. ESP32'nin Wi-Fi ağı, sunucunun bulunması, saatin sunucudan alınması, MQTT, bağlantı yokken saklama ve kalıcı ayarlar burada.

### 4.1 Bir saniyede olanlar

1. Örnekleme görevi (`sampler_task`) her 2 ms'de bir uyanır. Titreşim kaynağına bir ivme örneği, akım kaynağına bir ADC örneği aldırır. Sahte kaynaklarda bu adım hiçbir şey yapmaz.
2. 500. uyanışta, yani 1 saniye dolunca, örnekleme görevi her iki kaynaktan pencerenin sonucunu ister: titreşimin RMS değeri ve ortalama akım.
3. Örnekleme görevi sıcaklığın son okunan değerini alır. Sıcaklığı ayrı bir görev (`temperature_task`) saniyede bir okur.
4. Örnekleme görevi bu üç değeri, geçerlilik durumlarını, pencerenin bitiş anını ve o anki PWM değerini bir `Measurement` yapısında toplar ve ölçüm kuyruğuna (`measurementQueue`) koyar.
5. Ana döngü (Arduino `loop`) kuyruktan ölçümü alır.
   - Kalibrasyon sürüyorsa ölçüm kalibrasyon örneklerine eklenir.
   - Kalibrasyon bittiyse üç eşik dedektörüne verilir. Bir alarm başladıysa ya da bittiyse alarm olayı alarm gönderim kuyruğuna (`AlarmOutbox`) yazılır.
6. Ana döngü cihaz durumunu belirler (`calibrating`, `normal`, `warning`, `alarm`) ve LED'in gösterimini buna göre ayarlar.
7. Ana döngü telemetri kaydını üretir. MQTT bağlıysa ve saklanmış telemetri yoksa kaydı JSON'a çevirip yayın görevinin kuyruğuna bırakır. Mesajı ağa yayın görevi yazar; ana döngü beklemez. MQTT bağlı değilse ya da saklanmış telemetri varsa kayıt telemetri saklama kuyruğunun (`TelemetryBacklog`) sonuna eklenir; saat alınmadıysa kayıt atılır (bölüm 12.8).
8. MQTT bağlıysa ana döngü önce alarm gönderim kuyruğundaki olayları, sonra saklanmış telemetriyi sırayla gönderir.

### 4.2 Bir komutun yolu

1. Panelden **Kalibre Et** düğmesine basılır. Sunucu `iot26/p02/{id}/cmd` konusuna `{"id":"c-8f2a01bc","cmd":"calibrate"}` yayınlar.
2. ESP-IDF MQTT istemcisi kendi görevinde `MQTT_EVENT_DATA` olayını üretir.
3. Olay işleyicisi (`mqtt_link.cpp`) mesajın içeriğini sabit boyutlu bir yapıya kopyalar ve komut kuyruğuna (`commandQueue`) bırakır. JSON'u burada okumaz.
4. Ana döngü komut kuyruğundan mesajı alır, `payloads.cpp` ile JSON'u okur, `command_rules` ile denetler ve uygular. Uygulamanın adımları:
   - Süren alarmlar için `end` olayı üretilir.
   - Kalibrasyon yeniden başlar.
   - Seri ekrana log yazılır.
5. Cihaz sunucuya onay göndermez. Kalibrasyon bitince yeni `calib` mesajı yayınlanır; panel bunu görünce "Kalibrasyon güncellendi" der.

### 4.3 Bağlantının kurulması

Demo düzeni: ESP32 kendi ağını kurar, bilgisayar bu ağa bağlanır.

1. `setup` ESP32'nin ağını açar (`WiFi.softAP`). ESP32'nin adresi 192.168.4.1 olur; bağlanan cihazlara ESP32'nin DHCP sunucusu 192.168.4.2'den başlayarak adres dağıtır. `setup` MQTT istemcisini oluşturur ama başlatmaz, çünkü sunucunun adresi henüz bilinmiyor.
2. Bilgisayar ESP32'nin ağına bağlanır. Windows'ta bu ağ "otomatik bağlan" işaretli kayıtlı olduğu için, ESP32 açılınca bilgisayar kendiliğinden bağlanır.
3. Sunucu bulma görevi (`brokerDiscoveryTask`) aday adresleri toplar:
   - Bir cihaza adres verilince gelen olaydaki adres.
   - Birkaç saniyede bir okunan bağlı cihazlar listesi.
   - Kalıcı ayarlardaki, son bağlantıda kullanılmış adres.
4. Görev her adayın 1883 portuna kısa süreli bir bağlantı dener. Portu açık bulduğu ilk adresi sunucu adresi sayar.
5. Görev aynı adresin 8080 portuna `GET /api/health` isteği atar, yanıttaki `Date` başlığından saati alır ve ESP32'nin saatini ayarlar (bölüm 12.2). Bu adım başarısız olursa saat alınmadan devam edilir ve daha sonra yeniden denenir.
6. Görev MQTT istemcisine adresi verir (`esp_mqtt_client_set_uri`) ve istemciyi başlatır.
7. Bağlantı kurulunca `MQTT_EVENT_CONNECTED` olayı gelir. Olay işleyicisi şunları yapar:
   - `cmd` konusuna QoS 1 ile abone olur.
   - `status` konusuna retain açık, QoS 1 ile `online` yayınlar.
   - "Bağlandı" bayrağını kaldırır.
8. Ana döngü bayrağın değiştiğini görür ve sırasıyla şunları gönderir:
   - Kalibrasyon varsa onu yeniden yayınlar.
   - Bağlantı yokken birikmiş alarm olaylarını gönderir.
   - Saklanmış telemetriyi gönderir.
9. Bağlantı koparsa `MQTT_EVENT_DISCONNECTED` gelir ve bayrak iner. Ölçüm, eşik denetimi ve LED çalışmaya devam eder; telemetri saklanmaya başlar. MQTT istemcisi aynı adrese yeniden bağlanmayı dener. Belirli bir süre içinde bağlanamazsa ya da o adresteki cihaz ağdan ayrıldıysa sunucu bulma görevi aramaya geri döner. Bilgisayar yeniden bağlanınca farklı bir adres almış olabilir; arama bunu da bulur.

Açılış sırası önemli değildir. ESP32 bilgisayardan önce ya da sonra açılabilir; arama bağlantı kurulana kadar sürer. Bağlantı kurulana kadar üretilen ölçümler, saat henüz alınmadığı için saklanmaz (bölüm 12.8). Bu süre genelde kalibrasyonun 10 saniyesiyle örtüşür.


## 5. Klasör yapısı

Yeni kod iki yere yazılır:
- `src/apps/device/`: asıl uygulama. Yalnızca `device` derleme hedeflerinde derlenir.
- `lib/device_logic/`: Arduino'ya bağlı olmayan izleme mantığı.

`src/` kökündeki mevcut sürücüler bütün hedeflerde derlenmeye devam eder.

```
firmware/
  platformio.ini                     yeni [env:device...] hedefleri eklenir (bölüm 14)
  include/
    pins.h                           değişmez; harici LED takılıysa PIN_LINK_LED = 4 eklenir (karar 11)
    config.h                         test hedeflerinin ayarları, değişmez
    secrets.example.h                yeni: Wi-Fi, MQTT ve cihaz kimliği şablonu (depoya girer)
    secrets.h                        yeni: gerçek değerler (.gitignore'a eklenir, depoya girmez)
  lib/
    signal_math/                     mevcut: RunningStats, ACS712 dönüşümü
    device_logic/                    yeni: saf C++ izleme mantığı
      threshold_detector.h/.cpp      art arda 3 ölçüm kuralı
      calibration_math.h/.cpp        ortalama, standart sapma, eşik
      device_state.h/.cpp            cihaz durumunun belirlenmesi
      command_rules.h/.cpp           komutların denetim kuralları
      mock_models.h/.cpp             sahte değerlerin formülleri ve senaryolar
      device_id.h/.cpp               cihaz kimliği denetimi
      http_date.h/.cpp               HTTP Date başlığını epoch saniyesine çevirme
      ring_buffer.h                  sabit kapasiteli halka biçiminde dizi (saklama kuyrukları için)
  src/
    (mevcut sürücüler: fan, current_sensor, mpu6050_raw, i2c_util, vibration, log, relays, timing, check_report)
    apps/
      mpu_test/                      mevcut
      fan_current_test/              mevcut
      fan_vibration_test/, pwm_sampling_test/, pt100_test/, pt100_noise_test/, endurance_test/
                                     sonradan eklenen donanım testleri
      device/                        yeni
        main.cpp                     setup ve loop; kısa
        device_config.h              uygulamanın bütün sayısal ayarları
        texts.h                      seri ekran metinleri
        app/
          device_app.h/.cpp          ana döngünün işleri: ölçüm, komut, durum, gönderim
          calibration_runner.h/.cpp  kalibrasyonun durum makinesi
          alarm_outbox.h/.cpp        gönderilmeyi bekleyen alarm olayları
          telemetry_backlog.h/.cpp   bağlantı yokken saklanan telemetri
          settings_store.h/.cpp      kalıcı ayarlar (NVS)
        sensors/
          sensor_types.h             SensorStatus, SensorReading, Measurement
          sources.h                  üç kaynak arayüzü
          source_factory.cpp         derleme bayraklarına göre kaynakların seçimi
          mock_sources.h/.cpp        sahte kaynaklar
          mpu_vibration_source.h/.cpp
          adc_current_source.h/.cpp
          max31865_temperature_source.h/.cpp
          sampler_task.h/.cpp        2 ms'lik örnekleme ve 1 saniyelik pencere
          temperature_task.h/.cpp    saniyede bir sıcaklık okuma
        control/
          fan_controller.h/.cpp      fanı bekletmeden yumuşak kalkışla sürer
          status_led.h/.cpp          LED gösterimleri
        comms/
          topics.h/.cpp              konu metinlerinin üretimi
          network_link.h/.cpp        ESP32'nin ağı (erişim noktası kipi; istasyon kipi isteğe bağlı) ve olay logları
          broker_discovery.h/.cpp    sunucu bulma görevi
          server_clock.h/.cpp        saati sunucunun Date başlığından alma ve epoch ms
          mqtt_link.h/.cpp           ESP-IDF MQTT istemcisinin sarmalayıcısı
          payloads.h/.cpp            JSON üretme ve okuma
  test/
    test_device_logic/test_main.cpp  lib/device_logic için birim testleri (bölüm 17.1)
    test_device_app/                 asıl uygulamanın sahte donanımla testleri (bölüm 17.1)
```

Dosyaların sorumlulukları sonraki bölümlerde ayrıntılı anlatılıyor.


## 6. Görevler, kuyruklar ve paylaşılan veri

ESP32'nin iki çekirdeği var. Arduino çekirdeği 2.0.17'de `loop` 1. çekirdekte, 1 önceliğiyle çalışır (`CONFIG_ARDUINO_RUNNING_CORE 1`). Wi-Fi ve TCP/IP yığını 0. çekirdekte çalışır. FreeRTOS saat aralığı 1 ms'dir (`CONFIG_FREERTOS_HZ 1000`). Bu üç değer kurulu çekirdeğin `sdkconfig.h` dosyasından okundu.

### 6.1 Görevler

**`samplerTask` (yeni)**
- Çekirdek ve öncelik: 1. çekirdek, öncelik 5.
- İşi: Her 2 ms'de bir `vTaskDelayUntil` ile uyanır. Titreşim kaynağının ve akım kaynağının `sampleTick` işlevini çağırır. 500 uyanışta bir pencereyi kapatır ve `Measurement` üretir.
- Neden ayrı görev: Ölçüm ritmi ağ işlerinden ve JSON üretiminden etkilenmemeli. Mevcut `measureVibration` ve `currentSensorMeasureMillivolts` işlevleri işlemciyi `waitUntilMicros` döngüsüyle meşgul ederek bekliyor. Bu görev bunun yerine FreeRTOS'un beklemesini kullanır; beklerken işlemci başka görevlere geçer.

**`temperatureTask` (yeni)**
- Çekirdek ve öncelik: 1. çekirdek, öncelik 2.
- İşi: Saniyede bir sıcaklık kaynağını okur ve son değeri paylaşılan bir değişkene yazar.
- Neden ayrı görev: Bir sıcaklık okuması kendi sürücümüzle (`src/max31865.*`) kartta yaklaşık 86 ms sürüyor (23 Aralık 2026). Bu bekleme örnekleme görevinin içinde yapılsaydı 2 ms'lik ritim bozulurdu.

**Arduino `loop`**
- Çekirdek ve öncelik: 1. çekirdek, öncelik 1.
- İşi: Uygulama mantığının tamamı burada çalışır (`deviceAppLoopOnce`). Durumun tek sahibi bu görevdir. Kalibrasyon, eşik dedektörleri, alarm gönderim kuyruğu, fan denetleyicisi ve LED yalnızca buradan değiştirilir.

**`brokerDiscoveryTask` (yeni)**
- Çekirdek ve öncelik: 1. çekirdek, öncelik 1.
- İşi: MQTT bağlı değilken sunucuyu arar, saati alır, MQTT istemcisine adresi verip başlatır ve bağlantı uzun süre kurulamazsa aramaya döner (bölüm 12.1). Saati belirli aralıklarla yeniden alır.
- Neden ayrı görev: Port denemesi ve HTTP isteği her aday için birkaç yüz milisaniye bekleyebilir. Bu bekleme `loop` içinde yapılsaydı LED ve eşik denetimi aksardı. MQTT istemcisini başlatma, durdurma ve adres değiştirme yalnızca bu görevden yapılır; ESP-IDF bu işlemlerin MQTT olay işleyicisinin içinden yapılmasına izin vermez.

**ESP-IDF MQTT görevi**
- Çekirdek ve öncelik: Kütüphanenin kendi görevi; varsayılan ayarlarla çalışır.
- İşi: Bağlanma, aynı adrese yeniden bağlanma, gönderme ve alma. Olay işleyicisi bu görevin içinde çalışır.

**`mqttPublishTask` (21 Aralık'ta eklendi)**
- Çekirdek ve öncelik: 1. çekirdek, öncelik 2.
- İşi: Ana döngünün bıraktığı giden mesajları sırayla `esp_mqtt_client_publish` ile ağa yazar. Alarm olaylarında dönen mesaj kimliğini ana döngüye bildirir.
- Neden ayrı görev: Ağ yavaşsa ya da bağlantı sessizce koptuysa yazma saniyelerce sürebilir; bu bekleme yalnızca bu görevi durdurur (bölüm 12.3).

**Wi-Fi ve TCP/IP görevleri**
- Çekirdek: 0. çekirdek.
- Durum: ESP-IDF'in kendi görevleri; bu tasarım onlara dokunmaz.

### 6.2 Kuyruklar ve paylaşılan değişkenler

**`measurementQueue`:** FreeRTOS kuyruğu, 4 eleman, `Measurement` tipinde.
- `samplerTask` yazar, `loop` okur.
- Kuyruk doluysa yeni ölçüm atılır ve bir sayaç artırılır. Bu sayaç 60 saniyede bir yazılan durum satırında görünür.

**`commandQueue`:** FreeRTOS kuyruğu, 8 eleman, `CommandMessage` tipinde.
- MQTT olay işleyicisi yazar, `loop` okur.
- `CommandMessage` içinde komut JSON'unun ham metni (`char payload[COMMAND_PAYLOAD_MAX_BYTES]`) ve uzunluğu vardır.
- Kuyruk doluysa komut atılır ve log yazılır.

**`acknowledgedQueue`:** FreeRTOS kuyruğu, 16 eleman, `int` tipinde (MQTT mesaj kimliği). Tasarımdaki adı `publishedQueue`.
- MQTT olay işleyicisi `MQTT_EVENT_PUBLISHED` geldiğinde yazar, `loop` okur.
- Alarm gönderim kuyruğundaki olayın broker'a ulaştığını bu yolla öğrenir (bölüm 12.6).

**`outgoingQueue` ve `resultQueue` (21 Aralık'ta eklendi):** Ana döngü giden mesajları `outgoingQueue` kuyruğuna (8 eleman) bırakır, yayın görevi okur. Yayın görevi alarm olaylarının mesaj kimliğini `resultQueue` kuyruğuyla (16 eleman) ana döngüye bildirir.

**`connected` (`mqttLinkIsConnected`):** `std::atomic<bool>`. Tasarımdaki adı `mqttConnected`.
- MQTT olay işleyicisi yazar; `loop` ve `brokerDiscoveryTask` okur.

**`stationEvents`:** FreeRTOS kuyruğu, 8 eleman.
- Wi-Fi olay işleyicisi yazar: bir cihaza adres verildi (adresiyle) ya da bir cihaz ayrıldı. `brokerDiscoveryTask` okur.

**`currentAddress` (`brokerDiscoveryAddress`):** Bulunan sunucunun IPv4 adresi (`uint32_t`, bulunmadıysa 0), `std::atomic<uint32_t>`.
- `brokerDiscoveryTask` yazar. `loop` yalnızca durum satırında okur.

**Saat:** Saat ESP32'nin sistem saatine `settimeofday` ile yazılır. Saatin alınıp alınmadığı `std::atomic<bool> clockSynced` ile tutulur.
- `brokerDiscoveryTask` yazar. `samplerTask` her pencere sonunda okuyarak `windowEndEpochMs` değerini üretir.

**`latestReading` (`latestTemperatureReading`):** Bir `SensorReading` ve onu koruyan `portMUX_TYPE`.
- `temperatureTask` yazar, `samplerTask` okur.
- Okuma ve yazma `taskENTER_CRITICAL` ile korunur; yapı küçük olduğu için kopyalama kısa sürer.

**`appliedPercent` (`fanAppliedPercent`):** `std::atomic<uint8_t>`. Fana o anda uygulanan güç.
- `loop` (fan denetleyicisi) yazar; `samplerTask` ve sahte akım kaynağı okur.
- Sahte akım kaynağı akımı bu değere göre hesaplar.

### 6.3 Zaman bütçesi

Bu hesaplar gerçek sensörlerle yapılan 2 ms'lik bir uyanış içindir:

- **MPU-6050'den 6 baytlık ivme okuması:** 100 kHz I2C'de yaklaşık 80 bit, yani yaklaşık 0,85 ms. Bu değer hesaptır, ölçülmedi. 400 kHz I2C'de yaklaşık 0,25 ms olur.
- **ACS712 için 2 ADC örneği:** 2 × 180 µs, yaklaşık 0,36 ms. Bu değer kartta ölçülen süreye dayanıyor.
- **Toplam:** yaklaşık 1,2 ms. Uyanış aralığı 2 ms olduğu için yeterli pay var.

`samplerTask` her pencerede uyanışların gecikmesini ölçer: en uzun gecikmeyi ve 2,5 ms'yi aşan uyanış sayısını. Bu sayılar durum satırında yazılır. Pencerede 500 örneğin %90'ından azı alınabildiyse titreşim değeri geçersiz sayılır (bölüm 8.1).


## 7. Sensör kaynakları ve sahte veri

### 7.1 Ortak tipler (`sensors/sensor_types.h`)

```cpp
// Bir ölçümün geçerliliği. Sıra metin tablosuyla aynı tutulur (texts.h içindeki SENSOR_STATUS_NAMES).
enum class SensorStatus : uint8_t {
  Ok,              // değer geçerli
  NotStarted,      // kaynak hiç başlatılamadı (örneğin I2C'de cihaz yok)
  ReadError,       // pencere içinde yeterli örnek alınamadı ya da okuma hatası
  OutOfRange,      // değer fiziksel olarak anlamsız (örneğin ADC tam ölçekte)
  SensorFault,     // sensörün kendisi hata bildirdi (MAX31865 hata bitleri)
  Count
};

struct SensorReading {
  float value;          // birimi kaynağa göre: g, mA ya da °C
  SensorStatus status;
};

// Bir saniyelik pencerenin sonucu. samplerTask üretir, loop tüketir.
struct Measurement {
  uint32_t windowIndex;     // açılıştan beri kaçıncı pencere
  int64_t windowEndEpochMs; // pencerenin bitiş anı, saat yoksa 0
  SensorReading vibrationRmsG;
  SensorReading currentMa;
  SensorReading temperatureC;
  uint8_t pwmPercent;       // pencere bitince fan denetleyicisinin verdiği güç
  uint16_t lateTickCount;   // 2,5 ms'yi aşan uyanış sayısı
};
```

### 7.2 Arayüzler (`sensors/sources.h`)

```cpp
// Titreşim ve akım, 2 ms'lik uyanışlarda örnek toplar ve pencere kapanınca sonuç verir.
class WindowedSource {
 public:
  virtual ~WindowedSource() = default;
  virtual bool begin() = 0;                    // başlatılamazsa false; kaynak sonra NotStarted döndürür
  virtual void sampleTick() = 0;               // her 2 ms'de bir samplerTask çağırır; sahte kaynakta boş
  virtual SensorReading finishWindow(uint32_t elapsedMs) = 0;  // pencereyi kapatır, sonucu verir, sayaçları sıfırlar
  virtual const char* name() const = 0;        // seri ekranda kaynağın adı: "sahte", "MPU-6050", "ESP32 ADC" gibi
};

// Sıcaklık, saniyede bir okunur.
class TemperatureSource {
 public:
  virtual ~TemperatureSource() = default;
  virtual bool begin() = 0;
  virtual SensorReading read(uint32_t elapsedMs) = 0;
  virtual const char* name() const = 0;
};
```

`elapsedMs`, sahte kaynakların senaryo saatidir (bölüm 7.5). Gerçek kaynaklar bu parametreyi kullanmaz.

`source_factory.cpp` derleme bayraklarına bakıp her türden tek bir nesne oluşturur:

```cpp
WindowedSource& vibrationSource();      // VIBRATION_SOURCE bayrağına göre
WindowedSource& currentSource();        // CURRENT_SOURCE bayrağına göre
TemperatureSource& temperatureSource(); // TEMPERATURE_SOURCE bayrağına göre
```

Kullanılmayan gerçek kaynakların kodu `#if` ile derlemeye hiç girmez. Böylece henüz gelmemiş bir sensörün kütüphanesi eksikken de derleme yapılabilir.

Sanal işlevli (virtual) arayüz seçildi, çünkü kodu okuyan biri hangi kaynağın ne yaptığını tek bir başlık dosyasında görür. Saniyede 500 sanal çağrının maliyeti önemsizdir.

### 7.3 Sahte kaynakların modeli (`lib/device_logic/mock_models.*`)

Sahte değerler, sunucu tarafındaki simülatörle (`Iot26.Simulator`) **aynı formüllerle ve aynı sabitlerle** üretilir. Amaç şu: simülatörle sunucuda doğrulanmış sonuçlar (örneğin "imbalance senaryosunda tek bir titreşim alarmı açılıp kapanır") cihazla da aynen beklenebilsin.

Sabitler (`DeviceSimulator.cs` ve `Scenarios.cs` ile aynı):
- **Titreşim:** ortalama 0,035 g, standart sapma 0,004 g.
- **Akım:** PWM 60 iken ortalama 180 mA, standart sapma 3 mA. Akım PWM ile orantılıdır: `180 × pwm / 60`.
- **Sıcaklık:** 28 °C'den başlar ve 35 °C'ye doğru yükselir. Zaman sabiti 120 saniye, gürültü 0,1 °C:
  ```
  sicaklik = 35 - (35 - 28) × exp(-t / 120) + gurultu
  ```
- **Gürültü:** Box-Muller yöntemiyle üretilen normal dağılımlı rastgele sayı. Rastgele sayı üreteci `MOCK_RANDOM_SEED` derleme ayarıyla başlatılır; aynı tohumla her açılışta aynı değer dizisi üretilir.
- **Sınırlar:** Titreşim ve akım en az 0'a sıkıştırılır.

Senaryolar (`MOCK_SCENARIO` derleme bayrağı; süreler senaryo saatine göre, bölüm 7.5):
- **`normal`:** Senaryo etkisi yok.
- **`imbalance`:** 30. ile 60. saniye arasında titreşim 4 ile çarpılır.
- **`overload`:** 30. saniyeden sonra akıma saniyede 2 mA eklenir (en fazla 200 mA) ve sıcaklığa saniyede 0,3 °C eklenir (en fazla 45 °C).
- **`sensor_fault` (karar 5'e bağlı):** 30. ile 45. saniye arasında sıcaklık kaynağı `SensorFault` döndürür. Geçersiz okuma davranışını sınamak içindir.

Simülatördeki `dropout` senaryosu cihazda sahte kaynak olarak yoktur. Cihazın kopması gerçek olarak denenir: elektriği kesmek, Wi-Fi'ı kapatmak ya da broker'ı durdurmak (bölüm 17.2).

`mock_models` saf işlevlerden oluşur ve senaryo saatini, PWM'i ve bir rastgele sayı üretecini parametre olarak alır:

```cpp
double mockVibrationRmsG(MockScenario scenario, double scenarioSeconds, MockRandom& random);
double mockCurrentMa(MockScenario scenario, double scenarioSeconds, uint8_t pwmPercent, MockRandom& random);
double mockTemperatureC(MockScenario scenario, double scenarioSeconds, MockRandom& random);
```

Bu sayede formüller bilgisayarda birim testiyle simülatörün değerleriyle karşılaştırılabilir.

### 7.4 Sahte kaynakların bir farkı: pencere düzeyinde üretim

Sahte titreşim kaynağı 500 ivme örneği üretip RMS hesaplamaz; pencere kapanınca RMS değerini formülden doğrudan verir. Sahte akım kaynağı da ortalama akımı doğrudan verir. Simülatör de saniyede tek değer üretiyor; bu yüzden değerlerin dağılımı simülatörle aynı olur. Örnek düzeyindeki işlemler (I2C hataları, ADC gürültüsü, örnekleme gecikmesi) yalnızca gerçek kaynaklarla sınanır.

### 7.5 Senaryo saati

Sahte kaynaklar senaryo saatini kullanır. Senaryo saatinin ne zaman başlayacağı `MOCK_SCENARIO_CLOCK_START` ayarıyla seçilir (karar 3):
- **`FIRST_MQTT_CONNECT` (önerilen):** Senaryo saati ilk MQTT bağlantısında başlar. Cihaz açıldıktan sonra bilgisayarın ESP32'nin ağına bağlanması ve sunucunun bulunması birkaç ile birkaç on saniye arasında sürebilir. Saat açılışta başlasaydı, alarmın başlangıcı bağlantı kurulmadan önceye denk gelebilir ve sunucuda beklenen zamanda görünmeyebilirdi.
- **`BOOT`:** Senaryo saati açılışta başlar. Bağlantısız çalışmayı sınamak için kullanılır: alarm bağlantı yokken olur ve alarm gönderim kuyruğuna girer.

Senaryo saati başlamadan önce sahte kaynaklar `normal` senaryosunun değerlerini üretir.

### 7.6 Gerçek kaynaklar

**`MpuVibrationSource` (`mpu_vibration_source.*`)**
- `begin`: `i2cBegin` ve `mpuConfigure`. Cihaz bulunamazsa `false` döner.
- `sampleTick`: `mpuReadAccel` ile bir örnek okur. X, Y ve Z eksenleri için ayrı `RunningStats` nesnelerine ekler.
- Hata durumu: Art arda `MPU_CONSECUTIVE_ERROR_LIMIT` (5) okuma başarısız olursa `i2cRecover` ve `mpuConfigure` çağrılır. Bu davranış `vibration.cpp` dosyasındakiyle aynıdır.
- `finishWindow`: `karekök(σx² + σy² + σz²)` hesaplanır. Formül `vibration.cpp` dosyasındakiyle aynıdır. Başarılı örnek sayısı beklenenin %90'ından azsa `ReadError` döner.
- Not: `measureVibration` işlevi bu kaynakta kullanılmaz, çünkü 1 saniye boyunca işlemciyi meşgul ederek bekler. Hesap `vibration.cpp` ile aynı kalmalı; ortak bir yardımcıya taşınması geliştiricinin kararıdır.

**`AdcCurrentSource` (`adc_current_source.*`)**
- `begin`: `currentSensorBegin`, ardından sıfır noktasının ölçülmesi (bölüm 8.2). Sıfır noktası fan dururken ölçülmeli; bu yüzden fan açılış sırasında bu adımdan sonra çalıştırılır (bölüm 11).
- `sampleTick`: `CURRENT_SAMPLES_PER_TICK` (2) kez `analogReadMilliVolts` çağırır ve sonuçları bir `RunningStats` nesnesine ekler.
- `finishWindow`: ortalama gerilim `acsMillivoltsToMilliamps` ile akıma çevrilir, ardından bölüm 8.2'deki işaret ve sıfır çevresi kuralı uygulanır. Pencerede ADC'nin en büyük değeri (4095) okunduysa `OutOfRange` döner.

**Uygulama notları (2026-12-21, `device_real_sensors` hedefi):** İki kaynak yukarıdaki tarife göre yazıldı. Üç noktada tariften ayrılındı:
- **I2C'yi yeniden açma pencere başına en fazla bir kez yapılır.** Bu iş yaklaşık 60 ms sürer ve örnekleme görevinde yapılır. MPU tamamen koparsa görev her 5 adımda bir bu işle meşgul olurdu ve akım ölçümü de aksardı.
- **ADC'nin ölçme aralığının sonu gerilimle denetlenir.** Örnekler `analogReadMilliVolts` ile alındığı için ham sayı (4095) elde yoktur. Bir örnek `CURRENT_ADC_SATURATION_MILLIVOLTS` (3100 mV) değerine ulaşırsa `OutOfRange` döner.
- **Sıfır noktası ölçülmeden önce, açılıştan bu yana `FAN_STOP_WAIT_MS` (2000 ms) geçmesi beklenir.** Kart yeniden başlatıldığında fan dönüyor olabilir; `setup` fanı ilk iş olarak durdurur, motorun durması için bu süre beklenir.

Eksi akım ve ADC'nin aralık sonu uyarıları seri ekrana açılış başına bir kez yazılır.

**Akımın PWM'e kilitlenmesi ve PWM frekansı (2026-12-22):**
- **Sorun:** Fanın besleme akımı PWM ile darbeler hâlinde akar: açık kısımda yaklaşık 225 mA, kapalı kısımda sıfır. Akım 2 ms'lik adımlarda örnekleniyor. PWM 1000 Hz iken 2 ms tam iki PWM periyodu eder ve iki saat aynı kristalden sayar. Örnekler her adımda PWM'in aynı anına düşer, ortalama gerçek akımı değil o anki akımı verir. Hangi değere kilitleneceği açılıştaki rastgele faza bağlıdır. Ayrıca çekirdek 2.0.17'de `analogWrite` her çağrıda PWM zamanlayıcısını yeniden ayarlar; bu yüzden `set_pwm` sonrasında faz da değişebilir.
- **Ölçüm:** `pwm_sampling_test` deneyi (`logs/arsiv/2026-12-22_1855_...`). Fan %40'ta eşzamanlı örnekleme 247,5 mA verdi, gerçek ortalama 93,0 mA. Fan %70'te 115,8 mA verdi, gerçek ortalama 161,6 mA. Aynı deney PWM ile örnekleme saati arasında 25 saniyede faz kayması olmadığını gösterdi.
- **Çözüm:** PWM frekansı 1050 Hz yapıldı (`FAN_PWM_FREQUENCY_HZ`, `fanBegin`). 2000 / 952,4 = 2,10 olduğu için faz her adımda periyodun onda biri kadar ilerler. 1 saniyelik pencerede periyodun 10 noktası eşit sayıda örneklenir. Deneyde bu yöntem fan %70'te referanstan 0,7 mA farklı, tekrarlar arası sapması 3,0 mA çıktı. Örnekleme kodu değişmedi ve işlemciye ek yük yok.
- **Denenen diğer yöntemler:**
  - Rastgele kaydırma: fark −6,7 mA.
  - PWM'in açık kısmında örnekleyip doluluk oranıyla çarpma: fark +7,3 mA, ama her PWM değişiminden sonra faz taraması gerektiriyor.

  İkisi de doğru sonuç verdi; daha basit olduğu için 1050 Hz seçildi.
- **Sensörlerde yeniden deneme (24 Aralık 2026):** Bağlantı düzelince RST gerekmeden ölçüm geri gelsin diye eklendi. Aynı gün kartta denendi: MPU'nun ve MAX31865'in kabloları çalışırken çıkarılıp takıldı, ölçüm RST olmadan geri geldi (`UCTAN-UCA-DOGRULAMA.md`, E2E-11 ve E2E-12).
  - **Titreşim:** Çip açılışta bulunamazsa 5 saniyede, çalışırken koparsa saniyede bir yeniden ayarlanır. Ayar yazılana kadar örnek alınmaz. Her pencerede ivme aralığı geri okunur; çipin gücü kesilip geldiyse pencere geçersiz sayılır ve çip yeniden ayarlanır.
  - **Sıcaklık:** Her ölçümden sonra çipin ayarı, eşikleri ve ham değeri geri okunur. Tutmazsa aynı saniyede bir kez daha ölçülür, yine tutmazsa sonuç `ReadError` olur. PT100 arızasında tekrar denenmez.
  - **Akım:** Yalnız açılıştaki sıfır noktası 2300-2700 mV dışındaysa, fan durdurulunca sıfır yeniden ölçülür. Geçerli bir sıfır noktası çalışırken değişmez.
- **Ek denetim:** Akım penceresinde beklenen örneklerin (500 × 2) %90'ından azı alınabildiyse değer `ReadError` olur.

**`Max31865TemperatureSource`:** Tasarımda Adafruit kütüphanesiyle yazılması öngörülmüştü; kendi sürücümüzle yazıldı (aşağıdaki uygulama notu). `Ads1115CurrentSource` yazılmadı; akım için INA219 planlandı (karar 14).

**Uygulama notu (23 Aralık 2026):** `Max31865TemperatureSource` yazıldı. Yukarıdaki tariften ayrıldığı yerler:
- Adafruit kütüphanesi yerine kartta denenen kendi sürücümüz (`src/max31865.*`) kullanılır.
- RREF derleme bayrağı değil, `device_config.h` içindeki `MAX31865_RREF_OHM` sabitidir (430 Ω).
- Çip her okumadan önce kendi arıza denetimini yapar. Arıza varsa sonuç `SensorFault`, çip cevap vermiyorsa `ReadError` olur. Seri ekrana yalnız durum değiştiğinde yazılır.
- Çip açılışta cevap vermezse kaynak `NotStarted` verir ve her okumada yeniden dener.


## 8. Değerlerin hesaplanması

### 8.1 Titreşim

Bir saniyelik pencerede alınan ivme örneklerinden, üç eksenin ortalamadan sapmalarının karekök ortalaması alınır:
```
titresim_g = karekok(σx² + σy² + σz²)
```
Kart durağansa yerçekimi ortalamaya girer ve sonucu etkilemez. Sonuç her zaman sıfır ya da pozitiftir.

Pencerede yeterli örnek yoksa değer geçersizdir (`ReadError`). Geçersiz değerin nasıl gönderileceği karar 5'e bağlıdır.

### 8.2 Akım

1. **Sıfır noktası:** Açılışta fan dururken 1000 örnek alınır, ortalaması sıfır noktası olarak kaydedilir (`currentSensorSetZeroMillivolts`). Sıfır noktası `ACS712_ZERO_MINIMUM_MILLIVOLTS` ile `ACS712_ZERO_MAXIMUM_MILLIVOLTS` (2300-2700 mV) arasında değilse kaynak `OutOfRange` durumunda kalır ve seri ekrana "sıfır noktası beklenen aralıkta değil" yazılır. Sıfır noktası kalıcı ayarlara yazılmaz; sıcaklıkla kaydığı için her açılışta yeniden ölçülür.
2. **Dönüşüm:** `akim_mA = (ortalama_mV - sifir_mV) / 66 × 1000`. Bu hesabı mevcut `acsMillivoltsToMilliamps` işlevi yapıyor.
3. **İşaret:** Sonuç `CURRENT_SENSOR_POLARITY` ile çarpılır (+1 ya da -1). IP+ ve IP− uçları ters bağlı olduğu sürece bu değer -1 yapılır (karar 6).
4. **Sıfır çevresi:** Sonuç -100 mA (`CURRENT_NEGATIVE_TOLERANCE_MA`) ile +50 mA (`CURRENT_ZERO_DEADBAND_MA`) arasındaysa 0 gönderilir. Eksi taraf 24 Aralık 2026'da 50'den 100 mA'e genişletildi: sıfır noktası kaydığı için fan dururken akım -69 mA'e kadar okunuyor, ölçüm geçersiz sayılıyor ve LED sensör arızası gösteriyordu.
5. **Eksi değer:** Sıfır çevresinin dışında eksi bir değer kalırsa (örneğin işaret ayarı yanlışsa ya da OUT kablosu çıktıysa) değer `OutOfRange` sayılır. Seri ekrana OUT kablosunun, IP+/IP− bağlantısının ve `CURRENT_SENSOR_POLARITY` ayarının denetlenmesi yazılır.
6. **Çok büyük değer (24 Aralık 2026):** Sonuç 2000 mA'i (`CURRENT_MAXIMUM_PLAUSIBLE_MA`) geçerse değer `OutOfRange` sayılır. Fan %100'de en fazla yaklaşık 250 mA çekti; bu kadar büyük bir akım gerçek olamaz. OUT kablosu çıkınca boşta kalan pin rastgele bir gerilim okur ve sınır yokken bu, 39 A'e kadar sahte bir akım ve akım alarmı üretiyordu. Fanın yerine daha çok akım çeken bir motor takılırsa sınır yükseltilmelidir.

### 8.3 Sıcaklık

- **Sahte kaynak:** formülden.
- **MAX31865 kaynağı:** Çipin verdiği 15 bitlik sayı dirence çevrilir (`max31865CodeToOhms`, RREF 430 ohm), sıcaklık IEC 60751 denkleminden çözülür (`pt100OhmsToCelsius`, `lib/signal_math/pt100_math.cpp`).
- **Geçerlilik:** Sonuç -50 ile 250 °C arasında değilse `OutOfRange` sayılır. Bu aralık sunucununkiyle aynıdır.

### 8.4 Gönderilen sayıların yuvarlanması

Simülatörle aynı ondalık sayısı kullanılır:
- titreşim 4 ondalık,
- akım 1 ondalık,
- sıcaklık 2 ondalık.

Mesaj kısalır ve panelde aynı biçimde görünür. Yuvarlama JSON'a yazmadan hemen önce yapılır; eşik denetimi yuvarlanmamış değerle çalışır.


## 9. İzleme mantığı

Bu bölümdeki kuralların hepsi `lib/device_logic/` içinde saf C++ olarak yazılır ve simülatörle aynı davranmalıdır. Davranış farkı, sunucuda doğrulanmış sonuçların cihazla tekrarlanamaması demektir.

### 9.1 Eşik dedektörü (`threshold_detector.*`)

`Iot26.Simulator/ThresholdDetector.cs` dosyasının C++ karşılığıdır:
- `update(value, threshold)` alarm bu ölçümle başladıysa `Start`, bittiyse `End`, değişiklik yoksa `None` döndürür.
- Değer eşikten **büyükse** (eşitse değil) eşik aşılmış sayılır.
- Art arda 3 aşım alarmı başlatır (`REQUIRED_CONSECUTIVE_SAMPLES = 3`).
- Alarm sürerken art arda 3 normal ölçüm alarmı bitirir.
- Biri artınca diğer sayaç sıfırlanır.
- `isAlarmActive()` ve `isLastSampleAbove()` durumu verir. `reset()` sayaçları ve alarm durumunu sıfırlar.

Üç dedektör vardır: titreşim, akım ve sıcaklık. Geçersiz bir ölçüm (`status != Ok`) dedektöre verilmez. Sayaçlar değişmez; geçersiz ölçüm ne aşım ne normal sayılır.

### 9.2 Kalibrasyon (`calibration_math.*`, `calibration_runner.*`)

Kalibrasyonun durumları:
- **`Idle`:** Kalibrasyon yok. Açılışta kalıcı ayarlarda geçerli bir kalibrasyon yoksa bu durumdan hemen `Collecting` durumuna geçilir.
- **`Collecting`:** `CALIBRATION_WINDOW_COUNT` (10) pencere boyunca titreşim ve akım değerleri toplanır. Geçersiz pencereler sayılmaz; 10 geçerli pencere birikince hesap yapılır. `CALIBRATION_MAX_WINDOWS` (30) pencere içinde 10 geçerli pencere birikmezse kalibrasyon başarısız olur. Bu durumda seri ekrana yazılır ve eski kalibrasyon varsa o kullanılmaya devam eder.
- **`Ready`:** Eşikler hazır. Eşik denetimi çalışır.

Hesap, simülatördeki `FinishCalibrationAsync` ile aynıdır:
- Ortalama ve standart sapma hesaplanır. Standart sapma nüfus formülüyle bulunur: farkların karesinin ortalamasının karekökü, yani n'e bölünür, n-1'e değil.
- `esik = ortalama + 3 × standart_sapma`.
- Eşik en az `ortalama + en küçük pay` olur (karar 9): titreşimde ortalamanın %10'u, akımda 50 mA.
- Sıcaklık kalibre edilmez. Eşiği varsayılan 50 °C'dir ya da `set_threshold` komutuyla gelen değerdir.

Kalibrasyon bitince:
1. `calib` mesajı retain açık, QoS 1 ile yayınlanır (bölüm 12.4).
2. Kalibrasyon kalıcı ayarlara yazılır (karar 4).
3. Üç dedektör sıfırlanır.

`calibrate` komutu gelince:
1. Süren her alarm için `end` olayı üretilir. Simülatördeki `EndActiveAlarmsAsync` ile aynı. Bu yapılmasaydı sunucuda bitişi hiç gelmeyen açık alarmlar kalırdı.
2. Dedektörler sıfırlanır.
3. `Collecting` durumuna geçilir.

Kalibrasyon fanın o anki hızında yapılır. PWM değiştirilince akım eşiği eski hıza göre kalır ve akım alarmı başlayabilir. Simülatör de böyle davranıyor; PWM değişikliğinden sonra yeniden kalibrasyon yapılmalıdır.

### 9.3 Cihaz durumu (`device_state.*`)

Simülatördeki `CurrentState` işleviyle aynı sırayla:
1. Kalibrasyon `Collecting` durumundaysa `calibrating`.
2. Herhangi bir dedektörde alarm sürüyorsa `alarm`.
3. Herhangi bir dedektörün son ölçümü eşiğin üstündeyse `warning`.
4. Diğer durumlarda `normal`.

### 9.4 Komut kuralları (`command_rules.*`)

Sunucudaki `CommandValidator` ile aynı kurallar uygulanır. Sunucu zaten denetliyor; cihaz yine de denetler, çünkü broker'a erişebilen herhangi bir istemci `cmd` konusuna yazabilir.

- **`calibrate`:** Parametre almaz.
- **`set_threshold`:** Yalnızca `temp` parametresini alır. Değer bir sayı olmalı ve 20 ile 100 arasında olmalı.
- **`set_pwm`:** Yalnızca `pwm` parametresini alır. Değer 0 ile 100 arasında bir tam sayı olmalı.
- **Diğer durumlar:** Bilinmeyen komut adı, eksik `cmd`, fazladan parametre ya da bozuk JSON reddedilir. Seri ekrana sebebiyle birlikte yazılır, durum değişmez.

`id` alanı yalnızca loglarda kullanılır. Son 8 komut kimliği tutulur (karar 13) ve aynı kimlikle gelen ikinci komut uygulanmaz.

### 9.5 Cihaz kimliği (`device_id.*`)

`isValidDeviceId(const char*)`, `Topics.IsValidDeviceId` ile aynı kuralı uygular: 3 ile 32 karakter, yalnızca `a-z`, `0-9` ve `-`. Kimlik geçersizse cihaz MQTT'ye bağlanmaz, LED açılış hatası gösterimine geçer ve seri ekrana sebebi yazılır.


## 10. LED gösterimleri (`control/status_led.*`)

LED yalnızca `loop` içinden, `millis()` ile zamanlanarak sürülür; `delay` kullanılmaz. Yanıp sönme ritmi `loop` her turda `statusLedUpdate(nowMs)` çağırdığı için çalışır. `loop` hiçbir yerde uzun süre beklemediği için ritim bozulmaz.

**Kart üstü LED (GPIO23), cihazın durumu:**
- `normal`: Sönük.
- `calibrating`: 500 ms yanık, 500 ms sönük.
- `warning`: 150 ms yanık, 150 ms sönük.
- `alarm`: Sürekli yanık.
- **Sensör arızası** (bir sensör geçerli ölçüm vermiyor): 2 saniyede bir iki kısa yanma. Kalibrasyon, alarm ve uyarı gösterimleri bundan önce gelir.
- **Açılış hatası** (geçersiz cihaz kimliği, eksik `secrets.h` değeri): 50 ms yanık, 50 ms sönük. Bu durumda cihaz başka hiçbir iş yapmaz.

**Harici LED (GPIO4), takılıysa (karar 11), bağlantının durumu:**
- MQTT bağlı: Sürekli yanık.
- ESP32'nin ağına en az bir cihaz bağlı ama sunucu bulunmadı ya da MQTT bağlı değil: 1 saniye aralıkla yanıp söner.
- ESP32'nin ağına bağlı cihaz yok: Sönük.

Durum LED'i ağdan bağımsızdır. Wi-Fi ya da broker yokken de eşik denetimi çalışır ve LED alarmı gösterir. Şartnamenin "Wi-Fi/MQTT koparsa yerel LED alarmı çalışmaya devam etmeli" kuralı bu yolla sağlanır.


## 11. Fan denetimi (`control/fan_controller.*`)

`FanController`, mevcut `fan` ve `fanStop` işlevlerini kullanır, ama `fanSoftStart` işlevini kullanmaz. `fanSoftStart` her adımda `delay` ile bekliyor; %100'e çıkarken yaklaşık 600 ms boyunca `loop` durur. `FanController` aynı yumuşak kalkışı bekletmeden yapar:

- `setTarget(percent)` hedef gücü kaydeder.
- `update(nowMs)` her `loop` turunda çağrılır. Son adımdan bu yana `FAN_SOFT_START_STEP_DELAY_MS` (30 ms) geçtiyse gücü `FAN_SOFT_START_STEP_PERCENT` (5) kadar hedefe yaklaştırır.
- Güç azalırken de aynı adımlar kullanılır.
- Yön her zaman ileridir.
- Her değişiklikte `appliedPercent` güncellenir; diğer görevler bunu `fanAppliedPercent` ile okur.

Fan modülü bağlı değilken de bu denetleyici çalışır. `FAN_OUTPUT` derleme ayarı `FAN_OUTPUT_NONE` yapılırsa pinlere hiçbir şey yazılmaz; yalnızca `appliedPercent` değişir ve sahte akım buna göre hesaplanır.

**Açılış sırası:**
1. `relaysBegin`
2. `fanBegin` (fan durur)
3. Seri ekran açılır.
4. Kalıcı ayarlar okunur.
5. Akım kaynağı başlatılır ve fan dururken sıfır noktası ölçülür.
6. Fan, kalıcı ayarlardaki PWM'e (yoksa 60'a) yumuşak kalkışla çıkarılır (karar 12).
7. `FAN_SETTLE_MS` (1500 ms) beklenir. Kalibrasyon gerekiyorsa bundan sonra başlar.


## 12. Haberleşme

### 12.1 Ağ ve sunucunun bulunması (`comms/network_link.*`, `comms/broker_discovery.*`)

**Ağ kipi `NETWORK_MODE` derleme bayrağıyla seçilir:**
- **`NETWORK_MODE_ACCESS_POINT`** (varsayılan, demo düzeni): ESP32 kendi ağını kurar, bilgisayar bu ağa bağlanır. Geliştirmenin de bu kipte yapılması önerilir; böylece demo düzeni her gün denenmiş olur.
- **`NETWORK_MODE_STATION`** (isteğe bağlı): ESP32 bir Wi-Fi yönlendiricisine bağlanır. Sunucunun adresi `secrets.h` içindeki `STATION_BROKER_HOST` değeridir; arama yapılmaz.

**Erişim noktası kipinin ayarları (`network_link.cpp`):**
- `WiFi.mode(WIFI_AP)`.
- `WiFi.softAPConfig(192.168.4.1, 192.168.4.1, 255.255.255.0)`. Bu ESP32'nin varsayılan adresidir. Açıkça yazılır, çünkü bilgisayardaki güvenlik duvarı kuralları bu alt ağa (192.168.4.0/24) göre yazılır (bölüm 17.2).
- `WiFi.softAP(AP_SSID, AP_PASSWORD, AP_CHANNEL, 0, AP_MAX_CONNECTIONS)`:
  - Ağ WPA2 ile şifrelidir; şifre en az 8 karakter olmalı, değilse açılış hatası verilir.
  - Ağ adı gizlenmez.
  - En fazla 2 cihaz bağlanabilir. Bu sayı bilgisayarın iki bağdaştırıcısına yeter ve dinleyicilerin telefonlarının ağa girmesini engeller.
- Kanal `AP_CHANNEL` ile seçilir (1, 6 ya da 11). Okulda 2,4 GHz kalabalıksa bir telefon uygulamasıyla boş kanal bakılıp değiştirilir.
- Wi-Fi uyku kipi kapatılır (`WiFi.setSleep(false)`).
- Wi-Fi olayları `WiFi.onEvent` ile dinlenir:
  - `ARDUINO_EVENT_WIFI_AP_STACONNECTED`: Bir cihazın bağlandığı MAC adresiyle loglanır.
  - `ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED`: Cihaza verilen adres (`info.wifi_ap_staipassigned.ip`) `stationEvents` kuyruğuna bırakılır.
  - `ARDUINO_EVENT_WIFI_AP_STADISCONNECTED`: Ayrılan cihazın MAC adresi loglanır ve kuyruğa "liste değişti" bilgisi bırakılır.

**Sunucu bulma görevinin durumları (`broker_discovery.cpp`, `brokerDiscoveryTask`):**

1. **`Searching` (arama):** MQTT istemcisi durmuş durumdadır. Aday adresler şunlardır:
   - `stationEvents` kuyruğundan gelen adresler.
   - `BROKER_CANDIDATE_REFRESH_MS` (3 sn) aralıkla okunan bağlı cihazların adresleri. Liste `esp_wifi_ap_get_sta_list` ile alınır, adresler `esp_netif_get_sta_list` ile eşlenir.
   - Kalıcı ayarlardaki `broker_ip`. Bu adres bağlı cihazlar arasındaysa ilk o denenir.

   Her aday için 1883 portuna TCP bağlantısı denenir: `WiFiClient::connect(ip, 1883, BROKER_PROBE_TIMEOUT_MS)`, süre sınırı 500 ms. Bağlantı açılırsa hemen kapatılır. Açık bulunan ilk aday seçilir. Hiçbir aday yoksa ya da hiçbirinde port açık değilse 3 saniye beklenip tekrarlanır.
2. **`serverClockSync` (saat alma):** Seçilen adresten saat alınır (bölüm 12.2). Başarısız olsa da sonraki adıma geçilir; saat daha sonra yeniden denenir.
3. **`Connecting` (bağlanma):** `esp_mqtt_client_set_uri(client, "mqtt://<adres>:1883")` ve `esp_mqtt_client_start` çağrılır. İki durumda istemci durdurulur (`esp_mqtt_client_stop`), aday `BROKER_REJECT_COOLDOWN_MS` (30 sn) boyunca atlanır ve aramaya dönülür:
   - `BROKER_CONNECT_TIMEOUT_MS` (15 sn) içinde bağlantı kurulmazsa.
   - Olay işleyicisi şifrenin reddedildiğini bildirirse.
4. **`Connected` (bağlı):**
   - Adres değiştiyse kalıcı ayarlara `broker_ip` olarak yazılır.
   - Bağlantı koparsa MQTT istemcisi aynı adrese kendisi yeniden bağlanmayı dener. `BROKER_LOST_AFTER_MS` (15 sn) içinde bağlanamazsa ya da o adres bağlı cihazlar listesinden çıktıysa istemci durdurulur ve aramaya dönülür.
   - Bağlıyken saat `CLOCK_RESYNC_INTERVAL_MS` (30 dk) aralıkla yeniden alınır.

Notlar:
- Port denemesi yalnızca "bu adreste 1883 portunda bir şey dinliyor" der. Yanlış bir cihaz seçilirse MQTT şifresi orada tutmaz ve 3. adımda o aday atlanır.
- Bilgisayarın iki bağdaştırıcısı aynı anda bağlıysa iki adres de aday olur. Mosquitto bütün arayüzlerde dinlediği için ikisi de çalışır; ilk bulunan kullanılır.
- Seri ekrana her aday için sonuç yazılır: "192.168.4.2:1883 açık", "kapalı" ya da "MQTT şifresi reddedildi".

**İstasyon kipi (isteğe bağlı):**
- `WiFi.mode(WIFI_STA)`, `WiFi.setAutoReconnect(true)`, `WiFi.begin(STATION_SSID, STATION_PASSWORD)`.
- Arama yapılmaz. Görev `STATION_BROKER_HOST` adresini tek aday sayar ve 2., 3. ve 4. adımları aynen uygular.

### 12.2 Saat ve `ts` (`comms/server_clock.*`)

Demoda internet olmadığı için NTP kullanılmaz. Saat, sunucunun HTTP yanıtlarındaki `Date` başlığından alınır. Kestrel bu başlığı her yanıta koyar; 20 Aralık 2026'da denendi: `Date: Sun, 20 Dec 2026 19:06:23 GMT` (saniye çözünürlüğü, GMT). Ne sunucu kodu ne MQTT sözleşmesi değişir.

**Saati alma (`serverClockSync(ip)`, `brokerDiscoveryTask` içinden çağrılır):**
1. `HTTPClient` ile `http://<adres>:8080/api/health` adresine `GET` isteği atılır. Süre sınırı `CLOCK_HTTP_TIMEOUT_MS` (2000 ms).
2. `collectHeaders` ile yalnızca `Date` başlığı toplanır. Kütüphane başlığı `String` olarak döndürür; değer yerel bir değişkende tutulur ve `c_str()` ile ayrıştırıcıya verilir.
3. İsteğin gönderildiği ve yanıtın geldiği an `millis()` ile ölçülür.
4. `parseHttpDate` başlığı epoch saniyesine çevirir.
5. Saat şöyle hesaplanır:
   ```
   epoch_ms = date_saniye × 1000 + 500 + istek_suresi_ms / 2
   ```
   500 ms eklenir, çünkü başlıktaki saniye yuvarlanmadan kesilmiştir; gerçek an o saniyenin içinde herhangi bir yerdedir. İstek süresinin yarısı, yanıtın yolda geçirdiği tahmini süredir.
6. `settimeofday` ile ESP32'nin sistem saati ayarlanır ve `clockSynced = true` yapılır. Seri ekrana eski ve yeni saat arasındaki fark yazılır.

**`parseHttpDate(const char* text, int64_t& epochSeconds)` (`lib/device_logic/http_date.*`):**
- Biçim RFC 1123: `Sun, 20 Dec 2026 19:06:23 GMT`. Ay adları İngilizcedir.
- Epoch saniyesi tarih alanlarından gün sayısı hesabıyla elle bulunur. `timegm` ESP32'nin C kütüphanesinde (newlib) bulunmayabilir; `mktime` ise yerel saat dilimine bağlıdır. Bu yüzden ikisi de kullanılmaz.
- Biçim tutmazsa `false` döner.
- Saf C++'tır; bilgisayarda birim testiyle sınanır.

**Saatin doğruluğu ve kalıcılığı:**
- Doğruluk yaklaşık ±1 saniyedir. Saniyede bir telemetri için yeterlidir.
- Saat her yeni bağlantıda ve bağlıyken 30 dakikada bir yeniden alınır. ESP32 saatinin bu sürede ne kadar kaydığı ölçülmedi; durum satırına her yeniden almada yapılan düzeltmenin büyüklüğü yazılır.
- Saat bir kez alındıktan sonra bağlantı kopsa da ESP32'nin saati işlemeye devam eder. Bu yüzden bağlantı yokken saklanan ölçümler doğru zaman damgası alır (bölüm 12.8). Saat yalnızca ESP32 yeniden başlayınca kaybolur.

**`int64_t epochMillisOrZero()`:**
1. `gettimeofday` ile saniyeyi ve mikrosaniyeyi alır.
2. `clockSynced` yanlışsa ya da saniye 1 577 836 800'den (1 Ocak 2020) küçükse 0 döndürür.
3. Değilse `saniye × 1000 + mikrosaniye / 1000` döndürür.

2020 sınırı sunucudaki `IngestService.EarliestTrustedDeviceTimestampMs` ile aynıdır. Saat alınmamışken `ts: 0` gider ve sunucu kendi alış zamanını kullanır.

`ts` değeri 2^32'den büyüktür (yaklaşık 1,8 × 10^12). JSON'a 64 bitlik tam sayı olarak yazılmalı (bölüm 12.5).

Bu yöntemin iki ön koşulu var:
- Sunucu ağa açık dinlemeli (bölüm 21).
- Bilgisayarın güvenlik duvarında 8080 portu için kural olmalı (bölüm 17.2).

Şartnamedeki `configTime(3*3600, 0, "pool.ntp.org")` satırı kullanılmaz. `ts` UTC epoch değeri olduğu için saat dilimi ayarı gerekmez.

### 12.3 MQTT istemcisi (`comms/mqtt_link.*`)

Önerilen kütüphane ESP-IDF'in kendi MQTT istemcisidir (karar 1). Arduino çekirdeği 2.0.17'nin içinde gelir, ek paket gerekmez: `#include <mqtt_client.h>`. Bu tasarımda kullanılan alanların ve işlevlerin kurulu çekirdekte var olduğu denetlendi: `lwt_qos`, `lwt_retain`, `keepalive`, `reconnect_timeout_ms`, `buffer_size`, `out_buffer_size`, `esp_mqtt_client_enqueue`, `esp_mqtt_client_set_uri`, `MQTT_EVENT_PUBLISHED`.

İstemci `setup` içinde `esp_mqtt_client_init` ile oluşturulur ama başlatılmaz. Başlatma, durdurma ve adres değiştirme yalnızca `brokerDiscoveryTask` içinden yapılır (bölüm 12.1).

Ayarlar (`esp_mqtt_client_config_t`; ESP-IDF 4.4'te bu yapının alanları düzdür, iç içe değildir):
- `uri`: Oluştururken yer tutucu olarak `mqtt://192.168.4.1:1883` verilir. Gerçek adresi sunucu bulma görevi `esp_mqtt_client_set_uri` ile verir; istemci adres verilmeden başlatılmaz.
- `client_id`: cihaz kimliği (`DEVICE_ID`).
- `username`: `MQTT_USERNAME` (`esp32`). `password`: `MQTT_PASSWORD`.
- `keepalive`: 15 saniye. Broker, 1,5 × 15 = yaklaşık 22 saniye cihazdan haber alamazsa son vasiyet mesajını yayınlar.
- `lwt_topic`: `iot26/p02/<id>/status`, `lwt_msg`: `offline`, `lwt_qos`: 1, `lwt_retain`: 1.
- `disable_clean_session`: 0 (temiz oturum; şartnameyle aynı).
- `reconnect_timeout_ms`: 5000.
- `buffer_size`: 512. Şartname PubSubClient için en az 512 bayt istiyor; aynı değer kullanılır.

Olay işleyicisi (`mqttEventHandler`) yalnızca kısa işler yapar ve hiçbir zaman beklemez:

**`MQTT_EVENT_CONNECTED`**
- `cmd` konusuna QoS 1 ile abone olur.
- `status` konusuna `online` metnini retain açık, QoS 1 ile yayınlar.
- `mqttConnected = true` yapar.

**`MQTT_EVENT_DISCONNECTED`**
- `mqttConnected = false` yapar.

**`MQTT_EVENT_DATA`**
- Konu `cmd` değilse atlanır.
- Mesaj parçalı geldiyse (`current_data_offset != 0` ya da `data_len != total_data_len`) atlanır ve log yazılır. 512 baytlık tampon ve kısa komutlarla bu durum beklenmez.
- Diğer durumlarda içerik `CommandMessage` yapısına kopyalanır ve `commandQueue` kuyruğuna beklemeden (0 tick) bırakılır.

**`MQTT_EVENT_PUBLISHED`**
- `msg_id` değeri `acknowledgedQueue` kuyruğuna bırakılır.

**`MQTT_EVENT_ERROR`**
- Hata türü ve bağlantı dönüş kodu loglanır. Yanlış şifre, broker'ın döndürdüğü "not authorised" koduyla burada görünür. Bu durumda `std::atomic<bool> mqttAuthRejected` bayrağı kaldırılır; sunucu bulma görevi bu bayrağı görünce adayı atlar.

**Gönderim (21 Aralık'ta değişti):** `loop` hiçbir zaman ağ işlemini beklememeli.
- Bu tasarımın ilk hâlinde gönderimler `esp_mqtt_client_enqueue` ile yapılacaktı. Uygulama sırasında bunun iki sorunu bulundu (ESP-IDF hata kaydı #15458):
  - MQTT görevi kuyruktaki mesajları her döngüde yalnızca bir tane ve aralarında 1 saniyeye kadar bekleyerek gönderiyor. Saklanmış telemetrinin saniyede 20 kayıtla gönderilmesi bu yolla mümkün değil.
  - Ağ koptuğunda `esp_mqtt_client_enqueue` çağrısının kendisi de saniyelerce bekleyebiliyor.
- Espressif bunu tasarım kararı sayıyor ve hemen gönderim için `esp_mqtt_client_publish`'i öneriyor.
- Yeni yöntem:
  - Ana döngü mesajı `mqttLinkSubmit` ile yayın görevinin FreeRTOS kuyruğuna bırakır (8 mesaj) ve beklemez. Kuyruk doluysa çağrı false döner.
  - Yayın görevi (`mqttPublishTask`) mesajı `esp_mqtt_client_publish` ile yazar. Yazma beklerse yalnızca yayın görevi bekler.
  - Alarm olaylarında yayın görevi, dönen mesaj kimliğini ayrı bir kuyrukla ana döngüye bildirir. Alarm gönderim kuyruğu broker onayını bu kimlikle eşleştirir (bölüm 12.6).

**Arduino çekirdeği 3.x notu:** ESP-IDF 5'te bu ayar yapısı iç içe biçime geçti (örneğin `broker.address.uri`). Proje çekirdek 2.0.17'de kaldığı sürece bu önemli değildir. Çekirdek yükseltilirse `mqtt_link.cpp` içindeki ayar kodu değişmelidir.

### 12.4 Mesajların gönderilme kuralları

**Telemetri**
- Ne zaman: her `Measurement` için bir kez, saniyede bir.
- Bağlantı yokken ya da saklanmış telemetri varken saklama kuyruğuna eklenir (bölüm 12.8). Saat alınmadıysa saklanmaz, atılır.
- QoS 0, retain kapalı.
- `seq`: açılıştan beri üretilen telemetri sayısıdır ve atılan telemetri için de artar. Sunucu atılan kısmı "paket kaybı" olarak görür; saklanıp sonradan gönderilen kısımda boşluk olmaz.

**Alarm olayı**
- Ne zaman: bir dedektör `Start` ya da `End` döndürdüğünde.
- Önce alarm gönderim kuyruğuna yazılır, bağlantı varsa hemen gönderilir.
- QoS 1, retain kapalı.
- `ts` olayın oluştuğu pencerenin bitiş anıdır; gecikmeli gönderilse de değişmez.

**Durum**
- `online`: olay işleyicisi her bağlantıda gönderir.
- `offline`: cihaz hiçbir zaman kendisi göndermez; yalnızca broker son vasiyet mesajı olarak yayınlar.
- QoS 1, retain açık.

**Kalibrasyon**
- Ne zaman: kalibrasyon bitince, `set_threshold` komutundan sonra (sıcaklık eşiği değiştiği için) ve her yeni bağlantıda bir kez.
- QoS 1, retain açık.

**Bağlantı kurulunca gönderim sırası:**
1. `online` (olay işleyicisi)
2. `calib`
3. Bekleyen alarm olayları, oluştukları sırayla
4. Saklanmış telemetri, sonra canlı telemetri

Bu sıra `device_app.cpp` içindeki `linkReady` ile sağlanır (24 Aralık 2026). Bağlantı MQTT görevinde kurulur ve çoğu zaman ana döngünün 10 ms'lik ölçüm beklemesine denk gelir. İlk sürümde döngü o turda, yeni bağlantıyı henüz işlemeden, sıradaki alarmı gönderiyordu. Alarm kalibrasyondan önce gidiyor, bir sonraki turda bağlantı işlenince ikinci kez gönderiliyordu. Kartta Mosquitto loguyla görüldü. Şimdi `linkReady`, bağlantı işlenene kadar hiçbir mesajın gönderilmesine izin vermez. `mqtt_link` bu yüzden bağlantı sayısını, bağlantıyı açık göstermeden önce artırır.

### 12.5 JSON (`comms/payloads.*`)

- **Kütüphane:** `bblanchon/ArduinoJson@7.4.3`. Bu, PlatformIO kayıt servisinde 20 Aralık 2026'da görülen son sürümdür.
- **64 bitlik tam sayı:** `ts` için gereklidir. Derleme bayrağına `-DARDUINOJSON_USE_LONG_LONG=1` eklenir. ArduinoJson 7'nin bunu varsayılan olarak açıp açmadığı doğrulanmadı; bayrak her durumda zararsızdır. Aşama 2'de seri ekrana yazılan JSON'da `ts` değerinin 13 haneli olduğu gözle denetlenir.
- **Çıktı tamponu:** JSON sabit boyutlu bir `char` dizisine yazılır (`PAYLOAD_BUFFER_SIZE = 512`), `String` kullanılmaz. `serializeJson` dönüş değeri tampon boyutuna eşit ya da büyükse mesaj kesilmiş demektir; gönderilmez ve log yazılır.
- **NaN değer:** Hiçbir değer `NaN` olarak JSON'a yazılmamalı. `payloads.cpp` her sayıyı yazmadan önce `isfinite` ile denetler.

Mesaj biçimleri, `Iot26.Contracts/Payloads.cs` ile aynı alan adlarıyla:

```json
{"seq":1234,"ts":1797788891605,"vib_rms_g":0.0421,"current_ma":187.5,"temp_c":31.62,"pwm":60,"state":"normal"}
```
Titreşim sensörü arızalıyken:
```json
{"seq":1235,"ts":1797788892605,"current_ma":187.5,"temp_c":31.62,"pwm":60,"state":"normal","sensor_faults":["vibration"]}
```
```json
{"ts":1797788891605,"type":"vibration","event":"start","value":0.0985,"threshold":0.0472}
```
```json
{"ts":1797788891605,"vib":{"mean":0.0349,"std":0.0041,"threshold":0.0472},"current":{"mean":180.6,"std":2.38,"threshold":187.7},"temp":{"threshold":50}}
```

Gelen komut:
```json
{"id":"c-8f2a01bc","cmd":"set_pwm","params":{"pwm":80}}
```

Telemetri mesajı yaklaşık 120 bayt, kalibrasyon mesajı yaklaşık 170 bayttır; 512 baytlık tampona sığar.

### 12.6 Alarm gönderim kuyruğu (`app/alarm_outbox.*`)

Bağlantı yokken oluşan alarm olayları kaybolursa sunucuda bitişi gelmeyen açık alarmlar ya da hiç başlamamış alarmlar kalır. Bu yüzden alarm olayları telemetriden farklı olarak saklanır (karar 7).

- `ALARM_OUTBOX_CAPACITY` (16) olaylık, RAM'de tutulan halka biçiminde bir dizi. Elektrik kesilirse içerik kaybolur.
- Her olay `AlarmEvent` yapısında tutulur: `ts`, tür, `start` ya da `end`, değer, eşik, oluştuğu an (`millis`), MQTT mesaj kimliği ve gönderilip gönderilmediği bilgisi.
- **Saat alınmadan oluşan olay (24 Aralık 2026):** Olay `ts` değeri `0` ile kuyruğa girer. Saat alınınca `stampUntimedEvents` olayın yaşını (`millis` farkı) şimdiki zamandan çıkarır ve gerçek zamanı bir kez yazar. Böylece bağlantıdan önce başlayan alarm bağlantı anına değil, oluştuğu ana kaydedilir. Zaman yeniden gönderirken değişmez; sunucu tekrarı bundan tanır. Saat hiç alınamazsa `ts` yine `0` gider.
- **Gönderme:** `mqttConnected` doğruysa sıradaki gönderilmemiş olay QoS 1 olarak yayın görevine verilir. Yayın görevinin bildirdiği mesaj kimliği kaydedilir. Olaylar tek tek gönderilir: bir olayın onayı gelmeden sıradaki gönderilmez. Aynı kanalın `end` olayı `start`'tan önce ulaşırsa sunucu `end`'i yok sayar ve alarm açık kalırdı.
- **Onayın kimlikten önce gelmesi:** Broker onayı, yayın görevinin kimlik bildiriminden önce ana döngüye ulaşabilir. Bu durumda onay saklanır ve kimlik gelince eşleştirilir.
- **Onay gelmezse:** Gönderilen olayın onayı 10 saniye (`ALARM_ACK_TIMEOUT_MS`) içinde gelmezse olay yeniden gönderilir.
- **Silme:** `acknowledgedQueue` kuyruğundan aynı mesaj kimliği gelince, yani broker QoS 1 onayını (PUBACK) gönderince olay silinir.
- **Bağlantı onaydan önce koparsa:** Olay "gönderilmemiş" sayılır ve yeniden bağlanınca tekrar gönderilir. Sunucu tekrarlanan olayları zararsız işler (bölüm 2.3).
- **Kuyruk dolarsa:** En eski olay atılır ve log yazılır. 16 olay, art arda 8 alarm başlayıp biten bir kopukluk demektir; bu projede beklenmez.

### 12.7 Bağlantı yokken davranış

- Ölçüm, kalibrasyon, eşik denetimi, LED ve fan denetimi aynen çalışır.
- Telemetri üretilir ve `seq` artar. Saat alındıysa telemetri saklama kuyruğuna eklenir; alınmadıysa atılır.
- Alarm olayları alarm gönderim kuyruğunda birikir.
- Gelen komut olmaz.
- Sunucu bulma görevi aramaya devam eder.
- Bağlantı geri gelince bölüm 12.4'teki sıra uygulanır.

### 12.8 Telemetri saklama kuyruğu (`app/telemetry_backlog.*`)

Bağlantı yokken üretilen telemetri RAM'de saklanır ve bağlantı gelince gönderilir. Böylece kısa bir kopukluktan sonra sunucudaki grafikte boşluk kalmaz ve veri doğru zamanlarıyla yerine oturur.

**Neden saat şart:** Saklanan bir ölçüm, gerçek zaman damgasıyla gönderilmezse sunucu ona kendi alış zamanını verir. 60 saklanmış ölçüm aynı saniyede ulaşır ve grafikte tek bir noktaya yığılır. Bu yüzden saat alınmadan önce üretilen ölçümler saklanmaz.

**Yapı:**
- `TELEMETRY_BACKLOG_CAPACITY` (600) kayıtlık, RAM'de tutulan halka biçiminde bir dizi. 600 kayıt, saniyede birden 10 dakika eder.
- Kayıtlar JSON olarak değil, sıkıştırılmış bir yapı olarak tutulur. `TelemetryRecord` yapısının alanları: `seq` (uint32), `ts` (int64), titreşim, akım ve sıcaklık (float), PWM (uint8), durum (uint8), sensör arıza bitleri (uint8). Kayıt başına yaklaşık 32 bayt, toplam yaklaşık 19 KB.
- Halka dizi `lib/device_logic/ring_buffer.h` içinde saf C++ olarak yazılır ve bilgisayarda test edilir.
- Elektrik kesilirse içerik kaybolur (flash kullanılmaz).

**Ekleme kuralı (`loop` içinde, her `Measurement` için):**
- Saat alınmadıysa (`windowEndEpochMs == 0`): kayıt saklanmaz. MQTT bağlıysa ve kuyruk boşsa doğrudan gönderilir, değilse atılır.
- Saat alındıysa ve MQTT bağlıysa ve kuyruk boşsa: kayıt doğrudan gönderilir.
- Diğer bütün durumlarda kayıt kuyruğun sonuna eklenir. Bağlıyken bile kuyruk boş değilse canlı kayıt kuyruğa girer. Böylece gönderim sırası ve `seq` sırası korunur. Sırası bozulsaydı sunucu düşen `seq` değerini "cihaz yeniden başladı" diye loglardı.
- Kuyruk doluysa en eski kayıt atılır ve atılan kayıt sayısı artırılır.

**Gönderme kuralı:**
- MQTT bağlıyken ve alarm gönderim kuyruğu boşken, her `loop` turunda kuyruğun başından kayıt alınıp gönderilir.
- Gönderim hızı saniyede en fazla `TELEMETRY_BACKLOG_SEND_PER_SECOND` (20) kayıttır. Bu sınır olmasaydı 600 kayıt aynı anda gönderilirdi: MQTT istemcisinin kuyruğu dolardı ve panel bir anda yüzlerce olay alırdı. Bu hızla 600 kayıt yaklaşık 30 saniyede biter. Bu sırada saniyede bir yeni kayıt eklendiği için kuyruk saniyede net 19 kayıt azalır.
- Kayıt QoS 0 olarak yayın görevine verildiği anda kuyruktan silinir. QoS 0'da broker onay göndermez. Bağlantı tam o sırada koparsa birkaç kayıt kaybolabilir; bu kabul edilir.

**Sunucu tarafında beklenen sonuç:**
- Saklanmış telemetri kendi `ts` değeriyle kaydedilir ve grafikteki boşluk dolar. Canlı grafik son 5 dakikayı gösterdiği için daha eski kayıtlar orada görünmez; panelde bir zaman aralığı seçilince görünür.
- Sunucu, cihaz sessiz kaldığı için cihazı çevrimdışı saymış olabilir. İlk ulaşan kayıtla cihaz çevrimiçi olur.
- Açık bir alarm varken gelen saklanmış ölçümler, o alarmın tepe değerini güncelleyebilir. Bu doğrudur, çünkü ölçümler alarm süresinde gerçekten alınmıştır.

**Durum satırında:** kuyruktaki kayıt sayısı, toplam saklanan ve toplam atılan kayıt sayısı yazılır.


## 13. Kalıcı ayarlar (`app/settings_store.*`)

Arduino'nun `Preferences` kütüphanesiyle NVS'ye yazılır. Ad alanı `iot26`.

- **`cal_v1`:** Kalibrasyon. `CalibrationRecord` yapısı ikili veri (blob) olarak yazılır:
  - `uint32_t magic`
  - `uint16_t version`
  - titreşim ve akım için ortalama, standart sapma ve eşik
  - kalibrasyonun yapıldığı PWM
  - `uint32_t crc`

  Okumada magic, sürüm ve CRC tutmazsa kalibrasyon yok sayılır.
- **`temp_thr`:** Sıcaklık eşiği. `float`, varsayılan 50.
- **`pwm`:** Son verilen PWM. `uint8_t`, varsayılan 60.
- **`broker_ip`:** Son başarılı MQTT bağlantısının kurulduğu adres. `uint32_t`, yoksa 0. Sunucu bulma görevi açılışta ilk bu adresi dener (bölüm 12.1).

Yazma yalnızca değer değişince yapılır. Bu ayarlar seyrek değiştiği için flash ömrü sorun değildir.

Kalıcı ayarlardan kalibrasyon okunursa cihaz açılışta kalibrasyon yapmaz, doğrudan eşik denetimine geçer ve ilk bağlantıda `calib` mesajını yayınlar (karar 4).


## 14. Derleme hedefleri ve ayarlar

### 14.1 `platformio.ini` değişiklikleri

**Bugünkü hâli:** Bu bölümdeki örnek tasarım sırasındaki öneridir. Uygulamada `-U` ile bayrak kaldırma kullanılmadı; ortak ayarlar `[device_common]` bölümünde duruyor ve her hedef kendi seçeneklerini yazıyor (`MIMARI-INCELEME.md`, bölüm 5.16). Bugünkü hedefler:
- `device_real_sensors`: asıl uygulama, üç gerçek sensörle.
- `device`, `device_mock_imbalance`, `device_mock_overload`, `device_mock_sensor_fault`: sahte sensörlerle, hazır senaryolar.
- Donanım testleri: `fan_current_test`, `mpu_test`, `fan_vibration_test`, `pwm_sampling_test`, `pt100_test`, `pt100_noise_test`, `endurance_test`.
- Bilgisayarda çalışan testler: `native`, `native_app`.

Aşağıdaki örnekteki `device_fan_acs712` hedefi kaldırıldı. `SOURCE_ADS1115` ve `SOURCE_PT100_ADS1115` seçenekleri tanımlı, ama kodları yazılmadı; seçilirlerse derleme `#error` ile durur.

**Önce ortak ayarların yeri değişir.** Bugün ESP32'ye özgü ortak ayarlar (`platform`, `board`, `framework`, `monitor_*`, `upload_speed`, `extra_scripts`, `build_flags`) `[env]` bölümünde. PlatformIO bu bölümü **bütün** hedeflere uygular. Bölüm 17.1'deki bilgisayarda çalışan `native` hedefi de bu ayarları devralır ve ESP32 kartı ile Arduino çatısı istendiği için açılamaz. Bu yüzden:

1. `[env]` bölümünün içeriği olduğu gibi `[esp32_common]` adlı yeni bir bölüme taşınır.
2. Mevcut `[env:mpu_test]` ve `[env:fan_current_test]` hedeflerine `extends = esp32_common` satırı eklenir.

Test hedeflerinin davranışı değişmez. Bu değişiklikten sonra iki test hedefinin derlendiği denetlenir.

```ini
; Asıl uygulama. Varsayılan hedef değildir; test hedefleri olduğu gibi kalır.
[env:device]
extends = esp32_common
build_src_filter = +<*> -<apps/> +<apps/device/>
lib_deps =
    bblanchon/ArduinoJson@7.4.3
build_flags =
    ${esp32_common.build_flags}
    -DARDUINOJSON_USE_LONG_LONG=1
    -DNETWORK_MODE=NETWORK_MODE_ACCESS_POINT
    -DVIBRATION_SOURCE=SOURCE_MOCK
    -DCURRENT_SOURCE=SOURCE_MOCK
    -DTEMPERATURE_SOURCE=SOURCE_MOCK
    -DFAN_OUTPUT=FAN_OUTPUT_L9110
    -DMOCK_SCENARIO=MOCK_SCENARIO_NORMAL
    -DMOCK_SCENARIO_CLOCK_START=CLOCK_START_FIRST_MQTT_CONNECT
    -DMOCK_RANDOM_SEED=12345

; Uçtan uca denemeler için hazır hedefler. Yalnızca senaryo değişir.
[env:device_mock_imbalance]
extends = env:device
build_flags = ${env:device.build_flags} -UMOCK_SCENARIO -DMOCK_SCENARIO=MOCK_SCENARIO_IMBALANCE

[env:device_mock_overload]
extends = env:device
build_flags = ${env:device.build_flags} -UMOCK_SCENARIO -DMOCK_SCENARIO=MOCK_SCENARIO_OVERLOAD

; Bugünkü donanım: gerçek fan ve gerçek ACS712, titreşim ve sıcaklık sahte.
[env:device_fan_acs712]
extends = env:device
build_flags = ${env:device.build_flags} -UCURRENT_SOURCE -DCURRENT_SOURCE=SOURCE_ESP_ADC
```

`-U` ile önceki tanımı kaldırıp yeniden tanımlamanın PlatformIO'da beklendiği gibi çalıştığı aşama 1'de derlenerek doğrulanmalı. Çalışmazsa her hedef bayraklarını tek tek yazar.

Bayrakların alabileceği değerler:
- **`NETWORK_MODE`:** `NETWORK_MODE_ACCESS_POINT` (demo düzeni), `NETWORK_MODE_STATION`.
- **`VIBRATION_SOURCE`:** `SOURCE_MOCK`, `SOURCE_MPU6050`.
- **`CURRENT_SOURCE`:** `SOURCE_MOCK`, `SOURCE_ESP_ADC`, `SOURCE_ADS1115`.
- **`TEMPERATURE_SOURCE`:** `SOURCE_MOCK`, `SOURCE_MAX31865`, `SOURCE_PT100_ADS1115`.
- **`FAN_OUTPUT`:** `FAN_OUTPUT_L9110`, `FAN_OUTPUT_NONE`.

Bu adların sayısal karşılıkları `device_config.h` başında `#define` ile tanımlanır. Geçersiz bir değer `#error` ile derlemeyi durdurur.

### 14.2 `secrets.h`

```cpp
#pragma once
// Bu dosya depoya girmez (.gitignore). Şablon: secrets.example.h

// ESP32'nin kurduğu ağ (erişim noktası kipi). Şifre en az 8 karakter olmalı.
constexpr char AP_SSID[] = "IoT26-esp32-01";
constexpr char AP_PASSWORD[] = "...";
constexpr uint8_t AP_CHANNEL = 6;            // 1, 6 ya da 11
constexpr uint8_t AP_MAX_CONNECTIONS = 2;

// İstasyon kipi (isteğe bağlı): ESP32'nin bağlanacağı yönlendirici ve sunucunun sabit adresi.
// Erişim noktası kipinde kullanılmaz.
constexpr char STATION_SSID[] = "";
constexpr char STATION_PASSWORD[] = "";
constexpr char STATION_BROKER_HOST[] = "";

// MQTT kimliği. Şifre, ana klasördeki .env dosyasındaki MQTT_ESP32_PASS değeridir.
constexpr char MQTT_USERNAME[] = "esp32";
constexpr char MQTT_PASSWORD[] = "...";
constexpr char DEVICE_ID[] = "esp32-01";
```

Erişim noktası kipinde sunucunun adresi yazılmaz; ESP32 onu bulur (bölüm 12.1). Portlar sabittir ve `device_config.h` içindedir: MQTT 1883, sunucunun HTTP portu 8080.

`secrets.h` yoksa derleme anlaşılır bir hata vermelidir. `main.cpp` içinde `__has_include("secrets.h")` denetlenir ve dosya yoksa `#error "include/secrets.h yok; secrets.example.h dosyasını kopyalayın"` yazılır.

### 14.3 `device_config.h` içindeki sayısal ayarlar

Bütün sayılar adlı sabittir; kodun içinde çıplak sayı yazılmaz. İlk değerler:

**Örnekleme**
- `SAMPLE_TICK_US = 2000`
- `TICKS_PER_WINDOW = 500`
- `LATE_TICK_LIMIT_US = 2500`
- `MINIMUM_VALID_SAMPLE_RATIO = 0.9`
- `CURRENT_SAMPLES_PER_TICK = 2`

**Kalibrasyon**
- `CALIBRATION_WINDOW_COUNT = 10`
- `CALIBRATION_MAX_WINDOWS = 30`
- `THRESHOLD_SIGMA_MULTIPLIER = 3.0`
- `CALIBRATION_MINIMUM_MARGIN_VIBRATION_RATIO`, `CALIBRATION_MINIMUM_MARGIN_CURRENT_MA` (karar 9)

**Eşik denetimi**
- `REQUIRED_CONSECUTIVE_SAMPLES = 3`
- `DEFAULT_TEMPERATURE_THRESHOLD_C = 50`
- `TEMPERATURE_THRESHOLD_MINIMUM_C = 20`, `TEMPERATURE_THRESHOLD_MAXIMUM_C = 100`

**Akım**
- `CURRENT_SENSOR_POLARITY` (+1 ya da -1)
- `CURRENT_ZERO_DEADBAND_MA = 50`, `CURRENT_NEGATIVE_TOLERANCE_MA = 100`, `CURRENT_MAXIMUM_PLAUSIBLE_MA = 2000`
- `CURRENT_ZERO_SAMPLE_COUNT = 1000`

**Fan**
- `DEFAULT_PWM_PERCENT = 60`
- `FAN_SOFT_START_STEP_PERCENT` ve `FAN_SOFT_START_STEP_DELAY_MS`: mevcut `config.h` değerleri kullanılır.

**Ağ ve sunucu bulma**
- `AP_LOCAL_IP = 192.168.4.1`, `AP_SUBNET_MASK = 255.255.255.0`
- `MQTT_PORT = 1883`, `SERVER_HTTP_PORT = 8080`
- `BROKER_CANDIDATE_REFRESH_MS = 3000`
- `BROKER_PROBE_TIMEOUT_MS = 500`
- `BROKER_CONNECT_TIMEOUT_MS = 15000`
- `BROKER_REJECT_COOLDOWN_MS = 30000`
- `BROKER_LOST_AFTER_MS = 15000`
- `STATION_EVENT_QUEUE_LENGTH = 8`

**MQTT**
- `MQTT_KEEPALIVE_SECONDS = 15`
- `MQTT_RECONNECT_TIMEOUT_MS = 5000`
- `MQTT_BUFFER_SIZE = 512`
- `PAYLOAD_BUFFER_SIZE = 512`
- `COMMAND_PAYLOAD_MAX_BYTES = 256`

**Kuyruklar**
- `MEASUREMENT_QUEUE_LENGTH = 4`
- `COMMAND_QUEUE_LENGTH = 8`
- `PUBLISHED_QUEUE_LENGTH = 16`
- `ALARM_OUTBOX_CAPACITY = 16`
- `TELEMETRY_BACKLOG_CAPACITY = 600`
- `TELEMETRY_BACKLOG_SEND_PER_SECOND = 20`

**Saat**
- `CLOCK_HTTP_PATH = "/api/health"`
- `CLOCK_HTTP_TIMEOUT_MS = 2000`
- `CLOCK_RESYNC_INTERVAL_MS = 1800000` (30 dakika)
- `EARLIEST_TRUSTED_EPOCH_SECONDS = 1577836800`

**Durum satırı**
- `STATUS_LINE_INTERVAL_MS = 60000`


## 15. Kod kuralları

Bu klasördeki mevcut kod bu kurallara uyuyor; yeni kod da aynı biçimde yazılmalı:

- Tanımlayıcılar (değişken, işlev, sınıf, dosya adı) İngilizce; yorumlar ve seri ekran metinleri Türkçe.
- Her aşikâr olmayan adımın üstünde **ne yaptığını ve neden** yazan düz bir Türkçe yorum olur. Yorumlarda bu belgeye ya da başka belgelere bölüm numarasıyla atıf yapılmaz; yorum kendi başına anlaşılır olmalı. Yorumlarda ok işareti ya da benzeri simgeler kullanılmaz; tam cümle yazılır.
- Seri ekrana giden bütün metinler `texts.h` içinde `constexpr char` sabitidir. Bu dosyada önekler mevcut kodla aynıdır (`TEXT_`).
- Sebepler ve durumlar `enum class ... : uint8_t` olarak tanımlanır. Her enum için aynı sırada bir metin tablosu tutulur ve tablonun uzunluğu `static_assert` ile `Count` değerine bağlanır (`SensorStatus` gibi).
- Seri ekrana yalnızca `logLine` ile yazılır; `Serial.printf` doğrudan kullanılmaz.
- `String` birleştirmesi yapılmaz. Metin `snprintf` ile sabit boyutlu `char` dizisinde üretilir. Dizi boyutları adlı sabittir.
- `delay` yalnızca `setup` içinde ve açılışın ilk bekleme adımlarında kullanılır; `loop` ve görevler beklemek için `millis` ya da `vTaskDelayUntil` kullanır.
- `lib/device_logic/` içinde `Arduino.h` dahil edilmez; bu kod bilgisayarda derlenebilmeli.
- Derleme `-Wall` ile uyarısız olmalı. `volatile` değişkende `++` kullanılmaz (`-Wvolatile` uyarısı); paylaşılan değişkenler için `std::atomic` kullanılır.
- `include/pins.h` dosyasındaki pinler değiştirilmez.


## 16. Hata durumları ve davranış

**ESP32'nin ağına hiç cihaz bağlı değil**
- Davranış: Ölçüm ve LED çalışır. Bağlantı LED'i sönük kalır. Sunucu bulma görevi beklemeye devam eder. Seri ekrana 10 saniyede bir "ağa bağlı cihaz yok" yazılır.

**Bağlı cihaz var ama hiçbirinde 1883 portu açık değil** (Mosquitto çalışmıyor ya da güvenlik duvarı engelliyor)
- Davranış: Arama 3 saniyede bir tekrarlanır. Bağlantı LED'i yanıp söner. Seri ekrana her aday için "kapalı" yazılır. Port kapalıysa ESP32 sunucuyu bulamaz; ESP32 tarafında bunun ayrı bir belirtisi yoktur, bu yüzden bilgisayarda Mosquitto'nun çalıştığı ve güvenlik duvarı kuralı denetlenir.

**Broker'a bağlantı koptu** (Mosquitto durduruldu, bilgisayar ağdan ayrıldı)
- Davranış: MQTT istemcisi 5 saniyede bir aynı adresi yeniden dener. 15 saniye içinde bağlanamazsa arama baştan başlar. Telemetri saklama kuyruğuna girer.

**MQTT şifresi yanlış**
- Davranış: Broker bağlantıyı "not authorised" koduyla reddeder. Seri ekrana "MQTT şifresi ya da kullanıcı adı yanlış" yazılır. Aday 30 saniye atlanır, sonra yeniden denenir.

**Sunucudan saat alınamıyor** (sunucu çalışmıyor, sunucu yalnızca `localhost` üzerinde dinliyor ya da 8080 portu güvenlik duvarında kapalı)
- Davranış: MQTT bağlantısı yine kurulur. Mesajlar `ts: 0` ile gider; sunucu kendi alış zamanını kullanır. Bağlantı yokken telemetri saklanmaz. Seri ekrana 60 saniyede bir "saat alınmadı" yazılır. Saat almak bağlıyken 60 saniyede bir yeniden denenir.

**Bir sensörün `begin` işlevi başarısız**
- Davranış: Kaynak `NotStarted` döndürür. Telemetriye etkisi karar 5'e bağlıdır. Seri ekrana açılışta hangi kaynağın başlatılamadığı yazılır.

**I2C okumaları art arda başarısız**
- Davranış: `i2cRecover` ve `mpuConfigure` çağrılır (bölüm 7.6). Pencerede yeterli örnek yoksa titreşim `ReadError` olur.

**Akım eksi okunuyor**
- Davranış: Bölüm 8.2, adım 5.

**Komut JSON'u bozuk ya da kurala uymuyor**
- Davranış: Reddedilir, sebebi yazılır, durum değişmez.

**Komut kuyruğu ya da ölçüm kuyruğu dolu**
- Davranış: Yeni eleman atılır. Sayaç durum satırında görünür.

**`secrets.h` değerleri geçersiz** (boş ağ adı, 8 karakterden kısa ağ şifresi, geçersiz cihaz kimliği)
- Davranış: Açılış hatası LED gösterimi. Cihaz başka iş yapmaz, sebebi 5 saniyede bir yazılır.

**Bellek**
- 60 saniyede bir yazılan durum satırında boş yığın belleği (`ESP.getFreeHeap()`) ve en düşük boş bellek (`ESP.getMinFreeHeap()`) yazılır. Uzun denemede bu değerlerin düşmeye devam etmediği denetlenir.

**Durum satırının içeriği:**
- çalışma süresi
- ağa bağlı cihaz sayısı ve bulunan sunucu adresi
- MQTT durumu
- saatin alınıp alınmadığı ve son düzeltmenin büyüklüğü
- kalibrasyon durumu
- gönderilen, saklanan ve atılan telemetri sayısı; saklama kuyruğundaki kayıt sayısı
- alarm kuyruğundaki olay sayısı
- geç kalan uyanış sayısı
- kuyruklardan atılan eleman sayıları
- boş bellek


## 17. Test ve doğrulama

### 17.1 Bilgisayarda birim testleri

`lib/device_logic/` için PlatformIO'nun `native` hedefi ve Unity test çatısı kullanılır:

```ini
; Bilgisayarda çalışan birim testleri. esp32_common bölümünü devralmaz.
[env:native]
platform = native
test_framework = unity
build_flags = -std=gnu++17
```

Bu hedefin çalışabilmesi için bölüm 14.1'deki `[esp32_common]` düzenlemesi yapılmış olmalı. `native` hedefi `src/` klasörünü derlemez; testler `lib/device_logic/` ve `lib/signal_math/` kütüphanelerini kullanır. `extra_scripts` içindeki Windows kod sayfası betiğinin (`tempfile_encoding.py`) `native` hedefinde de gerekip gerekmediği denenerek görülür. Klasör yolundaki "ı" harfi bilgisayarın derleyicisinde de sorun çıkarabilir.

Testler (`test/test_device_logic/test_main.cpp`):
- **Eşik dedektörü:** 2 aşım alarm başlatmaz, 3 aşım başlatır; eşiğe eşit değer aşım sayılmaz; araya giren tek normal ölçüm sayacı sıfırlar; alarm sürerken 3 normal ölçüm alarmı bitirir; `reset` sonrası durum temizdir.
- **Kalibrasyon hesabı:** bilinen 10 değerden ortalama, nüfus standart sapması ve eşik; en küçük pay kuralı (karar 9).
- **Cihaz durumu:** dört durumun öncelik sırası.
- **Komut kuralları:** sunucudaki `ApiTests.Command_Invalid_Returns400_AndNothingIsPublished` testindeki 12 geçersiz istek ve 3 geçerli istek aynen.
- **Cihaz kimliği:** `TopicTests` içindeki geçerli ve geçersiz kimlik örnekleri aynen.
- **Sahte modeller:** belirli bir tohumla ilk değerlerin aralıkta olduğu; `imbalance` senaryosunda 30-60. saniye arasında çarpanın 4 olduğu; `overload` senaryosunda 30. saniyeden sonra akımın saniyede 2 mA arttığı.
- **HTTP Date ayrıştırıcısı:** `Sun, 20 Dec 2026 19:06:23 GMT` metninin doğru epoch saniyesine çevrilmesi; artık yıl (29 Şubat 2028) ve yıl sonu; bozuk biçimlerin (`GMT` eksik, ay adı yanlış, boş metin) reddedilmesi.
- **Halka dizi:** sırayla ekleme ve alma; dolunca en eskinin atılması ve atılan sayısının artması; boşken almanın başarısız olması.

**Asıl uygulamanın testleri:** `native_app` hedefi gerçek `device_app.cpp` dosyasını ve sensör kaynaklarını sahte donanımla çalıştırır (`test/test_device_app/`). Sensörün açılışta takılı olmaması, çalışırken kopması, bağlantının ölçüm beklenirken kurulması ve onayı gelmeyen alarmın yeniden gönderilmesi gibi durumları kart olmadan dener. İki hedefte toplam 63 test vardır.

**Ön koşul:** `native` hedefi bilgisayarda bir C++ derleyicisi (Windows'ta MinGW-w64 `g++`) ister. Testler 24 Aralık 2026'da MSYS2 içindeki MinGW-w64 ile çalıştırıldı.

### 17.2 Uçtan uca denemeler

**Not:** UD denemeleri tasarım sırasında, sahte sensörlü yazılım için yazıldı. Gerçek sensörlerle yapılan denemeler ve sonuçları `UCTAN-UCA-DOGRULAMA.md` belgesindedir.

**Ön koşullar:** Bunlar demo gününün de hazırlık listesidir.

1. **Sunucu ağa açık dinliyor.** Sunucu `localhost` yerine bütün arayüzlerde dinlemeli; yoksa ESP32 saati alamaz. MQTT şifresi user-secrets ile verilmiş olmalı. Depo kök klasöründen:
   ```
   dotnet run --project src/Iot26.Server -- --urls http://0.0.0.0:8080
   ```
   `--urls` seçeneğinin `launchSettings.json` içindeki `localhost` ayarını ezdiği 20 Aralık 2026'da denendi; sunucu `0.0.0.0` üzerinde dinledi.
2. **Mosquitto projenin şifreli ayarıyla çalışıyor.** 1883 portunda, bütün ağ arayüzlerinde dinlemeli. Depo kök klasöründen:
   ```
   mosquitto -c mosquitto/config/mosquitto.local.conf -v
   ```
   - Windows'un Mosquitto servisi kullanıcı tarafından durduruldu.
   - `mosquitto.local.conf` dosyası 24 Aralık 2026'da gerçek kartla kullanıldı.
3. **Güvenlik duvarı kuralları var.** 20 Aralık 2026'da denetlendi: 1883 portu için kural yok. Windows, ESP32'nin ağını büyük ihtimalle "Ortak" ağ sayar. Bu yüzden kurallar bütün profillerde geçerli olmalı. Kurallar yalnızca ESP32'nin alt ağından (192.168.4.0/24) gelen bağlantılara izin verir; böylece bilgisayar bir kafenin ağına bağlandığında bu portlar oraya açılmaz. Yönetici olarak açılmış PowerShell'de, iki ayrı satır:
   ```
   New-NetFirewallRule -DisplayName "IoT26 MQTT 1883" -Direction Inbound -Protocol TCP -LocalPort 1883 -RemoteAddress 192.168.4.0/24 -Action Allow -Profile Any
   New-NetFirewallRule -DisplayName "IoT26 Sunucu 8080" -Direction Inbound -Protocol TCP -LocalPort 8080 -RemoteAddress 192.168.4.0/24 -Action Allow -Profile Any
   ```
4. **Bilgisayar ESP32'nin ağına bağlı.** Ağ bir kez elle seçilip şifre girilir ve "Otomatik olarak bağlan" işaretlenir. Bilgisayarın iki Wi-Fi bağdaştırıcısı var. Ayarlar iki bağdaştırıcıya birden uygulanabilir; bu durum UD-17'de denenir.
5. **Panel internetsiz açılabiliyor.** Chart.js sunucunun kendi dosyalarına alındı ve internetsiz denendi (bölüm 21). Panel `http://localhost:8080/?device=esp32-01` adresinden açılır.

Her denemede "sunucuda beklenen" maddeleri panelden, `GET /api/devices/esp32-01/alarms` yanıtından ya da sunucu logundan denetlenir.

**UD-01 · İlk bağlantı**
- Hedef: `device`.
- Adım: Bilgisayar açık, sunucu ve Mosquitto çalışıyor. Kartı açın. Bilgisayarın ESP32'nin ağına kendiliğinden bağlandığını Windows'un Wi-Fi simgesinden izleyin.
- Cihazda beklenen: Seri ekranda sırasıyla "ağ açıldı: IoT26-esp32-01", "cihaz bağlandı", "192.168.4.2 adresi verildi", "192.168.4.2:1883 açık", "saat alındı", "MQTT bağlandı". LED 10 saniye yavaş yanıp söner (kalibrasyon), sonra söner.
- Sunucuda beklenen: Cihaz listede görünür, durumu `online`. 10 saniye sonra `calib` gelir ve panelde eşik çizgileri çizilir. Telemetrinin `ts` değeri 0 değil, bilgisayarın saatine yakın bir değer.

**UD-02 · Normal akış**
- Hedef: `device`.
- Adım: 5 dakika bekleyin.
- Cihazda beklenen: Durum satırında atılan telemetri yok, geç kalan uyanış yok ya da çok az.
- Sunucuda beklenen: Dakikada yaklaşık 60 telemetri satırı. Sunucu logunda "paket kaybı" ya da "geçersiz mesaj" uyarısı yok. Panelde üç grafik akar, rozet "Normal".

**UD-03 · Titreşim alarmı**
- Hedef: `device_mock_imbalance`.
- Adım: Kartı açın, 90 saniye bekleyin.
- Cihazda beklenen: Senaryo saatinin 30. saniyesinden yaklaşık 3 saniye sonra LED sürekli yanar, 60. saniyeden yaklaşık 3 saniye sonra söner.
- Sunucuda beklenen: Tek bir `vibration` alarmı açılır ve yaklaşık 30 saniye sonra kapanır. Rozet bu sürede "Alarm". Simülatörle yapılan sunucu denemesindeki sonuçla aynı.

**UD-04 · Akım ve sıcaklık alarmı**
- Hedef: `device_mock_overload`.
- Adım: Kartı açın, 3 dakika bekleyin.
- Sunucuda beklenen: Önce `current` alarmı (senaryo saatinin yaklaşık 35. saniyesi), yaklaşık bir dakika sonra `temperature` alarmı açılır. İkisi de açık kalır.

**UD-05 · Fan hızı ve yeniden kalibrasyon**
- Hedef: `device`.
- Adım: Panelde PWM kaydırıcısını 80'e çekin. 10 saniye sonra **Kalibre Et** düğmesine basın.
- Cihazda beklenen: Seri ekranda "PWM 80". Sahte akım 180'den yaklaşık 240 mA'e çıkar (fan bağlıysa fan hızlanır). 3 saniye içinde akım alarmı başlar. Kalibrasyon komutunda önce akım alarmı için `end` gönderilir, sonra 10 saniyelik kalibrasyon yapılır.
- Sunucuda beklenen: Akım alarmı açılır ve kalibrasyon komutuyla kapanır. Yeni `calib` mesajında akım eşiği yaklaşık 240 mA'in biraz üstünde. Panel "Kalibrasyon güncellendi" der.

**UD-06 · Sıcaklık eşiği ve kalıcılık**
- Hedef: `device`.
- Adım: Panelde sıcaklık eşiğini 30 yapın. Sonra kartın RST düğmesine basın.
- Cihazda beklenen: Sahte sıcaklık 30 °C'yi geçince 3 saniye içinde sıcaklık alarmı başlar. Yeniden açılışta seri ekranda "sıcaklık eşiği 30 °C (kalıcı ayardan)" ve, karar 4 kabul edildiyse, "kalibrasyon kalıcı ayardan yüklendi" yazar.
- Sunucuda beklenen: `calib` mesajında `temp.threshold: 30`. Yeniden açılışta sunucu logunda "Cihaz yeniden başlamış" (seq düştüğü için).

**UD-07 · Broker kesintisi sırasında alarm**
- Hedef: `device_mock_imbalance`, karar 3 seçeneği `CLOCK_START_BOOT`.
- Adım: Kartı açın. Seri ekranda "saat alındı" ve "MQTT bağlandı" görünür görünmez Mosquitto'yu durdurun. Senaryo saati açılışta başladığı için seri ekrandaki çalışma süresinden izlenir: çalışma süresi 70 saniyeyi geçince Mosquitto'yu yeniden başlatın. Bağlantı 30 saniyeden uzun sürerse alarm bağlantıdan önce başlar; bu durumda denemeyi RST ile yeniden başlatın.
- Cihazda beklenen: LED, broker yokken de 33. saniyede yanar, 63. saniyede söner. Durum satırında alarm kuyruğunda 2 olay ve saklama kuyruğunda kesinti süresi kadar kayıt görünür. Bağlantıdan sonra alarm kuyruğu hemen, saklama kuyruğu yaklaşık 3 saniyede boşalır.
- Sunucuda beklenen:
  - Bağlantı geri gelince `vibration` alarmı **cihazın kendi zaman damgalarıyla** (33. ve 63. saniye) açılmış ve kapanmış olarak görünür.
  - Kesinti süresinin telemetrisi doğru zaman damgalarıyla gelir ve grafikteki boşluk dolar. Sunucu logunda "paket kaybı" yazmaz.
  - Kesinti sırasında panelde cihaz "Çevrimdışı" görünür; bu cihaz hatası değildir.

**UD-08 · Elektrik kesintisi**
- Hedef: `device`.
- Adım: Kartın beslemesini çekin. 60 saniye sonra geri takın.
- Bilgisayarda beklenen: ESP32'nin ağı kaybolduğu için bilgisayarın Wi-Fi bağlantısı kopar. Windows başka bir bilinen ağa geçebilir. ESP32 geri gelince bilgisayar onun ağına kendiliğinden yeniden bağlanmalı. Bağlanmazsa "Otomatik olarak bağlan" ayarı ve öteki bilinen ağların önceliği denetlenir.
- Sunucuda beklenen: Yaklaşık 10 saniye sonra sunucu, sessizlikten dolayı cihazı çevrimdışı sayar. Yaklaşık 22 saniye sonra broker son vasiyet mesajını yayınlar; cihaz zaten çevrimdışı olduğu için bir şey değişmez. Cihaz geri gelince `online` gelir. Yeniden başlamada saat ve saklananlar kaybolduğu için kesintinin telemetrisi gelmez; `seq` düştüğü için sunucu logunda "Cihaz yeniden başlamış" yazar. Kesinti anında alarm sürüyorduysa o alarm panelde gri "Bitişi Bilinmiyor" olarak kapanır.

**UD-09 · Bilgisayarın Wi-Fi bağlantısının kesilmesi (demoda gösterilecek deneme)**
- Hedef: `device`.
- Adım: Bilgisayarın ESP32 ağıyla bağlantısını Windows'tan 60 saniye kesin, sonra yeniden bağlanın.
- Cihazda beklenen: Bağlantı LED'i söner ya da yanıp söner, durum LED'i çalışmaya devam eder. Saklama kuyruğu saniyede bir kayıt büyür. Bilgisayar yeniden bağlanınca sunucu adresi yeniden bulunur (adres değişmiş olabilir), MQTT bağlanır, saklama kuyruğu boşalır.
- Sunucuda beklenen: Kesinti sırasında sunucu cihazı çevrimdışı sayar. Bağlantıdan sonra kesintinin 60 saniyelik telemetrisi doğru zaman damgalarıyla gelir ve paneldeki grafikteki boşluk geriye dönük dolar. Cihaz yeniden çevrimiçi olur.

**UD-10 · Saat yok**
- Hedef: `device`.
- Adım: Sunucuyu `--urls` seçeneği olmadan, yani yalnızca `localhost` üzerinde dinleyecek biçimde başlatın. Böylece ESP32 8080 portuna ulaşamaz. Kartı açın.
- Cihazda beklenen: MQTT bağlanır. Mesajlarda `ts: 0`. Seri ekranda "saat alınmadı". Bağlantı kesilince telemetri saklanmaz (saklama kuyruğu 0 kalır).
- Sunucuda beklenen: Telemetri reddedilmez, sunucunun alış zamanıyla kaydedilir. Grafikler normal akar.

**UD-11 · Geçersiz komutlar**
- Hedef: `device`.
- Adım: Bilgisayardan `mosquitto_pub` ile `iot26/p02/esp32-01/cmd` konusuna gönderin. Windows PowerShell 5.1 çift tırnakları sildiği için içerikleri dosyaya yazıp `-f` seçeneğiyle gönderin:
  - bozuk JSON
  - `{"id":"t1","cmd":"reboot"}`
  - `{"id":"t2","cmd":"set_pwm","params":{"pwm":150}}`
  - `{"id":"t3","cmd":"set_pwm","params":{"pwm":"80"}}`
- Cihazda beklenen: Her biri sebebiyle reddedilir; PWM değişmez.

**UD-12 · Bugünkü donanımla karışık çalışma**
- Hedef: tasarımdaki `device_fan_acs712` (kaldırıldı; gerçek sensörlerle yapılan denemeler `device_real_sensors` ile yapılır). Gerçek fan ve gerçek akım; titreşim ve sıcaklık sahte. `CURRENT_SENSOR_POLARITY = -1`, çünkü bağlantı ters.
- Cihazda beklenen: Açılışta sıfır noktası 2300-2700 mV arasında. Fan %60'ta dönerken akım artı ve sıfırdan belirgin büyük.
- Sunucuda beklenen: Hiçbir telemetri reddedilmez. PWM değişince grafikteki akım değişir. Fan durdurulunca (PWM 0) akım 0 görünür, eksi değer görünmez.

**UD-13 · Uzun süre çalışma**
- Hedef: `device`.
- Adım: En az 30 dakika çalıştırın.
- Cihazda beklenen: Yeniden başlama yok (çalışma süresi kesintisiz artar). Boş bellek düşmeye devam etmez. Geç kalan uyanış sayısı ihmal edilebilir.
- Sunucuda beklenen: Paket kaybı uyarısı yok ya da çok az.

**UD-14 · Geçersiz sensör okuması (karar 5'e bağlı)**
- Hedef: `device`, `MOCK_SCENARIO_SENSOR_FAULT`.
- Beklenen: 30. ile 45. saniye arasında panelde sıcaklık için "Sensör Arızası" görünür, titreşim ve akım akmaya devam eder, sıcaklık çizgisi kesilir. LED 2 saniyede bir iki kez kısa yanar. 45. saniyeden sonra uyarı kalkar.

**UD-15 · Açılış sırası**
- Hedef: `device`.
- Adım A: Önce kartı açın, 2 dakika sonra bilgisayarı ESP32'nin ağına bağlayın.
- Adım B: Önce bilgisayar açık ve ağ kayıtlıyken kartı açın.
- Cihazda beklenen: İki durumda da bilgisayar bağlanınca en geç birkaç saniye içinde sunucu bulunur ve MQTT bağlanır. A durumunda, bağlantıdan önce saat alınmadığı için ilk 2 dakikanın telemetrisi saklanmaz; seri ekranda "saat yok, telemetri atıldı" sayacı görünür.
- Sunucuda beklenen: İki durumda da cihaz `online` olur. A durumunda bağlantı öncesine ait veri gelmez.

**UD-16 · Ağda başka bir cihaz varken sunucunun bulunması**
- Hedef: `device`.
- Adım: Bilgisayarı ağdan çıkarın. Önce bir telefonu ESP32'nin ağına bağlayın; telefon 192.168.4.2 adresini alır. Sonra bilgisayarı bağlayın; bilgisayar 192.168.4.3 adresini alır. `AP_MAX_CONNECTIONS` 2 olduğu için iki cihaz sığar.
- Cihazda beklenen: Seri ekranda "192.168.4.2:1883 kapalı", ardından "192.168.4.3:1883 açık". MQTT bağlanır.
- Sunucuda beklenen: Cihaz `online`.

**UD-17 · Bilgisayarın iki Wi-Fi bağdaştırıcısı**
- Hedef: `device`.
- Adım: Bilgisayarın iki bağdaştırıcısının da ESP32'nin ağına bağlanıp bağlanmadığına bakın (Windows ağ bağlantıları ekranı ya da `Get-NetConnectionProfile`). İkisi de bağlıysa bunlardan birinin bağlantısını kesin ve 60 saniye bekleyin.
- Cihazda beklenen: İki bağdaştırıcı bağlıysa seri ekranda iki adres görünür ve ikisinde de 1883 açıktır. Kullanılan adres ağdan çıkarsa arama diğer adresi bulur ve MQTT yeniden bağlanır.
- Not: Bu deneme bilgisayarın iki bağdaştırıcısının demo sırasında nasıl davranacağını önceden görmek içindir. Sonuç, demoda bağdaştırıcılardan birinin kapatılmasının gerekip gerekmediğine karar vermeyi sağlar.

**UD-18 · Bulunan adresin hatırlanması**
- Hedef: `device`.
- Adım: UD-01'den sonra kartın RST düğmesine basın.
- Cihazda beklenen: Açılışta seri ekranda "kalıcı ayardaki adres deneniyor: 192.168.4.2". Bilgisayar aynı adresi aldıysa bağlantı ilk denemede kurulur.


## 18. Uygulama aşamaları

**Durum:** Aşama 1-6 uygulandı. Aşama 6'daki ADS1115 kaynağı yazılmadı; yerine INA219 planlandı (karar 14).

Her aşamanın sonunda derleme `-Wall` ile uyarısız olmalı. Mevcut iki test hedefi de derlenmeye devam etmeli. Karta yükleme ve seri ekran denemesi ayrıca yapılır.

**Aşama 1 · İskelet ve bağlantı**
- İçerik:
  - `platformio.ini` içinde `[esp32_common]` düzenlemesi ve `env:device`.
  - `secrets.example.h` ve `.gitignore` eklemesi.
  - `device_config.h`, `texts.h`, `main.cpp`.
  - `network_link` (erişim noktası kipi), `broker_discovery`, `server_clock`, `http_date`, `topics`, `mqtt_link`.
  - `status_led` (yalnızca açılış hatası ve bağlantı gösterimi) ve durum satırı.
  - Sensör ve telemetri yok.
- Ön koşul: Bölüm 17.2'deki ön koşullar 1-4. Panel bu aşamada gerekmez.
- Kabul:
  - UD-01'in bağlantıyla ilgili kısmı: sunucu bulunur, saat alınır, cihaz sunucuda `online` görünür.
  - UD-15, UD-16, UD-18.
  - Elektrik çekilince sunucu cihazı çevrimdışı gösterir (UD-08).
  - Yanlış MQTT şifresi seri ekranda anlaşılır biçimde yazar.

**Aşama 2 · Sahte sensörler, örnekleme ve telemetri**
- İçerik: `sensor_types`, `sources`, `source_factory`, `mock_sources`, `mock_models`, `sampler_task`, `temperature_task`, `payloads` (telemetri), `DeviceApp` içinde telemetri gönderimi. Durum şimdilik hep `normal`.
- Kabul: UD-02 (grafikler akar, ret yok), UD-10. Seri ekranda bir telemetri JSON'u yazdırılır ve `ts` 13 haneli görünür.

**Aşama 3 · İzleme mantığı ve alarmlar**
- İçerik: `threshold_detector`, `calibration_math`, `device_state`, `calibration_runner`, alarm ve kalibrasyon mesajları, LED durum gösterimleri, bilgisayarda birim testleri (bölüm 17.1).
- Kabul: UD-01, UD-03, UD-04; birim testleri geçer (ya da derleyici yoksa bu açıkça yazılır).

**Aşama 4 · Komutlar, fan ve kalıcı ayarlar**
- İçerik: `command_rules`, komut kuyruğu ve işlenmesi, `fan_controller`, `settings_store`.
- Kabul: UD-05, UD-06, UD-11.

**Aşama 5 · Bağlantısız çalışma**
- İçerik: `alarm_outbox`, `publishedQueue`, `ring_buffer`, `telemetry_backlog`, bağlanınca gönderim sırası, `CLOCK_START_BOOT`.
- Kabul: UD-07, UD-09, UD-13, UD-17.

**Aşama 6 · Gerçek sensörler**
- İçerik: Parçalar geldikçe:
  - `AdcCurrentSource`: yazıldı.
  - `MpuVibrationSource`: yazıldı.
  - `Max31865TemperatureSource`: yazıldı.
  - `Ads1115CurrentSource`: yazılmadı; yerine INA219 planlandı (karar 14).
- Kabul: Her sensör için UD-12 benzeri bir deneme: telemetri reddedilmez, değerler fiziksel olarak anlamlıdır. UD-03 ve UD-04 gerçek sensörlerle yapılamaz; onların yerine fanı elle dengesizleştirmek ya da yük bindirmek gibi fiziksel denemeler o aşamada ayrıca tasarlanır.


## 19. Kararlar

### 19.1 Alınmış kararlar (20 Aralık 2026)

Bu kararlar kesinleşti.

**Ağı ESP32 kurar**
- Neden: Demo, Wi-Fi yönlendiricisi olmayan bir odada yapılacak.
- Karar: ESP32 erişim noktası kipinde çalışır, sunucunun çalıştığı bilgisayar ona bağlanır. ESP32 sunucunun adresini bağlı cihazlar arasında arayarak bulur (bölüm 12.1).
- Değerlendirilip seçilmeyen yol: Bilgisayarın ağı kurması (Windows "Mobil etkin nokta"). Bu özelliği her Wi-Fi bağdaştırıcısı desteklemiyor. Ayrıca Windows 10'da etkin nokta, paylaşılacak internet yokken açılmayabiliyor (doğrulanmadı) ve bağlı cihaz kalmayınca kendiliğinden kapanabiliyor.

**Saat sunucudan alınır**
- Neden: Demoda internet olmayacağı için NTP kullanılamaz.
- Karar: Saat, sunucunun `GET /api/health` yanıtındaki `Date` başlığından alınır (bölüm 12.2). Sunucu demoda ağa açık dinler. Bilgisayarın güvenlik duvarına 1883 ve 8080 portları için, yalnızca 192.168.4.0/24 alt ağına açık kurallar eklenir.
- Değerlendirilip seçilmeyen yol: Bilgisayarı NTP sunucusu yapmak (Windows Time hizmeti). Kayıt defteri değişikliği, hizmetin yeniden başlatılması ve UDP 123 kuralı gerektiriyor.

**Bağlantı yokken telemetri RAM'de saklanır**
- Neden: Kısa bir kopukluktan sonra grafikte boşluk kalmasın; demoda bağlantı kopup geri geldiğinde verinin geriye dönük dolduğu gösterilebilsin.
- Karar: Telemetri 600 kayda (10 dakika) kadar RAM'de saklanır ve bağlantı gelince saniyede en fazla 20 kayıtla gönderilir (bölüm 12.8). Yalnızca saat alındıktan sonraki ölçümler saklanır. Flash kullanılmaz. Bu karar, ilk sürümdeki karar 8'in ("bağlantı yokken telemetri atılır") yerine geçer.

**Chart.js sunucunun kendi dosyalarına alınır**
- Neden: Panel bu kütüphaneyi internetten (cdn.jsdelivr.net) indiriyordu. İnternet yokken yapılan denemede panelin tamamı çalışmadı: cihaz listesi, alarmlar ve düğmeler de.
- Karar: Sunucu tarafında yapıldı ve internetsiz denendi (bölüm 21).

### 19.2 Karar bekleyen konular

Her kararın önerilen seçeneği ilk sırada yazılıdır. Uygulama, proje ekibi aksini söylemedikçe önerilen seçenekle yapılır; ama aşama 1'den önce bu liste proje ekibine gösterilmelidir.

**Karar 1 · MQTT kütüphanesi**
- Önerilen: ESP-IDF'in kendi MQTT istemcisi (`mqtt_client.h`). Çekirdeğin içinde gelir. QoS 1 yayın yapabilir. Kendi görevinde çalıştığı için `loop`'u bekletmez. Espressif tarafından bakımı sürüyor. Gönderim, ayrı bir yayın görevinden `esp_mqtt_client_publish` ile yapılır (bölüm 12.3).
- **Karar (21 Aralık 2026):** Proje ekibi önerilen seçeneği kabul etti.
- Diğer seçenek, PubSubClient (şartnamenin önerdiği): yalnızca QoS 0 ile yayın yapabilir. Sözleşme alarm, durum ve kalibrasyon için QoS 1 istiyor; bu yüzden sözleşmeye uyulamaz. Ayrıca `loop()` içinde çağrılır ve bağlanma denemesi `loop`'u bekletir. Son sürümü 2.8 (2020).
- Diğer seçenek, AsyncMqttClient: QoS 1 destekler ama son sürümü 0.9.0 (2021) ve ayrı bir AsyncTCP kütüphanesine bağlı.
- Bedel: Şartnamenin "PubSubClient" önerisinden ayrılınır. Olay işleyicisi başka bir görevde çalıştığı için kuyruklar gerekir (bölüm 6.2).

**Karar 2 · Sensör kaynağının seçilmesi**
- Önerilen: Derleme bayrağıyla (bölüm 14.1). Gelmemiş sensörün kütüphanesi derlemeye girmez. Hangi verinin sahte olduğu hedef adından anlaşılır.
- Diğer seçenek: Çalışma anında bir ayar ya da seri komutla seçmek. Bütün kaynakların kodu her zaman derlenir.

**Karar 3 · Sahte senaryonun seçilmesi ve senaryo saati**
- Önerilen: Senaryo derleme hedefiyle seçilir. Senaryoyu yeniden başlatmak için RST'ye basılır. Senaryo saati ilk MQTT bağlantısında başlar; bağlantısız denemeler için açılışta başlayan seçenek de vardır.
- Diğer seçenek: Seri ekrandan tek tuşla senaryo değiştirmek. Proje ekibi bileşen testlerinde tuş ve menüyü kaldırmayı seçmişti; bu yüzden önerilmedi.

**Karar 4 · Kalibrasyonun saklanması**
- Önerilen: Kalibrasyon NVS'ye yazılır; açılışta geçerli bir kalibrasyon varsa yeniden kalibrasyon yapılmaz. Gerçek kullanımda her elektrik kesintisinden sonra 10 saniye korumasız kalınmaz.
- Diğer seçenek: Simülatör gibi her açılışta kalibre etmek. Daha basit ama her açılışta 10 saniye eşik denetimi yoktur.

**Karar 5 · Geçersiz sensör okuması**

Sözleşmede bir değerin "geçersiz" olduğunu söylemenin yolu yok: `vib_rms_g`, `current_ma` ve `temp_c` zorunlu ve sayı olmak zorunda.
- Önerilen:
  - Geçersiz okumada o sensörün son geçerli değeri gönderilir.
  - Telemetriye sunucunun yok saydığı fazladan bir alan eklenir: `"sensor_faults":["temperature"]`. İleride sunucu bu alanı okuyabilir.
  - Geçersiz değer eşik dedektörüne verilmez.
  - Açılıştan beri hiç geçerli değer yoksa telemetri gönderilmez ve seri ekrana yazılır.
  - Durum LED'i bu durumda kendine özgü bir gösterime geçer.
- Diğer seçenek: Geçersiz okuma süresince telemetri hiç gönderilmez. Bedeli: sunucu 10 saniye sonra cihazı çevrimdışı sayar; panel sensör arızasını bağlantı kopması gibi gösterir.
- Diğer seçenek: Sözleşme değiştirilir (örneğin değer `null` olabilir ya da ayrı bir arıza konusu eklenir). Bunun için sunucu da değişir; şartname "MQTT sözleşmesini değiştirme, gerekiyorsa önce sor" diyor.

- **Karar değişti (24 Aralık 2026):** Proje ekibi sözleşmenin değiştirilmesini seçti; önceki uygulama önerilen seçenekti. Sebep: kopan sensörün son değeri panelde sağlam bir ölçüm gibi görünüyordu ve açılışta başlamayan tek bir sensör bütün telemetriyi durduruyordu. Yeni davranış:
  - Geçersiz okunan sensörün değeri telemetriye yazılmaz, adı `sensor_faults` listesine eklenir.
  - Hiç başlamamış bir sensör telemetriyi durdurmaz. Üç sensör birden arızalıyken de telemetri gönderilir; böylece sunucu cihazı çevrimdışı saymaz.
  - Sunucu bu ölçümü boş saklar. Panel kırmızı "Sensör Arızası" uyarısı gösterir ve grafik çizgisini keser.
  - Geçersiz değer yine eşik dedektörüne verilmez. Süren alarm kapanmaz. Kopmadan önceki son ölçüm eşiğin üstündeyse cihaz "warning" durumunda kalmaz.
  - Sınırı: akım sensörünün OUT kablosu koparsa pin boşta kalır ve rastgele bir gerilim okur. Hesaplanan akım -100 ile 2000 mA dışındaysa arıza sayılır (bölüm 8.2). Pin tesadüfen sıfır noktasına yakın bir gerilim okursa, yaklaşık 2430 ile 2565 mV arası, cihaz kopmayı fark edemez.

**Karar 6 · Akımın işareti**
- Önerilen: `CURRENT_SENSOR_POLARITY` ayarı eklenir. Bağlantı düzeltilene kadar -1 yapılır, düzeltilince +1. Sıfır çevresi kuralı (±50 mA, 0 gönderilir) her durumda uygulanır.
- Diğer seçenek: Bağlantı şimdi düzeltilir. Proje ekibi bunu en sona bırakmıştı.

**Karar 7 · Bağlantı yokken alarm olayları**
- Önerilen: 16 olaylık RAM kuyruğunda tutulur, broker onayı gelince silinir (bölüm 12.6).
- Diğer seçenek: Bağlantı yokken oluşan alarm olayları atılır. Daha basit ama sunucuda bitişi gelmeyen açık alarmlar kalabilir.

**Karar 8 · Bağlantı yokken telemetri**
- Karar verildi: RAM'de saklanır (bölüm 19.1). Numara, diğer kararların numaraları değişmesin diye korundu.

**Karar 9 · Eşikte en küçük pay**

Gerçek sensörlerde 10 pencerenin standart sapması çok küçük çıkabilir. Bu durumda eşik ortalamaya çok yakın olur ve sık uyarı ya da alarm üretir. Simülatörde bu kural yok.
- Önerilen: `CALIBRATION_MINIMUM_MARGIN_VIBRATION_G` (uygulamada ortalamaya oranla verilen `CALIBRATION_MINIMUM_MARGIN_VIBRATION_RATIO`) ve `CALIBRATION_MINIMUM_MARGIN_CURRENT_MA` ayarları eklenir. Sahte hedeflerde 0 olur, böylece simülatörle aynı eşikler çıkar. Gerçek sensörlü hedeflerde değer aşama 6'daki ölçümlere göre belirlenir.
- Diğer seçenek: Kural eklenmez, simülatörle her zaman aynı kalınır.
- **Karar verildi (2026-12-21):** Önerilen seçenek. Değerler `device_config.h` dosyasında:
  - Titreşim payı ortalamanın %10'u (`CALIBRATION_MINIMUM_MARGIN_VIBRATION_RATIO`, 23 Aralık 2026'da değişti; önce 0'dı). Sebep: 21 ve 23 Aralık'taki iki uzun testte 30 dakikada 20'şer yanlış alarm çıktı. Üç uzun testin verisinde kalibrasyon 60 farklı anda başlatılıp hesaplandı; %10 payla hiçbirinde yanlış alarm çıkmadı. Kalibrasyonu 120 saniyeye uzatmak tek başına yetmedi. Sınırı: %70 ile %100 arasındaki titreşim farkı montaja bağlıdır; fark %10'a yakınsa anomali kaçabilir.
  - Akım payı, ESP32 ADC'siyle 50 mA. Fan kapalıyken akım okuması açılıştan sonra 30–47 mA kaydı. Bu kayma 3σ'yı (yaklaşık 18 mA) geçiyor. Pay, %70 (yaklaşık 158 mA) ile %100 (225–245 mA) arasındaki farktan küçük tutuldu. Sahte akım kaynağıyla pay 0 kalır.
  - Pay, sunucuya giden `calib` mesajındaki eşiğe de girer. Paneldeki eşik çizgisi cihazın kullandığı eşikle aynıdır.
  - Bu, simülatörden (şartnameden) bilerek ayrılan bir noktadır. Değer, uzun süreli testle (`endurance_test` hedefi) doğrulanacak.

**Karar 10 · Cihaz kimliği**
- Önerilen: `secrets.h` içinde elle verilir, örneğin `esp32-01`. Kimlik açık ve kısa olur, panelde okunur.
- Diğer seçenek: Kartın MAC adresinden türetilir, örneğin `esp32-a1b2c3`. Birden fazla kartta karışıklık olmaz ama kimlik okunması zordur.

**Karar 11 · LED'ler**
- Önerilen: Kart üstü LED (GPIO23) cihaz durumunu, harici LED (GPIO4) takılıysa bağlantı durumunu gösterir (bölüm 10). Harici LED'in takılı olup olmadığı proje ekibine sorulur; takılıysa `pins.h` dosyasına `PIN_LINK_LED = 4` eklenir.
- Diğer seçenek: Yalnızca kart üstü LED kullanılır ve bağlantı durumu seri ekranda izlenir.
- **Uygulamada:** Yalnız kart üstü LED kullanılıyor; harici LED kodda kapalı (`LINK_LED_INSTALLED` 0).

**Karar 12 · Açılışta fanın gücü**
- Önerilen: Kalıcı ayarlardaki son PWM, yoksa 60 (simülatörle aynı).
- Diğer seçenek: Fan açılışta durur ve yalnızca komutla çalışır. Bu durumda akım 0 olur ve kalibrasyon anlamsız kalır.

**Karar 13 · Tekrarlanan komutlar**

QoS 1 ile gelen bir komut, bağlantı sorunu olduğunda iki kez gelebilir. `set_pwm` ve `set_threshold` iki kez uygulanırsa sonuç değişmez. `calibrate` iki kez uygulanırsa kalibrasyon baştan başlar.
- Önerilen: Son 8 komut kimliği tutulur ve tekrar eden kimlik uygulanmaz.
- Diğer seçenek: Tekrar denetimi yapılmaz.

**Karar 14 · Akım ölçümünün kesin çözümü (24 Aralık 2026)**
- Sorun: ACS712'nin 30 A sürümüyle fanın 0,1-0,25 A'lik akımı ölçülüyor; 160 mA, çıkış geriliminde yalnız 10,6 mV fark eder. ESP32 ADC'si 2500 mV civarında doğru ölçtüğü aralığın sınırında çalışıyor. RST'den sonra akım okumasının yaklaşık 50 mA kaydığı görüldü (`UCTAN-UCA-DOGRULAMA.md`, bölüm 4).
- Reddedilen yol: Fan her durduğunda sıfır noktasını yeniden ölçmek. Sıfır noktası çalışırken değişirse ölçümde anlaşılmaz sıçramalar olur.
- Karar: Kesin çözüm INA219 modülüdür. Akımı kendisi ölçer ve I2C ile sayı olarak gönderir. Kodu henüz yazılmadı.
- O zamana kadar: Kart her açıldığında ya da RST'den sonra fan %60'ta 15 saniye döndürülür ve panelden yeniden kalibrasyon yapılır. Kod değişmez.


## 20. Doğrulanmamış bilgiler

Bu bilgiler tasarımda kullanıldı ama kaynağından ya da kartta doğrulanmadı. İlgili aşamada denetlenmeli:

- **Adafruit MAX31865 `readRTD` süresi:** Artık geçerli değil; kütüphane kullanılmadı. Kendi sürücümüzde bir okuma kartta yaklaşık 86 ms sürdü (23 Aralık 2026), bu yüzden ayrı sıcaklık görevi gereklidir.
- **ArduinoJson 7'nin 64 bitlik tam sayı ayarı:** `ARDUINOJSON_USE_LONG_LONG` değerinin varsayılan olarak açık olup olmadığı. Bayrak her durumda eklenir; aşama 2'de `ts` değeri gözle denetlenir.
- **ESP-IDF MQTT istemcisinin kendi kuyruğu:** Bu kuyruktaki mesajların belirli bir süreden (hatırlanan değer 30 saniye) sonra atıldığı bilgisi. Ayar dosyası (`mqtt_config.h`) çekirdekle birlikte gelen başlık dosyaları arasında bulunamadı. Bu tasarım istemcinin kuyruğuna güvenmez; alarm olayları kendi kuyruğumuzda (bölüm 12.6) tutulur.
- **MPU-6050 okuma süresi:** 100 kHz'te yaklaşık 0,85 ms. Hesaptır, ölçülmedi. Aşama 6'da `sampler_task` içindeki geç uyanış sayacıyla görülür.
- **`platformio.ini` içinde `-U` ile bayrak kaldırma:** Kullanılmadı; her hedef seçeneklerini kendisi yazıyor (bölüm 14.1).
- **ACS712 besleme gerilimi:** Doğrulandı: 5 V. Açılışta ölçülen sıfır noktası yaklaşık 2500 mV.
- **Windows'un ESP32 ağına kendiliğinden yeniden bağlanması:** ESP32 yeniden başlayıp ağı yeniden yayınlayınca bilgisayarın kendiliğinden bağlanacağı ve başka bir bilinen ağı tercih etmeyeceği varsayıldı. UD-08'de denenir.
- **Windows'un ağı "Ortak" sayması:** İnterneti olmayan yeni bir ağın "Ortak" sayılacağı varsayıldı. Güvenlik duvarı kuralları bütün profillerde geçerli olduğu için sonuç değişmez.
- **İki Wi-Fi bağdaştırıcısının davranışı:** Görüldü: ikisi aynı anda ESP32'ye bağlanabiliyor ve bağlantı birinden öbürüne geçebiliyor. 25 Aralık 2026'da bağdaştırıcılardan biri adres alamadı; olası sebep, diğerinin eski adresi tutmasıydı (doğrulanmadı). Demoda biri devre dışı bırakılır.
- **ESP32'nin DHCP sunucusunun aynı cihaza aynı adresi yeniden vermesi:** Beklenir ama varsayılmaz; tasarım adres değişse de çalışır. Kalıcı ayardaki adres yalnızca ilk deneme sırasını belirler.
- **`WiFiClient::connect(ip, port, timeout)`:** Süre sınırı alan bu biçimin Arduino çekirdeği 2.0.17'de var olduğu ve süre sınırını milisaniye olarak aldığı varsayıldı. Aşama 1'de derlenerek denetlenir; yoksa süre sınırı ESP-IDF soket işlevleriyle uygulanır.
- **`HTTPClient` ile `Date` başlığının okunması:** `collectHeaders` ile istenen başlığın `header("Date")` ile okunabildiği varsayıldı. Aşama 1'de seri ekrana yazılarak denetlenir.
- **ESP32 saatinin kayması:** 30 dakikada önemsiz olduğu varsayıldı. Durum satırındaki saat düzeltmesi değeriyle izlenir.

Kurulu çekirdekten ya da denemeyle doğrulanan bilgiler (20 Aralık 2026):
- `mqtt_client.h` başlık dosyası ve kullanılan alanlar; `esp_mqtt_client_set_uri` işlevi.
- `esp_wifi_ap_get_sta_list` ve `esp_netif_get_sta_list` işlevleri.
- `ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED` olayı ve olayla gelen `ip_event_ap_staipassigned_t` yapısının `ip` alanı.
- `loop` görevinin 1. çekirdekte çalıştığı.
- FreeRTOS saat aralığının 1 ms olduğu.
- Görev izleyicisinin (task watchdog) yalnızca 0. çekirdeğin boşta görevini denetlediği (`CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0`), süresinin 5 saniye olduğu.
- Sunucunun yanıtlarında `Date` başlığının bulunduğu (`Date: Sun, 20 Dec 2026 19:06:23 GMT`).
- `dotnet run ... -- --urls http://0.0.0.0:8080` seçeneğinin `launchSettings.json` ayarını ezdiği ve sunucunun bütün arayüzlerde dinlediği.
- Bilgisayarın güvenlik duvarında 1883 portu için kural olmadığı.


## 21. Sunucu tarafında yapılacak işler

Cihaz yazılımından bağımsız, sunucu deposunda yapılacak işler. Demodan önce bitmeli.

**Chart.js'in sunucuya alınması: YAPILDI (20 Aralık 2026)**
- Önceki durum: `index.html` grafik kütüphanesini `https://cdn.jsdelivr.net/npm/chart.js@4.4.1/dist/chart.umd.min.js` adresinden yüklüyordu. İnternet yokken yapılan denemede istek "ERR_NAME_NOT_RESOLVED" ile başarısız oldu ve `app.js` "Chart is not defined" hatasıyla durdu. Cihaz listesi, alarmlar ve düğmeler de çalışmadı.
- Yapılan: npm paketindeki `dist/chart.umd.js` dosyası (4.4.1, SHA-512 bütünlük özetiyle doğrulandı) ve `LICENSE.md` dosyası `wwwroot/lib/chart.js/` klasörüne kondu. `index.html` artık `lib/chart.js/chart.umd.js` dosyasını yüklüyor. Pakette `.min.js` adlı bir dosya yok; eski adresteki `.min.js` sürümünü jsdelivr kendisi üretiyordu.
- Denetim: Chrome yalnızca `localhost` çözülebilecek biçimde açıldı. Hiçbir istek başarısız olmadı, hata yok, 3 grafik oluştu, cihaz listesi ve alarmlar doldu.

**Sunucunun ağa açık dinlemesi (kod değişikliği gerekmez)**
- Bölüm 17.2'deki komutla yapılır: `dotnet run --project src/Iot26.Server -- --urls http://0.0.0.0:8080`. Depo kökündeki `baslat.bat` sunucuyu bu adresle açar.
- İsteğe bağlı kolaylık: `launchSettings.json` dosyasına ikinci bir profil eklenir (örneğin "Iot26.Server (ağa açık)") ve `dotnet run --launch-profile` ile seçilir. Varsayılan profil `localhost` olarak kalır; böylece sunucu, istenmedikçe başka ağlara açılmaz.

**Sunucu README'sinin güncellenmesi: YAPILDI (25 Aralık 2026)**
- Kök `README.md` bölüm 6 erişim noktası düzenine göre yeniden yazıldı: ESP32'nin ağına bağlanma, güvenlik duvarı kuralları, sunucunun ağa açık başlatılması.

**İlgili açık sunucu hataları:** Bölüm 2.4'teki iki hata, erişim noktası düzeninde daha sık görülür, çünkü ESP32 ya da bilgisayar ağdan ayrıldığında sunucu da broker'dan değil, cihazdan haber alamaz. Düzeltilip düzeltilmeyeceği `../review/13-ACIK-KONULAR.md` içindeki karara bağlıdır.
