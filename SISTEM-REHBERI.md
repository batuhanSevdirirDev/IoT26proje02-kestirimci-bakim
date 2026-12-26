# Sistem Rehberi

Bu belge IoT26proje02'yi kod okumadan tanımak isteyenler için yazıldı. Sistemin ne yaptığını, parçaların nasıl bağlandığını, bir ölçümün panele nasıl ulaştığını, alarm kararının nasıl verildiğini, panelin nasıl kullanıldığını ve bir şey bozulduğunda ne olduğunu anlatır.

Kodun ayrıntısı için son bölümdeki belgelere bakın. Dosya adları yalnız ileri okumak isteyenler içindir.

---

## 1. Sistem ne yapıyor

Bir DC fanın üç özelliği her saniye ölçülür: titreşimi, çektiği akım ve sıcaklığı. ESP32 kartı önce fanın normal çalışmasını 10 saniye ölçer ve her ölçüm için bir eşik hesaplar. Sonra her yeni ölçümü bu eşikle karşılaştırır. Art arda 3 ölçüm eşiği aşarsa alarm başlatır ve kartın üstündeki LED'i yakar.

Ölçümler ve alarmlar Wi-Fi üzerinden bilgisayara gider. Bilgisayardaki sunucu bunları veritabanına yazar ve web panelinde gösterir. Panelden karta komut da gönderilebilir: yeniden kalibrasyon, fan hızı ve sıcaklık eşiği.

```
 Sensörler ve fan ---> ESP32 ---(Wi-Fi, MQTT)---> Mosquitto ---> Sunucu ---> Veritabanı
                         ^                                         |
                         |                                         v
                         +--------------(komutlar)------------- Web paneli
```

**Alarm kararı kartta verilir.** Bilgisayar kapansa ya da Wi-Fi kopsa da kart ölçmeye, karar vermeye ve LED'le uyarmaya devam eder.

**Sistem neyi yapmaz:** "Fan 3 gün sonra bozulacak" gibi bir süre tahmini yapmaz. Normal çalışmadan sapmayı bulur. Buna durum izleme ve anomali tespiti denir; kestirimci bakımın ilk basamağıdır.

---

## 2. Parçalar

**Donanım:**
- **ESP32 kartı (4 röleli, ESP32-WROOM-32E):** Ölçer, karar verir, Wi-Fi ağı kurar. Röleler kullanılmıyor.
- **MPU-6500 ivme sensörü:** Titreşimi ölçer. Modül MPU-6050 diye satıldı; içindeki çip MPU-6500 çıktı ve yazılım buna göre ayarlanıyor.
- **ACS712 akım sensörü (30 A):** Fanın çektiği akımı ölçer. Çıkışı ESP32'nin kendi ADC'siyle okunur.
- **MAX31865 modülü ve PT100 probu:** Sıcaklığı ölçer. PT100 motorun gövdesine sabitlenir.
- **L9110 fan modülü:** ESP32'nin sinyaliyle fanı sürer.
- **Fan adaptörü ve USB-TTL dönüştürücü:** Fan ayrı bir adaptörden, kart USB-TTL dönüştürücüden beslenir. Dönüştürücü karta yazılım yüklemek ve seri ekranı izlemek için de kullanılır.

**Yazılım:**
- **Cihaz yazılımı** (`firmware/`): ESP32'de çalışır. PlatformIO ile derlenir.
- **Mosquitto:** MQTT mesajlarını cihazla sunucu arasında taşıyan program (broker). Bilgisayarda çalışır.
- **Sunucu** (`src/Iot26.Server/`): .NET 10 ile yazıldı. Mesajları denetler, SQLite veritabanına yazar, paneli sunar.
- **Web paneli:** Sunucunun içinde gelir; tarayıcıda açılır. İnternet gerektirmez.
- **Simülatör** (`src/Iot26.Simulator/`): Kart olmadan denemek için kartın gönderdiği mesajların aynısını üretir.

---

## 3. Bağlantılar

Ayrıntılı şema ve gerekçeleri `firmware/README.md` bölüm 1'dedir. Özeti:

```
 MPU-6500       VCC 3V3   GND   SDA GPIO21   SCL GPIO22
 MAX31865       VIN 3V3   GND   CLK GPIO18   SDO GPIO19   SDI GPIO13   CS GPIO5
 ACS712         VCC 5V    GND   OUT GPIO34
 L9110          INA GPIO16   INB GPIO17
 Kart üstü LED  GPIO23
```

**Güç yolu:**

```
 Fan adaptörü (+) ----[ ACS712 ]---- L9110 ---- fan
 Fan adaptörü (-) ---- L9110 GND ---- breadboard'daki ortak nokta ---- ESP32 GND
```

Bilinmesi gereken üç kural:
- **GND ortak olmalı.** ESP32'nin, fan modülünün ve fan adaptörünün GND'si bir noktada birleşir. Yoksa fan rastgele davranır ve akım okuması anlamsız olur.
- **Sensör modüllerinin GND'si doğrudan ESP32'ye gider.** Fanın akımı bir sensörün GND kablosundan geçerse ölçüm bozulur. Projede bu yüzden fan dönerken sıcaklık okumalarının dörtte biri bozuluyordu; kablolar ayrılınca düzeldi.
- **Akım sensörünün uçları ters bağlı.** Akım eksi ölçülür, yazılım işaretini çevirir. Kabloyu düzeltmek gerekmez.

---

## 4. Bir ölçümün yolu

1. **Örnek alma:** Kart her 2 milisaniyede bir ivme ve akım örneği alır. Sıcaklık saniyede bir okunur.
2. **Bir saniyelik değer:** 500 örnek, yani bir saniye dolunca titreşim (g) ve akım (mA) hesaplanır.
3. **Karar:** Kart üç değeri eşikleriyle karşılaştırır ve cihazın durumunu belirler.
4. **Gönderme:** Değerler MQTT ile Mosquitto'ya gider. Bağlantı yoksa kartın belleğinde saklanır.
5. **Kayıt:** Sunucu mesajı denetler ve veritabanına yazar.
6. **Gösterim:** Sunucu yeni ölçümü açık paneldeki grafiğe anında iletir.

**Değerler nasıl hesaplanıyor:**
- **Titreşim:** Üç eksendeki ivmenin ortalamadan sapması (standart sapma) birleştirilir. Ortalama çıkarıldığı için yerçekimi ve sensörün hangi yöne baktığı sonucu etkilemez.
- **Akım:** Sensörün çıkış gerilimi, açılışta fan dururken ölçülen sıfır noktasıyla karşılaştırılır. Her 1 A, 66 mV fark eder. Fan PWM ile sürüldüğü için akım darbeler hâlinde akar; PWM frekansı bu yüzden 1050 Hz seçildi ve ortalama doğru çıkar.
- **Sıcaklık:** PT100'ün direnci sıcaklıkla artar. MAX31865 bu direnci ölçer, yazılım standart formülle dereceye çevirir.

**Cihazın dört durumu:**
- **Kalibrasyon:** Kart normal çalışmayı ölçüyor.
- **Normal:** Değerler eşiğin altında.
- **Uyarı:** Son ölçüm eşiği aştı, ama henüz art arda 3 olmadı.
- **Alarm:** En az bir ölçümde art arda 3 aşım oldu.

---

## 5. Alarm kararı

### Kalibrasyon

Fan istenen hıza çıkıp oturduktan sonra 10 saniye ölçülür. Titreşim ve akım için ortalama ve standart sapma (σ) hesaplanır.

**Eşik = ortalama + 3σ.** On saniyede σ çok küçük çıkabilir; o zaman eşik ortalamaya fazla yaklaşır ve yanlış alarm verir. Bu yüzden en az bir pay bırakılır:
- **Titreşimde:** ortalamanın %10'u.
- **Akımda:** 50 mA.

Sıcaklık kalibre edilmez. Eşiği panelden girilir; başta 50 °C'dir.

Kalibrasyon kartın kalıcı belleğine yazılır. Kart yeniden açılınca tekrar kalibre etmez, kayıtlı eşikleri kullanır. Panelden **Kalibre Et** ile istendiği zaman yenilenir.

**Gerçek örnek (24 Aralık 2026, fan %60):**
- Titreşimin ortalaması 0,2122 g, eşiği 0,2334 g.
- Akımın ortalaması 128,4 mA, eşiği 178,4 mA.

İki eşiği de en az pay belirledi, çünkü 10 saniyede ölçülen σ küçüktü.

### Art arda 3 ölçüm kuralı

- Art arda 3 ölçüm eşiğin üstündeyse alarm **başlar**.
- Alarm sürerken art arda 3 ölçüm eşiğin üstünde değilse alarm **biter**.
- Titreşim, akım ve sıcaklığın sayaçları ayrıdır.

Örnek: eşik 10, gelen değerler `12, 13, 9, 12, 12, 12, 8, 8, 8`. İlk iki aşımdan sonra 9 geldiği için sayaç sıfırlanır. Alarm altıncı değerde başlar, dokuzuncu değerde biter.

Bu kural tek bir gürültülü ölçümün alarm başlatmasını önler. Bedeli, alarmın yaklaşık 3 saniye geç başlamasıdır.

### Denemelerde görülen

- Normal çalışmada 4 dakika 42 saniye boyunca yanlış alarm çıkmadı.
- Fan %100'e çıkarılınca titreşim ve akım alarmları 3 saniyede başladı, fan %60'a dönünce 3-4 saniyede bitti.
- Kanatlardan birine bant sarılınca titreşim yaklaşık 3,8 kat arttı.

**Fan hızı değişince yeniden kalibre edin.** Eşikler kalibrasyon sırasındaki hıza göre hesaplanır. Hız değişirse akım değişir ve alarm çıkabilir.

---

## 6. Paneli kullanmak

Panel adresi: `http://localhost:8080/?device=esp32-01`

**Üst kısım:**
- **Proje adı:** Tıklanınca eMuderris sitesindeki proje sayfası yeni sekmede açılır (internet gerekir).
- **Cihaz:** Birden fazla cihaz varsa buradan seçilir. Gerçek kart `esp32-01`, simülatör `esp32-sim` gibi adlarla görünür.
- **Durum rozeti:** Normal, Uyarı, Alarm, Kalibrasyon, Çevrimdışı, Sensör Arızası ya da Veri Yok.
- **MQTT ve Canlı göstergeleri:** Yeşilse sunucu Mosquitto'ya, tarayıcı da sunucunun canlı akışına bağlıdır.

**Uyarı şeritleri:**
- **Kırmızı "Sensör Arızası":** Bir sensör ölçüm vermiyor; hangisi olduğu yazar. O sensörün grafiği kesilir, diğerleri akmaya devam eder.
- **Gri "Cihaz Çevrimdışı":** Karttan 10 saniyedir ölçüm gelmiyor. Son ölçümün ne zaman geldiği yazar.

**Grafikler:** Titreşim, akım ve sıcaklık. Kırmızı kesikli çizgi eşiktir. Ölçüm gelmeyen sürede çizgi kesilir.

**Zaman aralığı:**
- **Canlı:** Son 5 dakika, yeni ölçümler geldikçe ilerler.
- **1 Saat, 6 Saat, 24 Saat, 7 Gün:** Geçmiş kayıtlar. Uzun aralıkta her nokta birkaç ölçümün ortalamasıdır; açık renkli alan o sürenin en düşük ve en yüksek değerini gösterir, böylece kısa bir sıçrama kaybolmaz.
- **Başlangıç, Bitiş ve Göster:** İstenen aralık.
- **Önceki, Sonraki:** Aynı uzunlukta bir önceki ya da sonraki aralık.
- **Grafiğe tıklamak** o ana yakınlaşır; **Uzaklaş** aralığı genişletir.

Telemetri 7 gün saklanır; daha eskisi silinir. Alarmlar silinmez.

**Kontroller:**
- **Kalibre Et:** Kart 10 saniye normal çalışmayı ölçer ve eşikleri yeniden hesaplar. Süren alarmlar kapatılır.
- **Motor Hızı (PWM):** Kaydırıcı bırakılınca karta gönderilir. Fan yumuşak kalkışla yeni hıza geçer.
- **Sıcaklık Eşiği:** 20 ile 100 °C arası bir değer yazıp **Uygula**.

Komut gönderilince sağ altta kısa bir bildirim çıkar. Sunucu Mosquitto'ya bağlı değilse komut gönderilemez ve bildirim bunu söyler. Kart çevrimdışıyken gönderilen komut saklanmaz ve karta ulaşmaz; kart geri gelince komutu yeniden gönderin.

**Alarmlar:**
- **Aktif Alarmlar:** Şu an süren alarmlar.
- **Son Alarmlar tablosu:** Tür, başlangıç, bitiş, süre ve tepe değer. Başlangıç saatine tıklanınca grafik o alarmın çevresini gösterir.
- **Sürüyor:** Alarm devam ediyor.
- **Bitişi Bilinmiyor (gri):** Kart, alarm sürerken yeniden başladı ve alarmın bittiğini bildiremedi. Sunucu bunu anlayıp kaydı kapattı; gerçek bitiş zamanı bilinmediği için süre çizgiyle gösterilir.

**Kartın LED'i:**
- **Sönük:** Normal.
- **Yavaş yanıp sönme:** Kalibrasyon.
- **Hızlı yanıp sönme:** Uyarı.
- **Sürekli yanık:** Alarm.
- **2 saniyede bir iki kısa yanma:** Sensör arızası.
- **Çok hızlı yanıp sönme:** Kart başlayamadı. Genellikle `secrets.h` dosyasında eksik bir değer vardır; sebebi seri ekrana yazılır.

---

## 7. Sistemi çalıştırmak

### İlk kurulum (bir kez)

Adımların ayrıntısı depo kökündeki `README.md` dosyasındadır:
1. .NET 10 SDK ve Mosquitto kurulur. Windows'un Mosquitto servisi durdurulur (README, bölüm 4).
2. `.env.example` dosyası `.env` adıyla kopyalanır ve iki şifre yazılır. Mosquitto'nun şifre dosyası `scripts/make_passwd.ps1` ile üretilir (README, bölüm 2).
3. Sunucunun şifresi `dotnet user-secrets` ile kaydedilir (README, bölüm 4).
4. Windows Güvenlik Duvarı'nda 1883 ve 8080 portlarına ESP32'nin ağından izin verilir (`firmware/UCTAN-UCA-DOGRULAMA.md`, bölüm 1).
5. Kart için `firmware/include/secrets.example.h` dosyası `secrets.h` adıyla kopyalanır; Wi-Fi ve MQTT şifreleri yazılır.

Şifre dosyaları (`.env`, `secrets.h`, `passwd`) GitHub'a gönderilmez; herkes kendi bilgisayarında oluşturur.

### Her seferinde

1. Depo kökündeki **`baslat.bat`** dosyasına çift tıklayın. Mosquitto ve sunucu ayrı pencerelerde açılır, sunucu hazır olunca panel tarayıcıda açılır. Kapatmak için o iki pencereyi kapatın.
2. Kartı açın. Kart `IoT26-esp32-01` adlı bir Wi-Fi ağı kurar.
3. Bilgisayarı bu ağa bağlayın. Ağda internet yoktur; panel internetsiz çalışır.
4. Kart sunucuyu kendisi bulur, saatini sunucudan alır ve birkaç saniye içinde panelde görünür.

Kart sunucunun adresini bilmek zorunda değildir: kendi ağına bağlanan cihazların 1883 portunu dener ve Mosquitto'yu bulduğu adrese bağlanır.

### Karta yazılım yüklemek

1. Kartta **IO0** düğmesini basılı tutun, **RST** düğmesine basıp bırakın, sonra IO0'ı bırakın.
2. `firmware` klasöründe: `pio run -e device_real_sensors -t upload`
3. Seri ekran için: `pio device monitor`, ardından **RST**.

Ayrıntı ve sorunlar `firmware/README.md` bölüm 3'tedir.

### Kart olmadan denemek

Sunucu açıkken simülatör kartın yerine geçer:

```
dotnet run --project src/Iot26.Simulator -- --device esp32-sim --scenario imbalance --pass <esp32 şifresi>
```

Senaryolar: `normal`, `imbalance` (titreşim alarmı), `overload` (akım ve sıcaklık alarmı), `dropout` (cihaz susar), `sensor-fault` (sensör arızası). Ayrıntı README bölüm 5'te.

---

## 8. Bir şey bozulursa ne olur

**Wi-Fi ya da sunucu bağlantısı koparsa:**
- Kart ölçmeye, karar vermeye ve LED'le uyarmaya devam eder.
- Ölçümler kartın belleğinde 10 dakikaya kadar (600 kayıt) saklanır. Bağlantı gelince saniyede 20 kayıtla gönderilir; grafikteki boşluk doğru zamanlarla dolar.
- Alarmlar ayrı bir kuyrukta saklanır ve ancak teslim edildiği doğrulanınca silinir.
- Denemede bağlantı 24 saniye kesildi: saklanan 21 ölçüm sonradan geldi, kopma anındaki 4 ölçüm kayboldu.

**Bir sensör koparsa:**
- Panelde kırmızı "Sensör Arızası" çıkar, LED iki kısa yanmaya geçer.
- O sensörün eski değeri gösterilmez; diğer sensörlerin ölçümleri ve alarmları çalışmaya devam eder.
- Titreşim ve sıcaklık sensörünün kablosu çıkınca arıza yaklaşık 1 saniyede görünür. Kablo geri takılınca ölçüm, kart yeniden başlatılmadan geri gelir (ikisi de kartta denendi).
- Akım sensörü analog olduğu için yalnız olanaksız değerlerden anlaşılır: 2000 mA'in üstü ya da -100 mA'in altı.

**Kart yeniden başlarsa (RST ya da elektrik kesintisi):**
- Kalibrasyon, fan hızı ve sıcaklık eşiği kalıcı bellekte durduğu için kaybolmaz.
- Kartın belleğinde bekleyen ölçümler kaybolur.
- Süren bir alarm varsa panelde gri "Bitişi Bilinmiyor" olarak kapanır.
- Denemede kart 9,2 saniyede geri geldi.

**Sunucu kapanırsa:** Kart ölçmeye ve saklamaya devam eder. Sunucu açılınca kart yeniden bağlanır.

---

## 9. Sık karşılaşılan sorunlar

**Panelde "Çevrimdışı" yazıyor, kart açık.**
- Bilgisayarın `IoT26-esp32-01` ağına bağlı olduğunu kontrol edin. Windows internetli başka bir ağa geçmiş olabilir.
- Bilgisayarda iki Wi-Fi kartı varsa ikisi birden ESP32'ye bağlanabilir ve biri adres alamayabilir. Birini **Denetim Masası > Ağ Bağlantıları** ekranından devre dışı bırakın ve ağa yeniden bağlanın.
- Güvenlik duvarı kurallarının eklendiğini kontrol edin (bölüm 7).

**Grafik boş.** Son 5 dakikada ölçüm gelmemiştir. Eski kayıtlar için **1 Saat** gibi bir aralık seçin.

**Komut karta ulaşmıyor.** Üst kısımdaki MQTT göstergesi kırmızıysa Mosquitto kapalıdır; `baslat.bat` ile yeniden açın. Doğru cihazın seçili olduğunu ve kartın çevrimiçi olduğunu kontrol edin; simülatör seçiliyken gönderilen komut karta gitmez.

**Fan hızını değiştirdim, akım alarmı başladı.** Eşik eski hıza göre hesaplandı. **Kalibre Et**'e basın.

**`baslat.bat` "zaten açık" diyor.** Mosquitto ya da sunucu önceki açılıştan beri açık; yeniden açılmaz ve panel yine açılır. Sorun sürerse 1883 ya da 8080 portunu başka bir program kullanıyor olabilir: açık pencereleri kapatıp yeniden deneyin.

---

## 10. Bilinen sınırlar

- **Akım ölçümü:** 30 A'lik sensörle 0,1-0,25 A ölçülüyor ve ESP32'nin ADC'si doğru ölçtüğü aralığın sınırında çalışıyor. Denemede kart yeniden başladıktan sonra akım okuması yaklaşık 50 mA kaydı. Fan dururken -100 ile +50 mA arası 0 gösterilir.
- **Yalnız üst eşik denetleniyor:** Fan durursa ya da akım düşerse alarm çıkmaz.
- **Kalibrasyon fanın o anki hızı için geçerli:** Hız değişince yeniden kalibrasyon gerekir.
- **Alarm sürerken sensör koparsa:** Alarm, sensör yeniden ölçüm verene kadar açık kalır.
- **Sıcaklık 2 telli PT100 ile ölçülüyor:** Kablo direnci sonuca biraz eklenir; sonuç bir termometreyle karşılaştırılmadı.
- **Güvenlik:** Wi-Fi WPA2 ile şifreli ve Mosquitto kullanıcı adı ve şifre istiyor. MQTT trafiği şifrelenmiyor (TLS yok) ve panelin komut adresinde kimlik doğrulama yok.
- **Uzun süre:** Sistem saatlerce kesintisiz ve birden fazla kartla denenmedi.

---

## 11. Daha fazlası

- **Kurulum ve komutlar:** depo kökündeki `README.md`.
- **Cihaz yazılımı, bağlantı şeması ve testler:** `firmware/README.md`.
- **Cihaz yazılımının mimarisi:** `firmware/CIHAZ-YAZILIMI-MIMARISI.md`.
- **Kartta yapılan denemeler ve sonuçları:** `firmware/UCTAN-UCA-DOGRULAMA.md`, `firmware/UZUN-SURELI-TEST.md`.
- **Sunucu kodunun açıklaması:** `review/` klasörü; okumaya `review/00-OKUMA-SIRASI.md` ile başlayın.
- **Açık konular ve şartnameden ayrılınan yerler:** `review/13-ACIK-KONULAR.md`.
