# Cihaz yazılımı ve fan testi

Bu klasör IoT26proje02 cihaz yazılımının PlatformIO projesidir. Asıl uygulama `device_real_sensors` hedefidir; karta nasıl yükleneceği depo kökündeki `README.md` bölüm 6'da, tasarımı `CIHAZ-YAZILIMI-MIMARISI.md` belgesinde anlatılır.

Belgelerde adı geçen seri ekran kayıtları (`logs/` klasörü) depoya konmaz; yalnız ölçümü yapan bilgisayardadır.

Asıl uygulamanın yanında donanım parçalarını tek tek sınayan programlar var. Her biri `platformio.ini` içinde ayrı bir derleme hedefidir. Bu belgede ikisi anlatılır ya da anılır; sıcaklık testi `PT100-TESTI.md`, uzun test `UZUN-SURELI-TEST.md` belgesindedir:

- **`fan_current_test`:** fan modülü ve akım sensörü testi. Bu belge bu testi anlatır.
- **`mpu_test`:** MPU-6050 ivme sensörü testi. Bağlantısı ve adımları `MPU-TESTI.md` belgesindedir.

Yükleme (bölüm 2) ve log dosyası iki test için de aynıdır; yalnız komuttaki hedef adı değişir.

Fan testi iki parçayı birlikte sınar:

- **L9110 fan modülü:** ESP32 fanı PWM ile ileri ve geri sürer.
- **ACS712 30 A akım sensörü:** Fanın çektiği akım, sensörün OUT ucundan ESP32'nin kendi ADC'siyle okunur.

Test tuş beklemez. Kart açılınca kendiliğinden başlar, yaklaşık 20 saniye sürer ve sonucu seri ekrana yazar. Testi yeniden çalıştırmak için karttaki RST düğmesine basılır.

Eski Arduino taslağı `reference/bilesen_test.ino` dosyasındadır. Pinler, sabitler ve fan test sırası oradan alındı.

---

## 1. Bağlantı şeması

Güç bağlantıları yapıldı. Aşağıdaki şemada kalan veri hatları var: fanın iki giriş sinyali, akım sensörünün çıkışı ve ortak toprak.

```
   ESP32 4 röleli kart                         L9110 fan modülü
  +--------------------+                      +------------------+
  |             GPIO16 |----------------------| INA              |
  |             GPIO17 |----------------------| INB              |
  |                GND |-----------+----------| GND              |
  |                    |           |          | VCC  (güç, bağlı)|
  |             GPIO34 |------+    |          +------------------+
  +--------------------+      |    |
                              |    |           ACS712 30 A modülü
                              |    |          +------------------+
                              +----|----------| OUT              |
                                   +----------| GND              |
                                              | VCC  (5 V, bağlı)|
                                              +------------------+
```

Bağlanacak dört hat:

1. ESP32 **GPIO16** ile L9110 **INA**
2. ESP32 **GPIO17** ile L9110 **INB**
3. ESP32 **GPIO34** ile ACS712 **OUT**
4. ESP32 **GND**, L9110 **GND** ve ACS712 **GND** birbirine. Fan beslemesinin eksi ucu da bu noktaya bağlı olmalı.

Test, güç yolunun şöyle kurulduğunu varsayar:

```
  Fan beslemesi artı ucu ---- IP+ [ACS712] IP- ---- L9110 VCC
  Fan beslemesi eksi ucu ---------------------------- L9110 GND
  5 V ---------------------------------------------- ACS712 VCC
```

Sensör farklı bir yere bağlıysa test bunu akımın işaretinden anlar ve yazar (bkz. bölüm 4).

### Bağlamadan önce dikkat edilecekler

**Ortak toprak şart.** INA, INB ve OUT sinyallerinin gerilimi GND'ye göre ölçülür. ESP32'nin GND'si fan modülüne ve sensöre bağlı değilse fan rastgele davranır ve akım okuması anlamsız çıkar.

**GPIO34'e 3,3 V'tan yüksek gerilim gelmemeli.** ACS712 5 V ile beslendiğinde akım yokken OUT ucunda yaklaşık 2,5 V olur. Her 1 A akım bu gerilimi 66 mV değiştirir. OUT'un 3,3 V'u geçmesi için yaklaşık 12 A akım gerekir. Küçük bir fan bu kadar akım çekmez. ADC yine de bir ölçümde en büyük değeri (4095) okursa test bunu KALDI olarak yazar. Bu durumda OUT bağlantısını ayırıp gerilimi multimetreyle ölçün.

**Ölçüm, ESP32 ADC'sinin en az doğru bölgesinde yapılıyor.** Espressif, ESP32 ADC'si için 11 dB zayıflatmada doğru ölçüm aralığını yaklaşık 150-2450 mV olarak veriyor. ACS712'nin sıfır noktası olan 2500 mV bu aralığın tam üst sınırında. Bu yüzden okumada gürültü ve kayma beklenir. Testin 1. ve 2. adımı bunun büyüklüğünü ölçer. ADS1115 gelince ya da OUT ucuna gerilim bölücü takılınca bu sorun ortadan kalkar. Kodda bu konuda bir değişiklik yapılmadı; karar size ait.

**GPIO34'ün iç direnci yok.** Bu pin yalnız giriş olabilir ve içinde pull-up ya da pull-down direnci yoktur. OUT bağlı değilken pin boşta kalır ve rastgele değer okur. Test bu durumda sıfır noktası ya da gürültü denetiminde hata verir.

---

## 2. Yükleme

### Gerekenler

- VS Code ve PlatformIO eklentisi.
- USB-TTL dönüştürücünün sürücüsü. Dönüştürücünün üstündeki çipe göre CH340 ya da CP2102 sürücüsü kurulur.

### USB-TTL bağlantısı

- Dönüştürücünün **TX** ucu kartın **RX** ucuna.
- Dönüştürücünün **RX** ucu kartın **TX** ucuna.
- Dönüştürücünün **GND** ucu kartın **GND** ucuna.
- Kart klemensten besleniyorsa dönüştürücünün 5 V ucunu karta bağlamayın. İki besleme birbirine karşı çalışır.

### Yükleme adımları

1. Kartta **IO0** düğmesini basılı tutun.
2. **RST** düğmesine basıp bırakın.
3. **IO0** düğmesini bırakın. Kart artık yükleme bekliyor.
4. Bu klasörde `pio run -e fan_current_test -t upload` komutunu çalıştırın. MPU testi için `fan_current_test` yerine `mpu_test` yazın.
5. Yükleme bitince `pio device monitor` ile seri ekranı açın.
6. **RST** düğmesine basın. Kart normal açılır ve test başlar.

Seri ekran, gördüğü her satırı `logs` klasöründe bir dosyaya da yazar. Dosyanın adı `logs/device-monitor-YYMMDD-HHMMSS.log` biçimindedir ve seri ekran her açıldığında yeni bir dosya oluşur. Dosyadaki satırların başında da saat vardır. Seri ekranda kayan ya da geride kalan çıktıyı bu dosyadan okuyabilirsiniz. Test çıktısını paylaşmak için de bu dosyayı kullanın.

Yükleme hızı `platformio.ini` dosyasında 115200'dür. Bağlantı sağlamsa `upload_speed` 460800 ya da 921600 yapılarak yükleme hızlandırılabilir.

Proje, platformu ve derleyiciyi PlatformIO'nun ortak klasörüne değil `%USERPROFILE%\.platformio-iot26` klasörüne indirir. Böylece bilgisayardaki diğer ESP32 projelerinin kullandığı platform sürümü değişmez.

---

## 3. Testin adımları

Her adımın başında seri ekrana bir **"Gözle kontrol"** satırı çıkar. O satır çıkınca fana bakın; fanın dönüp dönmediğini ve yönünü yazılım ölçemez.

**Adım 1: Fan kapalı, sıfır noktası.** Fan durdurulur ve 2 saniye beklenir. Ham örnekler yazdırılır. 1000 örneğin ortalaması sensörün sıfır noktası olarak kaydedilir. Sonraki bütün akım değerleri bu noktaya göre hesaplanır.
Beklenen: Sıfır noktası 2300-2700 mV arasında, ham örneklerin standart sapması 30 mV'tan küçük.

**Adım 2: Fan kapalı, gürültü.** Fan kapalıyken 100 ms arayla 10 ölçüm yapılır. Fan kapalı olduğu için hepsinin 0 mA çıkması gerekir. Sıfırdan en büyük sapma, ölçümün gürültüsüdür. "Akım var" denmesi için aşılması gereken eşik bu sapmanın 2 katıdır ve en az 50 mA'dır.
Beklenen: En büyük sapma 50 mA'dan küçük.

**Adım 3: İleri %40, yumuşak kalkışla.** Fanın gücü 0'dan %40'a 5'er yüzde artırılır. Her artıştan sonra akım ölçülür ve "Kalkış sırasında akım" satırına yazılır.
Beklenen: Fan ileri yönde döner ve akım eşiği aşar. Küçük motorlar %40'ta kalkamayabilir. Bu yüzden burada akım yoksa sonuç yalnız UYARI olur.

**Adım 4: İleri %70.** Beklenen: Fan aynı yönde daha hızlı döner. Akım eşiği aşar ve işareti artıdır.

**Adım 5: İleri %100.** Beklenen: Fan en hızlı döner. Akım %70'teki akımdan küçük değildir.

**Adım 6: Dur.** Fan durdurulur ve 2 saniye beklenir. Beklenen: Akım eşiğin altına, yani sıfıra döner.

**Adım 7: Geri %70, yumuşak kalkışla.** Beklenen: Fan ters yönde döner ve akım eşiği aşar.

**Adım 8: Dur.** Beklenen: Akım yine sıfıra döner.

Testin sonunda bütün ölçümlerde ADC'nin 0'a ya da 4095'e dayanıp dayanmadığı denetlenir.

Test bittikten sonra fan kapalı kalır ve her saniye bir **"İzleme"** satırı yazılır. Bu satır, sensörün sıfır noktasının zamanla kayıp kaymadığını gösterir.

---

## 4. Çıktı nasıl okunur

### Ham örnek satırları

```
  Ham örnekler: 100 örnek, 100 µs arayla. Her değer "ADC sayısı/mV" biçimindedir.
    000: 3102/2497 3099/2495 3105/2499 ...
    010: 3101/2496 ...
```

- Satır başındaki sayı, o satırdaki ilk örneğin sıra numarasıdır.
- Eğik çizginin solundaki sayı ADC'nin kendi okumasıdır (0-4095). Üzerinde hiçbir düzeltme yoktur.
- Sağındaki sayı aynı pinin milivolt cinsinden okumasıdır. Bu değeri `analogReadMilliVolts` verir ve çip üretilirken yazılan ayar değerleriyle düzeltilmiştir. İki değer art arda yapılan iki ayrı okumadır.
- Her satırda 10 örnek vardır. İstenen aralık 100 µs'dir, ama her örnekte iki ayrı ADC okuması yapıldığı için örnekler gerçekte yaklaşık 350 µs arayla alınır (satırın altındaki "Örnekleme" satırı gerçek süreyi gösterir). Bu aralıkla PWM'in şekli satırlarda görülemez. PWM'in açık ve kapalı kısmını `pwm_sampling_test` deneyinin faz taraması gösterir.

Sensör fan modülünün besleme hattında olduğu için L9110 besleme akımını yalnız PWM'in açık olduğu sürede çeker: açık kısımda yaklaşık 225 mA, kapalı kısımda sıfır. Bu, 22 Aralık 2026'da `pwm_sampling_test` deneyinin faz taramasıyla ölçüldü. Açık kısmın genişliği fan %40'ta 400 µs, %70'te 700 µs çıktı, yani doluluk oranıyla aynı. Ham satırlarda bu, örnekler arası dağılmanın fan %40 ve %70'te büyümesi, %100'de küçülmesi olarak görünür.

### Ham satırların altındaki özet

- **Örnekleme:** İlk örnekten son örneğe geçen süre ve art arda iki örnek arasındaki en uzun süre. En uzun süre 100 µs'ten çok büyükse ESP32 bu hızda okuyamamıştır. Bu durumda ham satırların zaman ekseni bozulur.
- **Ham blok özeti:** ADC sayısının ve gerilimin en küçük ve en büyük değeri, ortalama gerilim ve standart sapma.
- **En büyük ve en küçük gerilimin farkı:** Fan çalışırken bu fark PWM'in açılıp kapanmasından gelir. Fan kapalıyken bu fark yalnız gürültüdür.

### Ortalama satırı

```
  Ortalama (1000 örnek, 50 µs arayla): 2510.4 mV, en küçük 2470 mV, en büyük 2561 mV, akım +201 mA.
```

1000 örnek 50 ms sürer ve 50 PWM periyodunu kapsar. Akım bu ortalamadan hesaplanır: `(ortalama - sıfır noktası) / 66 mV × 1000`.

### Denetim satırları

Her denetim şu üç sonuçtan birini verir:

- **[GEÇTİ]:** Ölçüm beklenen aralıkta.
- **[UYARI]:** Beklenmeyen bir durum var ama test devam eder. Örnek: fan %40'ta kalkmadı.
- **[KALDI]:** Bağlantı ya da parça sorunu var. Satırın sonunda neyin kontrol edileceği yazar.

En sondaki **SONUÇ** bölümü bütün denetimleri tekrar listeler ve sayar. Altındaki "Gözle doğrulanacaklar" maddelerini fana bakarak siz onaylarsınız.

### Akımın işareti

Fan ileri ve geri yönde dönerken akım eşiği aşarsa test şu iki nottan birini yazar:

- **İşaret aynı:** Akım iki yönde de aynı yöne akıyor. Sensör fan modülünün besleme hattında. Bölüm 1'deki bağlantı budur.
- **İşaret değişti:** Sensör L9110 çıkışı ile motor arasında.

İleri yönde akım eksi çıkarsa sensörün IP+ ve IP- uçları ters bağlıdır. Bu durumda akımın büyüklüğü yine doğru ölçülür; yalnız işareti terstir.

---

## 5. Sık karşılaşılan sorunlar

**Yüklemede "Failed to connect to ESP32".** Kart yükleme kipine girmemiştir. Bölüm 2'deki IO0 ve RST sırasını tekrarlayın. TX ve RX uçlarının çapraz bağlandığını kontrol edin.

**Seri ekranda "Brownout detector was triggered" ve kart yeniden başlıyor.** Fan kalkarken besleme gerilimi düşüyor. Fanı ESP32'den ayrı bir beslemeden çalıştırın ya da beslemenin akım kapasitesini artırın. Yumuşak kalkış bu sorunu azaltmak için var.

**Sıfır noktası 2300-2700 mV dışında.** ACS712'nin VCC ucunda 5 V olduğunu, GND'sinin ESP32 GND'sine bağlı olduğunu ve OUT ucunun GPIO34'e gittiğini kontrol edin. 0'a yakın bir değer OUT'un bağlı olmadığını gösterir.

**Fan dönüyor ama akım eşiği aşmıyor.** Sensör fanın akım yolunda değildir. Fan beslemesinin sensörün IP+ ve IP- uçlarından geçtiğini kontrol edin.

**Fan dönmüyor.** INA (GPIO16) ve INB (GPIO17) hatlarını, ortak GND'yi ve fan modülünün beslemesini kontrol edin.

**Akım eksi çıkıyor.** ACS712'nin IP+ ve IP- uçları ters bağlıdır. Bölüm 4'e bakın.

**Gürültü 50 mA'dan büyük.** ESP32 ADC'si bu gerilimde gürültülüdür (bölüm 1). Kabloları kısaltın, ACS712'nin GND'sini doğrudan ESP32 GND'sine bağlayın. Gürültü yine yüksekse ADS1115 gelene kadar bu durum kabul edilir; test eşiği gürültüye göre kendisi yükseltir.

---

## 6. Dosyalar

**Ayarlar:**
- `platformio.ini`: derleme ayarları ve iki derleme hedefi.
- `include/pins.h`: bütün pinler.
- `include/config.h`: iki testin bütün sayısal ayarları (örnek sayıları, bekleme süreleri, eşikler).

**İki testin ortak birimleri (`src/`):**
- `src/fan.cpp`: `fan`, `fanStop`, `fanSoftStart`.
- `src/current_sensor.cpp`: ADC okuma, ham blok, ortalama, akım hesabı.
- `src/relays.cpp`: röleleri kapatır.
- `src/i2c_util.cpp`: I2C hattını açma, tarama, yeniden açma.
- `src/mpu6050_raw.cpp`: MPU-6050 register okuma ve yazma, ham değerden birime çevirme.
- `src/vibration.cpp`: MPU-6050'den titreşim ölçümü.
- `src/check_report.cpp`: denetim sonuçlarını kaydeder ve "SONUÇ" bölümünü yazar.
- `src/common_texts.h`: iki testin ortak metinleri.
- `src/log.cpp`: `logLine`, seri ekrana satır yazan işlev.
- `src/timing.h`: `waitUntilMicros`, örnekleri eşit aralıkla almak için bekleme.

**Fan testi (`src/apps/fan_current_test/`):**
- `main.cpp`: açılışta röleleri ve fanı kapatır, testi çalıştırır, sonra izleme satırlarını yazar.
- `validation_test.cpp`: testin adımları ve denetimleri.
- `texts.h`: bu testin metinleri.

**MPU testi (`src/apps/mpu_test/`):**
- `main.cpp`, `mpu_validation_test.cpp`, `texts.h`. Ayrıntı `MPU-TESTI.md` belgesinde.

**Sıcaklık testi (`src/apps/pt100_test/`):**
- `main.cpp`, `pt100_validation_test.cpp`, `texts.h`; sürücü `src/max31865.*`. Ayrıntı `PT100-TESTI.md` belgesinde.

**Sıcaklık teşhis testi (`src/apps/pt100_noise_test/`):**
- `main.cpp`, `noise_test.cpp`, `texts.h`. Ayrıntı `PT100-TESTI.md` belgesinde.

**Bilgisayarda çalışan testler (`test/`):**
- `test_device_logic/`: `lib/` klasöründeki hesap ve kuralların birim testleri.
- `test_device_app/`: asıl uygulamanın ana döngüsü ve sensör kaynakları, sahte donanımla. Sensörün açılışta takılı olmaması, çalışırken kopması, gücünün kesilip gelmesi gibi durumları kart olmadan dener. Sahte donanım `fake_device.cpp` dosyasındadır.
- Çalıştırma: `pio test -e native -e native_app`. Bilgisayarda `g++` gerekir (`C:\msys64\ucrt64\bin` PATH'te olmalı).

**Diğer:**
- `lib/signal_math/`: Arduino'ya bağlı olmayan hesaplar (ortalama, standart sapma, gerilimden akıma çevirme).
- `scripts/tempfile_encoding.py`: proje yolundaki Türkçe harf yüzünden gereken bağlayıcı düzeltmesi.
- `reference/bilesen_test.ino`: eski Arduino taslağı, yalnız başvuru için.

## 7. Bu sürümde olmayanlar

ADS1115, LED testi ve seri menü bu sürümde yok. Parçalar geldikçe eklenecek.
