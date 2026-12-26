# Uçtan Uca Doğrulama Prosedürü (gerçek sensörlerle)

Bu prosedür sistemin bütününü gerçek donanımla sınar: ESP32 cihaz yazılımı, Wi-Fi ve sunucu bulma, MQTT, sunucu, veritabanı ve panel.

**Kapsam:**
- **Gerçek:** titreşim (MPU, GPIO21/22), akım (ACS712, ESP32 ADC, GPIO34), sıcaklık (MAX31865 ve PT100, SPI, CS GPIO5), fan (L9110, GPIO16/17, PWM 1050 Hz).
- **Sahte:** yok. Sıcaklık 23 Aralık 2026'da gerçek sensöre geçirildi; 24 Aralık 2026'da bu hâliyle denendi (bölüm 4).

Hata simülasyonu (arızanın canlandırılması) bu belgenin konusu değil. Belgenin sonunda planı var; ayrıntısı bu prosedür geçtikten sonra yazılacak.

**Nasıl kullanılır:** Testler sırayla yapılır, çünkü her biri bir öncekinin bıraktığı durumdan başlar. Her testin sonunda "Kayıt" maddelerini doldurun. Seri ekran ve sunucu logu `logs` klasörüne ve sunucu penceresine yazılır; bir test kalırsa ilgili satırları saklayın.

---

## 1. Bir kez yapılacak hazırlık

1. **Güvenlik duvarı kuralları.** ESP32, sunucunun 1883 (MQTT) ve 8080 (saat için HTTP) portlarına bağlanabilmeli. Yönetici olarak açılmış bir PowerShell penceresinde bir kez çalıştırın. Kurallar yalnız ESP32'nin ağından (192.168.4.0/24) gelen bağlantılara izin verir:
   ```powershell
   New-NetFirewallRule -DisplayName "IoT26 MQTT 1883" -Direction Inbound -Protocol TCP -LocalPort 1883 -RemoteAddress 192.168.4.0/24 -Action Allow -Profile Any
   New-NetFirewallRule -DisplayName "IoT26 Sunucu 8080" -Direction Inbound -Protocol TCP -LocalPort 8080 -RemoteAddress 192.168.4.0/24 -Action Allow -Profile Any
   ```
   **Engelleme kuralları.** 23 Aralık 2026'da denetlendi: Windows'ta `Iot26.Server` ve `mosquitto` adlı, "Ortak" ağlarda gelen bağlantıyı engelleyen kurallar var. Engelleme kuralı izin kuralından önce gelir; bu yüzden yukarıdaki iki kural tek başına yetmez. Aynı yönetici penceresinde engelleme kurallarını kapatın:
   ```powershell
   Get-NetFirewallRule -DisplayName "Iot26.Server","mosquitto" | Where-Object { $_.Action -eq "Block" } | Disable-NetFirewallRule
   ```
   Program açılırken Windows izin sorarsa "Erişime izin ver" seçin; iptal edilirse engelleme kuralı yeniden oluşur.
2. **Sunucunun MQTT şifresi.** Kök `README.md` bölüm 4'teki gibi user-secrets'a kaydedilmiş olmalı. Kontrol için depo kök klasöründe `dotnet user-secrets list --project src/Iot26.Server` çalıştırın; `Mqtt:Password` satırı görünmeli.
3. **Cihazın şifreleri.** `firmware/include/secrets.example.h` dosyası `secrets.h` adıyla kopyalanıp doldurulmuş olmalı. Cihaz kimliği `esp32-01`, ağ adı `IoT26-esp32-01`. ESP32'nin MQTT şifresi depo kökündeki `.env` dosyasında `MQTT_ESP32_PASS` ile aynı olmalı.
4. **Windows'un Mosquitto servisi kapalı olmalı.** Nasıl durdurulacağı kök `README.md` bölüm 4'te.
5. **Cihazın kalıcı ayarlarını temizlemek (önerilir).** Kart daha önce sahte sensörlü yazılımla çalıştıysa kalıcı ayarlarda sahte verilere göre hesaplanmış bir kalibrasyon kalmış olabilir. Örneğin titreşim eşiği 0,04 g civarında olur ve gerçek titreşimle açılışta hemen alarm verir. Temiz bir başlangıç için yüklemeden önce bir kez flash'ı silin. `firmware` klasöründe, IO0 ve RST ile kartı yükleme kipine aldıktan sonra:
   ```
   pio run -e device_real_sensors -t erase
   ```
   Bu komut kalıcı ayarları da siler: kalibrasyon, sıcaklık eşiği, fan gücü ve hatırlanan sunucu adresi. Silmezseniz E2E-05'teki kalibrasyon da eski değerleri düzeltir, ama o zamana kadar yanlış alarm görebilirsiniz.

---

## 2. Her denemede başlatma sırası

1. **Donanım:**
   - Bütün parçalar `README.md` bölüm 1'deki şemaya göre bağlı. Sensör modüllerinin GND'si doğrudan ESP32'ye gider; fanın akımı bir modülün GND kablosundan geçmemeli.
   - Kart USB-TTL'den besleniyor, fan adaptörü takılı.
   - Kanatta bant yok, düzenek masaya sabit.
2. **1. pencere, Mosquitto** (depo kök klasörü):
   ```powershell
   & "C:\Program Files\mosquitto\mosquitto.exe" -c mosquitto/config/mosquitto.local.conf -v
   ```
3. **2. pencere, sunucu** (depo kök klasörü). `0.0.0.0` şart; yoksa ESP32 saati alamaz:
   ```powershell
   dotnet run --project src/Iot26.Server -- --urls http://0.0.0.0:8080
   ```
4. **Karta yükleme** (`firmware` klasörü). Önce IO0 basılıyken RST'ye basıp bırakın, sonra IO0'ı bırakın:
   ```
   pio run -e device_real_sensors -t upload
   ```
5. **3. pencere, seri ekran:** `pio device monitor`, ardından karttaki **RST**.
6. **Bilgisayarı ESP32'nin ağına bağlayın:** Wi-Fi listesinden **IoT26-esp32-01**. Şifre `secrets.h` içindeki `AP_PASSWORD`. "Otomatik olarak bağlan" işaretli olsun. Bu ağda internet yoktur; panel internetsiz çalışır.
7. **Panel:** http://localhost:8080/?device=esp32-01
8. **Yeniden kalibrasyon:** Kart her açıldığında ya da RST'den sonra fan %60'ta 15 saniye dönsün, sonra panelden **Kalibre Et**. RST'den sonra akım okumasının yaklaşık 50 mA kaydığı görüldü (bölüm 4).

---

## 3. Testler

### E2E-01 · Açılış ve sensörler

**Amaç:** Cihazın gerçek sensörlerle açıldığını ve sensörlerin başladığını görmek.

**Adım:** RST'ye bastıktan sonra seri ekranın ilk satırlarını okuyun.

**Cihazda beklenen** (seri ekran, bu sırayla):
- `Sensör kaynakları: titreşim MPU-6050/6500 (I2C), akım ESP32 ADC (GPIO34), sıcaklık MAX31865 + PT100 (SPI)`
- `Kalıcı ayarlar: sıcaklık eşiği ... °C, fan gücü %...`. Flash silindiyse sıcaklık eşiği 50 °C ve fan gücü %60 olmalı.
- `Titreşim kaynağı hazır: MPU-6500 ailesi, ±4 g, ivme filtresi 184 Hz.`
- `Akım sıfır noktası ... mV (fan dururken 1000 örnek). Beklenen aralık 2300-2700 mV.`
- `Sıcaklık kaynağı hazır: MAX31865, PT100, RREF 430 ohm.`
- Flash silindiyse `Kalıcı ayarlarda kalibrasyon yok. Fan hedef güce ulaşıp ... ms oturunca kalibrasyon başlayacak.` Silinmediyse `kalibrasyon kalıcı ayardan yüklendi: ...`.
- `ağ açıldı: IoT26-esp32-01, kanal ..., ESP32'nin adresi 192.168.4.1, en fazla 2 cihaz.`
- Fan yumuşak kalkışla hedef güce çıkar.

**Geçme ölçütü:**
- Hiçbir satırda `başlatılamadı` yok.
- Akım sıfır noktası 2300–2700 mV arasında.
- Fan dönüyor.

**Kayıt:**
- [ ] Sıfır noktası: ______ mV
- [ ] Kalibrasyon kaynağı: kalıcı ayar / yeni

---

### E2E-02 · Ağ, sunucu bulma, saat ve MQTT

**Amaç:** ESP32'nin bilgisayarı bulup MQTT'ye bağlandığını ve saatini aldığını görmek.

**Adım:** Bilgisayarı IoT26-esp32-01 ağına bağlayın (başlatma sırası 6. adım).

**Cihazda beklenen:**
- `192.168.4.x adresi verildi`
- O adres için 1883 portunun açık bulunduğunu söyleyen satır.
- `saat alındı: ... UTC`
- `MQTT bağlandı`

**Sunucuda ve panelde beklenen:**
- Sunucu logunda cihazın bağlandığını gösteren satırlar.
- Panelde cihaz seçicide `esp32-01` görünür, rozet çevrimdışı değil.

**Geçme ölçütü:** Bilgisayar ağa bağlandıktan sonra en geç yaklaşık 15 saniye içinde `MQTT bağlandı` görünür.

**Kayıt:**
- [x] Bilgisayarın aldığı adres: 192.168.4.2
- [x] Bağlantı süresi: ilk ölçüm cihaz açıldıktan yaklaşık 11 sn sonra gönderildi. Bilgisayarın ağa bağlanmasından itibaren geçen süre ölçülmedi.

---

### E2E-03 · Telemetri akışı ve ölçülen değerler

**Amaç:** Gerçek ölçümlerin her saniye sunucuya ulaştığını ve değerlerin daha önce ayrı ayrı ölçülen değerlerle uyuştuğunu görmek.

**Adım:** Panelde grafikleri 2 dakika izleyin. Sonra tarayıcıda şu adresi açın:
http://localhost:8080/api/devices

**Panelde beklenen:**
- Üç grafik her saniye bir nokta ekleyerek akar.
- Flash silindiyse ilk dakika içinde kalibrasyon biter ve eşikler kesikli çizgiyle görünür.

**Değerler** (fan %60'ta; aşağıdaki sayılar daha önceki ölçümlerden tahmin, ölçülmedi):
- **Titreşim:** Masaya sabit montajda %70'te yaklaşık 0,18 g ölçülmüştü. %60'ta biraz daha düşük beklenir. Fan dururken yaklaşık 0,005 g.
- **Akım:** %60'ta yaklaşık 140 mA. 1050 Hz'te %70'te 157–162 mA ölçüldü. Değer hiçbir zaman eksi olmamalı.
- **Sıcaklık:** Prob boştayken oda sıcaklığına yakın (23 Aralık'taki testte 24,07 °C).

**Sunucuda beklenen:**
- `/api/devices` yanıtında `esp32-01` için `status: "online"` ve `last_telemetry` içinde `vib_rms_g`, `current_ma`, `temp_c`, `pwm`.
- `ts` değeri 13 haneli ve bilgisayarın saatine yakın.
- Sunucu logunda "geçersiz mesaj" ya da "paket kaybı" uyarısı yok.

**Geçme ölçütü:**
- Telemetri kesintisiz akıyor.
- Akım eksi değil.
- Sunucu hiçbir mesajı reddetmiyor.

**Kayıt:**
- [x] Titreşim: 0,116 g · Akım: 122 mA · Sıcaklık: 29,2 °C (8 dakika sonunda) · pwm: 60 (24 Aralık 2026, titreşim ve akım 508 ölçümün ortalaması)

---

### E2E-04 · PWM komutu

**Amaç:** Panelden gönderilen komutun fana ulaştığını ve akımın buna göre değiştiğini görmek.

**Adım:** Paneldeki PWM kaydırıcısını **70**'e çekin ve gönderin.

**Cihazda beklenen:**
- `Komut (...): PWM 70. Akım eşiği eski hıza göre; yeni hızda yeniden kalibrasyon yapılmalı.`
- Fanın sesi hızlanır.

**Panelde beklenen:**
- Akım grafiği yükselir, yaklaşık 160 mA civarına.
- Telemetride `pwm: 70`.

**Not:** Kalibrasyon %60'ta yapıldıysa, akım eski eşiği aşabilir ve bir akım alarmı başlayabilir. Bu beklenen bir davranış: eşik eski hıza göre. Bir sonraki adım bunu düzeltir.

**Geçme ölçütü:** Komut cihaza ulaşır, fan hızlanır, akım artar.

**Kayıt:**
- [x] %70'te akım: 126,5 mA (01:22-01:42 denemesi, 45 ölçümün ortalaması; %60'ta 105 mA idi) · Akım alarmı başladı mı: %70'te hayır, %100'de evet

---

### E2E-05 · Kalibrasyon (normal durumun tanımlanması)

**Amaç:** Demodaki normal çalışma noktasında (%70) eşiklerin hesaplanması.

**Adım:** Fan %70'te en az 10 saniye döndükten sonra panelde **Kalibre Et** düğmesine basın. Kalibrasyon süresince düzeneğe dokunmayın.

**Cihazda beklenen:**
- `Komut (...): yeniden kalibrasyon. Süren alarmlar kapatılıyor.`
- Süren bir alarm varsa `ALARM bitti: ...`.
- `Kalibrasyon başladı: 10 geçerli ölçüm toplanacak.` Kart üstündeki LED yaklaşık 10 saniye yavaş yanıp söner.
- `Kalibrasyon bitti. Titreşim eşiği ... g, akım eşiği ... mA, sıcaklık eşiği ... °C (fan gücü %70).`

**Panelde beklenen:**
- Eşik çizgileri yeni değerlere taşınır.
- Etkin alarm kalmaz, rozet "Normal".

**Eşiklerin kontrolü:**
- **Akım eşiği** = ortalama + (3σ ile 50 mA'den büyüğü). Akım eşiği, ortalama akımın yaklaşık 50 mA üstünde olmalı; %70'te yaklaşık 210 mA.
- **Titreşim eşiği** = ortalama + (3σ ile ortalamanın %10'undan büyüğü).

**Geçme ölçütü:** Kalibrasyon biter, eşikler panelde görünür, alarm kalmaz.

**Kayıt:**
- [x] Titreşim eşiği: 0,1307 g · Akım eşiği: 164,5 mA (fan %60; ortalamalar 0,1188 g ve 114,5 mA)

---

### E2E-06 · Normal çalışma (5 dakika)

**Amaç:** Kalibrasyondan sonra normal çalışmada yanlış alarm çıkıp çıkmadığını görmek.

**Adım:** 5 dakika düzeneğe ve masaya dokunmayın. Panelde alarm tablosunu ve rozeti izleyin. Seri ekranda dakikada bir gelen `Durum:` satırlarına bakın.

**Beklenen:**
- **Akım:** Hiç alarm yok.
- **Titreşim:** Alarm beklenmez. Önceki uzun testlerde yanlış alarm çıkıyordu; 23 Aralık 2026'da eşiğe ortalamanın %10'u kadar en küçük pay eklendi. 24 Aralık 2026'da kartta denendi, 4 dakika 42 saniyede alarm çıkmadı. Çıkarsa sayısını kaydedin.
- `Durum:` satırlarında:
  - telemetri `gönderilen` sayısı dakikada yaklaşık 60 artar,
  - `kuyruk dolu atılan` 0,
  - geç kalan uyanış yok ya da çok az.

**Geçme ölçütü:** Akımda alarm yok. Titreşim alarmları sayılıp kaydedilir.

**Kayıt:**
- [x] Akım alarmı sayısı: 0 (4 dakika 42 saniye, fan %60)
- [x] Titreşim alarmı sayısı: 0
- [x] Geç kalan uyanış (02:12:45 `Durum:` satırı): 2182, en uzun aralık 2695 µs. Bütün uyanışların %1'inden azı.

---

### E2E-07 · Sıcaklık eşiği komutu ve sıcaklık alarmı

**Amaç:** Sıcaklık eşiği komutunun çalıştığını ve üçüncü kanalda alarm üretildiğini görmek. Alarm, PT100 probu elle ısıtılarak oluşturulur.

**Adım:**
1. Panelde okunan sıcaklığın yaklaşık 4 °C üstünü eşik olarak girip Uygula'ya basın (24 °C için **28**). Sonra probun metal ucunu avucunuzda tutun. 23 Aralık'taki testte prob avuçta 28 °C'yi yaklaşık 10 saniyede geçti.
2. Alarm açıldıktan sonra probu bırakın ve eşiği yeniden **50** yapın.

**Cihazda beklenen:**
- `Komut (...): sıcaklık eşiği 28.0 °C`
- Sıcaklık eşiği geçtikten yaklaşık 3 saniye sonra `ALARM başladı: sıcaklık, ...`. Kart üstündeki LED sürekli yanar.
- Eşik 50 yapılınca 3 saniye içinde `ALARM bitti: sıcaklık, ...`. LED söner.

**Panelde beklenen:**
- Rozet "Alarm", sonra "Normal".
- Alarm tablosunda başlangıcı, bitişi ve süresiyle bir `temperature` satırı.
- Sıcaklık grafiğindeki eşik çizgisi 28'e, sonra 50'ye taşınır.

**Geçme ölçütü:** Alarm açılır, kapanır ve tabloya yazılır.

---

### E2E-08 · Kalıcı ayarlar (RST)

**Amaç:** Yeniden başlamadan sonra kalibrasyonun, fan gücünün ve sıcaklık eşiğinin korunduğunu görmek.

**Adım:** Karttaki **RST**'ye basın.

**Cihazda beklenen:**
- `Kalıcı ayarlar: sıcaklık eşiği 50.0 °C, fan gücü %70.`
- `kalibrasyon kalıcı ayardan yüklendi: titreşim eşiği ... g, akım eşiği ... mA (fan gücü %70).` Değerler E2E-05'tekilerle aynı olmalı.
- Fan yumuşak kalkışla %70'e çıkar. Sunucu yeniden bulunur ve MQTT bağlanır.

**Sunucuda beklenen:**
- Sunucu logunda "Cihaz yeniden başlamış". Bu satır, `seq` değeri düştüğü için yazılır.
- Panelde cihaz kısa bir süre "Çevrimdışı" görünebilir. Bunun için alarm kaydı oluşmaz.

**Geçme ölçütü:** Eşikler ve fan gücü yeniden başlamadan sonra aynı.

---

### E2E-09 · Bilgisayarın bağlantısının kesilmesi (60 saniye)

**Amaç:** Bağlantı koptuğunda cihazın ölçmeye devam ettiğini ve bağlantı gelince eksik veriyi gönderdiğini görmek.

**Adım:** Bilgisayarın IoT26-esp32-01 bağlantısını Windows'tan kesin. 60 saniye sonra yeniden bağlanın.

**Cihazda beklenen:**
- `MQTT bağlantısı koptu`.
- `Durum:` satırında saklanan telemetri sayısı saniyede bir artar.
- Yeniden bağlanınca sunucu yeniden bulunur, `MQTT bağlandı` görünür ve saklanan kayıtlar birkaç saniyede gönderilir.

**Sunucuda ve panelde beklenen:**
- Kesinti sırasında en geç yaklaşık 10 saniye sonra rozet "Çevrimdışı" olur ve gri bildirim son ölçümün zamanını yazar.
- Bağlantı gelince rozet düzelir ve bildirim kalkar.
- Grafikteki 60 saniyelik boşluk, saklanan kayıtlar gelince doğru zamanlarla dolar.

**Geçme ölçütü:** Boşluk dolar; cihaz önce çevrimdışı görünür, sonra düzelir.

---

### E2E-10 · Cihazın elektriğinin kesilmesi (30 saniye)

**Amaç:** Cihaz aniden kapanınca sunucunun bunu anladığını görmek.

**Adım:** USB-TTL'i bilgisayardan çekin. Kart, sensörler ve ESP32'nin ağı kapanır. 30 saniye sonra geri takın. Bilgisayar ağa yeniden bağlanmazsa elle bağlayın.

**Sunucuda beklenen:**
- Yaklaşık 10 saniye sonra rozet "Çevrimdışı" olur ve gri bildirim son ölçümün zamanını yazar.
- Cihaz geri gelince rozet düzelir. Grafikte kesinti süresi boyunca çizgi kesiktir.
- Kesinti anında titreşim, akım ya da sıcaklık alarmı sürüyorduysa o alarm gri "Bitişi Bilinmiyor" olarak kapanır.
- Kesinti süresinin verisi gelmez; cihaz yeniden başladığı için saklanan kayıtlar kaybolur.

**Geçme ölçütü:** Cihaz çevrimdışı görünür ve dönünce düzelir.

**Not:** Seri ekran bu sırada kapanır. Kart geri gelince `pio device monitor`'ü yeniden açın.

---

## 4. Sonuç kaydı

**24 Aralık 2026.** Dört deneme yapıldı, hepsi `device_real_sensors` hedefi ve gerçek sensörlerle:
- **1. deneme, 01:22-01:42:** 1186 ölçüm, kayıp yok. Seri ekran kaydı yok; sonuçlar sunucunun kayıtlarından.
- **2. deneme, 02:03-02:14:** 642 ölçüm, kayıp yok. Seri ekran kaydı `logs/device-monitor-261224-020704.log`; 02:07'den başlıyor.
- **3. deneme, 04:07-04:16:** 459 ölçüm; bağlantı kopmalarında 9 ölçüm kayboldu. Seri ekran kaydı `logs/device-monitor-261224-040708.log`; elektrik kesintisi denemesine kadar sürüyor. Kalibrasyon yapılmadı, 2. denemedeki eşikler kullanıldı.
- **4. deneme, 21:17-21:22:** Düzeltilmiş kart yazılımıyla yalnız E2E-13 ve F-04 yinelendi. Kalibrasyon fan %60'ta yapıldı: titreşim eşiği 0,2334 g, akım eşiği 178,4 mA.

Sonuçlar:
- [ ] E2E-01 Açılış ve sensörler: **kısmen.** Üç sensör de çalıştı ve kayıtta sensör hatası yok. Açılış satırları kayda girmediği için tek tek denetlenmedi.
- [x] E2E-02 Ağ, sunucu bulma, saat ve MQTT: geçti.
- [x] E2E-03 Telemetri akışı ve değerler: geçti.
- [x] E2E-04 PWM komutu: geçti.
- [x] E2E-05 Kalibrasyon: geçti. Fan %70 yerine %60'ta yapıldı.
- [x] E2E-06 Normal çalışma: geçti. Akım alarmı 0, titreşim alarmı 0. Süre 5 dakika yerine 4 dakika 42 saniye.
- [x] E2E-07 Sıcaklık eşiği ve alarm: geçti (1. deneme). Prob ısıtılmadı; eşik 25 °C yapılınca alarm 3 saniyede başladı, 50 °C yapılınca 3 saniyede bitti.
- [x] E2E-08 Kalıcı ayarlar: geçti (3. deneme). RST'den sonra eşikler (0,1307 g ve 164,5 mA) ve fan gücü (%100) aynıydı.
- [x] E2E-09 Bağlantı kesintisi: geçti (3. deneme). Kesinti 60 yerine 24 saniye sürdü. Saklanan 21 ölçüm geldi; kopma anındaki 4 ölçüm kayboldu.
- [x] E2E-10 Elektrik kesintisi: geçti (3. deneme). Son ölçümden dönüşe kadar 33 saniye geçti.
- [x] E2E-11 Açılışta takılı olmayan sensör: geçti (3. deneme). Kart, MPU'nun SDA kablosu ayrıkken açıldı ve bağlandı; akım ve sıcaklık geldi, titreşim için arıza bildirildi. Kablo takılınca RST olmadan düzeldi.
- [x] E2E-12 Çalışırken kopan sensör: geçti (3. deneme). MPU'nun SDA kablosu ve MAX31865'in SDO kablosu ayrı ayrı çıkarıldı. Arıza yaklaşık 1 saniyede bildirildi, kablo takılınca düzeldi.
- [x] E2E-13 Alarm sürerken yeniden başlama: geçti (24 Aralık 2026, 4. deneme, düzeltilmiş kart yazılımı). Alarm sürerken RST'ye basıldı; kart 9,2 saniyede geri geldi. Eski alarm "Bitişi Bilinmiyor" olarak kapandı. Yeni alarm tek kayıt oldu ve başlangıcı, bağlantıdan sonraki ilk ölçümden 2 saniye öncesini, yani gerçek anı gösterdi. 3. denemede kart yeni alarmı iki kez göndermiş ve 0 saniyelik fazladan bir kayıt oluşmuştu; sunucu ve kart yazılımı bunun üzerine düzeltildi.

Ek olarak görülen:
- **Anlamsız alarmlar (3. deneme):** 12 yeni kaydın 6'sı anlamsızdı. İki tanesi RST'den sonra oluşan 0,0 ve 0,1 saniyelik "Çevrimdışı" kaydıydı; Mosquitto eski bağlantının koptuğunu ancak kart geri gelince fark ediyor. Üç tanesi 0,4 ile 3,5 saniye arasındaki "Çevrimdışı" kaydıydı; bilgisayarın iki Wi-Fi kartı da ESP32'nin ağına bağlandığı için bağlantı birinden öbürüne geçti. Biri yukarıdaki çift gönderilen alarmdı. Çevrimdışı olmak bundan sonra alarm olarak kaydedilmiyor.
- **Akım sensörü (3. deneme):** Elektrik kesintisinden sonra 11 saniye arızalı göründü, sonra düzeldi. Nedeni belirlenemedi; OUT kablosu o sırada takılı olmayabilir. Çalışırken çıkarma denemesi (F-04) 4. denemede yapıldı.
- **Akımın kayması (4. deneme):** RST'den sonra akım yaklaşık 50 mA yüksek okundu (227 mA yerine 277 mA). Olası neden, açılışta ölçülen sıfır noktasının kayması; kanıtlanmadı. Bu yüzden her açılıştan sonra fan %60'ta 15 saniye döndürülüp yeniden kalibre edilir.
- **Yanlış cihaz (3. deneme):** Panelde `esp32-sim` seçiliyken gönderilen ilk 9 hız komutu karta ulaşmadı.
- **%100 denemesi (F-02):** Fan 56 saniye %100'de çalıştı. Titreşim (en yüksek 0,3595 g) ve akım (en yüksek 246,5 mA) alarmları 3 saniyede başladı, %60'a dönünce 3-4 saniyede bitti.
- **LED:** Fan dururken LED'in sensör arızası göstermesi, eksi akım sınırı 100 mA'e genişletilerek düzeltildi. 2. denemede geçersiz ölçüm çıkmadı, ama fan sonda yalnız yaklaşık 20 saniye kapalı kaldı.
- **Akım:** 1. denemede %40-50 güçte akım ara sıra 0 göründü. Nedeni sıfır noktasının kayması; bilinen sınır olarak bırakıldı.

Kalan bir test için seri ekran log dosyasının adını ve sunucu penceresindeki ilgili satırları saklayın.

---

## 5. Sonraki adım: hata simülasyonu (plan)

Bu prosedür geçtikten sonra ayrıntılı yazılacak. Hepsi E2E-05'teki kalibrasyondan (fan %70) sonra yapılır.

- **F-01 Dengesizlik:** Fan durdurulur, bir kanadın ucuna bant sarılır, fan yeniden %70'te çalıştırılır. Beklenen: titreşim alarmı. Önceki ölçümde titreşim yaklaşık 3,8 kat arttı.
- **F-02 Aşırı yük ya da aşırı hız:** Panelden PWM 100'e çekilir. 1050 Hz'te akım %70'te yaklaşık 160 mA, %100'de yaklaşık 232 mA. Fark 50 mA'lik payı aştığı için akım alarmı beklenir. 24 Aralık 2026'da %60'taki kalibrasyonla denendi: iki alarm da çaldı (bölüm 4).
- **F-03 Titreşim sensörünün kopması:** MPU'nun SDA kablosu çıkarılır. Beklenen: titreşim "okuma hatası", LED 2 saniyede bir iki kez kısa yanar, panelde kırmızı "Sensör Arızası: Titreşim" uyarısı. Kablo takılınca düzelir.
- **F-04 Akım sensörü çıkışının kopması:** ACS712'nin OUT kablosu çıkarılır. Beklenen: panelde kırmızı "Sensör Arızası: Akım" uyarısı; kablo takılınca birkaç saniyede düzelir. Cihaz 2 A'in üstündeki ve -100 mA'in altındaki akımı arıza sayar. Bilgisayarda yedi farklı pin gerilimiyle geçti. Kartta 24 Aralık 2026'da denendi: arıza doğru bildirildi, ama 63 saniye boyunca düzelme görülmedi. Kablonun bu sürede geri takılıp takılmadığı bilinmiyor; **düzelme yeniden denenmeli.** Bilinen sınır: boşta kalan pin tesadüfen 2430 ile 2565 mV arasında okursa cihaz kopmayı fark edemez; panelde normal bir değer ya da akım alarmı görünür.
- **F-05 Fanın durması:** Panelden PWM 0. Bilinen sınır: kural yalnız eşiğin üstünü denetlediği için alarm beklenmez. 
