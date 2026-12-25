# MPU-6050 doğrulama testi

Bu test MPU-6050 ivme sensörünü motor kartından bağımsız olarak sınar. Amaç yalnız sensörün çalıştığını ve doğru ölçtüğünü doğrulamaktır.

Test tuş beklemez. Kart açılınca kendiliğinden başlar. Kartın hangi konumda durduğu önemli değildir: projede yalnız titreşim kullanılır ve titreşim hesabı yerçekimini ve kartın yönünü sonuçtan çıkarır (bölüm 3). Sizin yapacağınız iki şey var: 5. adımda kartı bırakıp dokunmamak, 6. adımda yüzeye vurmak. İkisinden önce de ekranda geri sayım çıkar.

**Çip hakkında:** Bu projede kullanılan modül "MPU-6050" diye satılmış ama üstündeki çipin kimlik değeri 0x70. Bu, MPU-6500 ailesinden bir çiptir. Çip aynı adreste ve aynı ivme register'larıyla çalışır. İki farkı vardır, yazılım ikisini de çipin kimliğine göre ayarlar:
- İvme filtresi ayrı bir register'dadır (ACCEL_CONFIG 2, 0x1D).
- Sıcaklığı dereceye çevirme formülü farklıdır.

Yükleme ve log dosyası `README.md` belgesindeki gibidir. Bu test için derleme hedefinin adı `mpu_test`:

- Yükleme: `pio run -e mpu_test -t upload`
- Seri ekran: `pio device monitor`. Çıktı `logs` klasörüne de yazılır.

---

## 1. Bağlantı

```
   ESP32 4 röleli kart                   MPU-6050 modülü (GY-521)
  +--------------------+                +------------------+
  |                3V3 |----------------| VCC              |
  |                GND |----------------| GND              |
  |             GPIO22 |----------------| SCL              |
  |             GPIO21 |----------------| SDA              |
  |                GND |----------------| AD0              |
  +--------------------+                | XDA, XCL, INT    |  boş
                                        +------------------+
```

- **VCC** ESP32'nin **3V3** pinine bağlanır. GY-521 modülünde bir regülatör vardır ve 5 V ile de çalışır. Ancak I2C hattının çekme dirençleri modülün beslemesine bağlıdır. 3,3 V ile beslemek, SDA ve SCL hatlarında ESP32'ye 3,3 V'tan yüksek gerilim gelmesini kesin olarak önler.
- **AD0** GND'ye bağlanınca çipin adresi 0x68 olur. Modüllerin çoğunda AD0 boşta kalınca da 0x68'dir. AD0 3,3 V'ta olursa adres 0x69 olur ve test bunu ayrıca yazar.
- **XDA, XCL ve INT** bu testte kullanılmaz.

---

## 2. Testin adımları

**Adım 1: I2C taraması.** Hattaki bütün cihazlar adresleriyle listelenir.
Beklenen: 0x68 adresinde MPU-6050.

Taramadan önce SDA ve SCL hatlarının seviyesi okunur. I2C kapatılır, iki pin ESP32'nin iç aşağı çekme direnci (yaklaşık 45 kΩ) açık olarak okunur. Modülün üstünde bu hatları 3,3 V'a çeken dirençler vardır (birkaç kΩ). Bu dirençler ESP32'nin pinine ulaşıyorsa hat HIGH okunur: modüle güç geliyordur ve o hat modüle kadar bağlıdır. Ulaşmıyorsa hat LOW okunur.

- **İki hat da HIGH ama cihaz yok:** Kablolar ters takılmış olabilir. Test pinleri ters çevirip (SDA GPIO22, SCL GPIO21) bir kez daha tarar ve sonucu yazar. Ters taramada da cihaz yoksa çip bozuk olabilir.
- **Bir hat LOW:** O hattın modüle teması kopuk.
- **İki hat da LOW:** Modüle güç gelmiyor ya da iki hat da modüle ulaşmıyor.

MPU-6050 ilk taramada bulunamazsa test durmaz. Önce sebebe dair bir ipucu yazar, sonra taramayı yarım saniyede bir tekrarlar. Her taramanın sonucu hat seviyeleriyle birlikte ayrı bir satırdır: "Tarama 7: MPU-6050 bulunamadı (hatta 0 cihaz var) | SDA LOW, SCL HIGH" ya da "Tarama 8: MPU-6050 bulundu (art arda 1/3) | SDA HIGH, SCL HIGH". Bu sırada modülü bastırıp oynatarak temasın ne zaman kurulduğunu ve ne zaman koptuğunu görebilirsiniz. Cihaz art arda 3 taramada, yani yaklaşık 1,5 saniye boyunca bulununca test 2. adıma geçer. Bu durumda sonuç listesine bir UYARI eklenir, çünkü ilk taramada bulunamaması bağlantının kararsız olduğunu gösterebilir. Cihaz hiç bulunmazsa tarama RST'ye basılana kadar sürer.

**Adım 2: Kimlik register'ı (WHO_AM_I).** Okunan değer çip ailesini gösterir:
- **0x68:** MPU-6050. GEÇTİ.
- **0x70 ya da 0x71:** MPU-6500 ailesi (0x70 MPU-6500, 0x71 MPU-9250). GEÇTİ. Satırda çipin MPU-6050 olmadığı ve yazılımın buna göre ayarlandığı yazar.
- **Başka bir değer:** Bilinmeyen çip. UYARI. Çip MPU-6050 gibi kullanılır.

**Adım 3: Ayarları yazma ve geri okuma.** Register'lar yazılır, sonra geri okunup yazılan değerle karşılaştırılır:
- `PWR_MGMT_1 = 0x00`: çip uyanık.
- `ACCEL_CONFIG = 0x08`: ölçme aralığı ±4 g. Bu aralıkta 1 g, 8192 ham birimdir.
- `CONFIG = 0x01`: MPU-6050'de ivme filtresi 184 Hz olur. MPU-6500 ailesinde bu register yalnız dönü hızını süzer.
- `ACCEL_CONFIG 2 = 0x01`: yalnız MPU-6500 ailesinde yazılır. İvme filtresi 184 Hz olur. Yazılmazsa açılış değeriyle 460 Hz kalır.

Yazmadan önce `PWR_MGMT_1` de okunup yazdırılır. Çipe yeni güç verildiyse MPU-6050'de 0x40 (uyku), MPU-6500 ailesinde 0x01 okunur. Modül güçte kalıp yalnız ESP32 yeniden başladıysa önceki ayar olan 0x00 okunur.

**Adım 4: Ham örnekler.** 50 ms arayla 20 örnek alınır. Her örnekte çipin register'larından okunan yedi ham sayı yazdırılır: üç eksende ivme, sıcaklık ve üç eksende dönü hızı. Birime çevirme şöyle yapılır:
- İvme / 8192 = g.
- Dönü / 131 = °/s.
- Sıcaklık, MPU-6050'de: ham / 340 + 36,53 = °C.
- Sıcaklık, MPU-6500 ailesinde: ham / 333,87 + 21 = °C. Örnek: ham değer 3493 ise 31,5 °C.

Beklenen:
- İvme değerleri örnekten örneğe biraz değişmeli. Bu, sensörün gürültüsüdür ve çipin yeni ölçüm ürettiğini gösterir.
- Sıcaklık 5 ile 60 °C arasında olmalı.

Dönü hızı bu projede kullanılmıyor; yalnız bilgi için yazılır.

**Adım 5: Kart dururken ölçüm.** Kartı herhangi bir konumda bir yere bırakın. 5 saniyelik geri sayım bitince dokunmayın. Test 1 saniye boyunca 500 Hz ile 500 örnek okur. Bu ölçüm, projede titreşimi ölçmek için kullanılacak ölçümün aynısıdır. Beklenenler:
- **I2C hatası:** 0.
- **Örnekleme süresi:** 500 örnek yaklaşık 998 ms'de alınmalı. İki okuma arası en fazla 4 ms olmalı.
- **Titreşim:** 0,02 g'den küçük. Bu sınır veri sayfasındaki gürültü değerinden hesaplandı; ayrıntı aşağıda.

İvmenin büyüklüğü (1 g'ye yakın olmalı) yalnız bilgi olarak yazılır, denetlenmez. 1 g'den farkı eksenlerin sıfır noktası kaymasından gelir. Bu kayma titreşimi etkilemez, çünkü titreşim hesabı her eksenin ortalamasını çıkarır.

**Adım 6: Vurma testi.** 10 saniyelik geri sayım bitince 5 saniye boyunca kartın durduğu yüzeye parmağınızla hafifçe vurun. Test her saniye titreşimi ölçer.
Beklenen: En büyük titreşim, 5. adımda kart dururken ölçülen değerin en az 3 katı olmalı. Bu, ölçümün gerçek titreşime tepki verdiğini gösterir.

**Testten sonra:** Her saniye bir "İzleme" satırı yazılır: titreşim, üç eksende ivme, ivmenin büyüklüğü ve I2C hata sayısı. Kartı sallayıp ya da masaya vurup değişimi görebilirsiniz.

---

## 3. Titreşim değeri nasıl hesaplanır

Titreşim ölçümü 1 saniyede 500 örnek alır. Her eksen için örneklerin ortalaması ve ortalamadan sapması (standart sapma, σ) hesaplanır. Titreşim değeri şudur:

`titreşim = karekök(σx² + σy² + σz²)`

Ortalama çıkarıldığı için yerçekimi sonuca girmez; yalnız ivmedeki değişim kalır. Bu yöntem `bilesen_test.ino` içindeki `measureVibration` işleviyle aynıdır.

**Kartın konumu neden önemli değil:** Kart döndürülünce titreşim eksenler arasında farklı paylaşılır; bir eksende azalır, diğerinde artar. Üç eksenin sapma karelerinin toplamı ise değişmez. Bu yüzden sonuç, kart hangi yöne bakarsa baksın aynıdır. İki koşul var: kart motora sıkıca bağlı olmalı ve ölçüm sırasında konumu değişmemeli.

**Dururken sınırı (0,02 g) nereden geliyor:** Gürültü yoğunluğu, 184 Hz bant genişliğinin karekökü ile çarpılınca her eksenin gürültüsü kabaca bulunur:
- MPU-6050 veri sayfası (PS-MPU-6000A): 400 µg/√Hz. Her eksende 400 µg × √184 ≈ 5,4 mg, üç eksen birlikte karekök(3) × 5,4 ≈ 9,4 mg.
- MPU-9250 register belgesi (RM-MPU-9250A), MPU-6500 ailesi için: 250 µg/√Hz. Her eksende ≈ 3,4 mg, üç eksen birlikte ≈ 5,9 mg.

Sınır, büyük olan değerin yaklaşık iki katıdır. Bu bir hesaptır; gerçek değeri bu test ölçecek.

**Kaynaklar:** MPU-6050 değerleri InvenSense'in PS-MPU-6000A (sürüm 3.1) ve RM-MPU-6000A (sürüm 4.0) belgelerinden okundu. MPU-6500 ailesinin register düzeni, ivme filtresi tablosu, kimlik değeri 0x71 ve sıcaklık formülünün biçimi RM-MPU-9250A (sürüm 1.4) belgesinden okundu. MPU-9250, içinde MPU-6500 bulunan ve aynı register düzenini kullanan çiptir. MPU-6500'ün kendi belgeleri 2026-12-21'de üreticinin sitesinden indirilemedi (sunucu hata verdi). Bu yüzden şu üç değer belgeden doğrulanmadı:
- MPU-6500'ün kimlik değeri 0x70.
- Sıcaklık formülündeki 333,87 LSB/°C ve 0 sayıları.
- MPU-6500'de açılıştaki `PWR_MGMT_1` değeri 0x01. Belgede bu değer MPU-9250 için verilir.

---

## 4. Sık karşılaşılan sorunlar

**"I2C hattında hiç cihaz yok".** SDA ve SCL'nin yerini, VCC'de 3,3 V olduğunu ve GND bağlantısını kontrol edin. Modülün güç LED'i yanmalı. GY-521 modülleri pinleri lehimlenmeden gelir. Pinler lehimli değilse temas kurulmayabilir. Ölçü aletinin ötmesi bunu her zaman göstermez, çünkü ucu bastırmak pini deliğin kenarına yaslar ve temas o an oluşur. Sürekli tarama satırlarına bakarken modülü bastırın: bastırınca "bulundu", bırakınca "bulunamadı" çıkıyorsa sorun lehimsiz temastır ve pinlerin lehimlenmesi gerekir.

**Cihaz 0x69'da görünüyor.** AD0 ucu 3,3 V'ta. AD0'ı GND'ye bağlayın.

**WHO_AM_I 0x68, 0x70 ya da 0x71 dışında.** Çip bilinmiyor. Sonraki adımlar geçiyorsa bu projede kullanılabilir.

**I2C hataları var.** Kablolar uzun ya da gevşek olabilir. Kabloları kısaltın ve jumper kabloların yerine tam oturduğunu kontrol edin.

**Kart dururken titreşim 0,02 g'den büyük.** Kart ölçüm sırasında hareket etmiş, masa titriyor ya da kablolar kartı çekiyor olabilir. Kartı sabit bir yüzeye bırakıp testi tekrarlayın.

---

## 5. Fan ile birlikte deneme (`fan_vibration_test`)

Bu test, fan kartı ile MPU aynı yüzeye sabitlendikten sonra fanın titreşiminin sensöre ulaşıp ulaşmadığını gösterir.

- Yükleme: `pio run -e fan_vibration_test -t upload`
- Test yaklaşık 45 saniye sürer. Bu sürede breadboard'a ve masaya dokunmayın.

Fan sırayla şu kademelerde çalışır: kapalı, %40, %70, %100, yeniden kapalı. Her kademede:
1. Titreşimin oturması için 2 saniye beklenir.
2. 2 ms arayla 50 ham ivme örneği (X Y Z) yazdırılır. Fanın titreşimi bu satırlarda değerlerin örnekten örneğe oynaması olarak görünür.
3. Beş tane 1 saniyelik titreşim ölçümü yapılır. Ortalamaları, en küçüğü, en büyüğü ve standart sapmaları yazdırılır.
4. Fan çalışan kademelerde şartnamedeki alarm eşiği (ortalama + 3 × standart sapma) de yazdırılır. Bu değer, o kademede kalibrasyon yapılsaydı eşiğin ne olacağını gösterir.

Testin sonunda her kademe, baştaki fan kapalı ölçümüyle karşılaştırılır. Üç denetim yapılır:
- **I2C hatası:** Test boyunca hiç olmamalı. Varsa fanın titreşimi kabloları ya da lehimi oynatıyor olabilir.
- **Fan %100'de titreşim:** Fan kapalıykenkinin en az 3 katı olmalı. Öyleyse fanın titreşimi sensöre ulaşıyor ve sabitleme yeterli demektir. Değilse MPU'yu fana yaklaştırın ya da iki kartı daha sıkı bağlayın.
- **Fan durunca:** Titreşim, baştaki fan kapalı değerinin en fazla 2 katına dönmeli. Dönmüyorsa fan hâlâ dönüyor olabilir ya da bir kart gevşemiş olabilir.
