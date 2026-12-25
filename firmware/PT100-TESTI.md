# MAX31865 ve PT100 doğrulama testi

Bu test sıcaklık modülünü asıl uygulamadan bağımsız sınar. Tuş beklemez; kart açılınca başlar.

- Yükleme: `pio run -e pt100_test -t upload`
- Seri ekran: `pio device monitor`. Çıktı `logs` klasörüne de yazılır.

## 1. Bağlantı

Bağlantıyı kartın gücü kapalıyken yapın.

- **VIN (VCC):** ESP32 3V3
- **GND:** ESP32 GND
- **CLK (SCK):** GPIO18
- **SDO (MISO):** GPIO19
- **SDI (MOSI):** GPIO13. GPIO23 değil; o pinde kartın LED'i var.
- **CS:** GPIO5
- **RDY ve 3V3 çıkışı:** boş kalır.

PT100 tarafı prob kablosunun tel sayısına bağlıdır:

- **2 telli prob:** Teller RTD+ ve RTD- uçlarına takılır. F+ ile RTD+ ve F- ile RTD- birbirine bağlı olmalıdır (modüldeki lehim köprüsüyle ya da kısa telle). Koddaki ayar buna göredir.
- **3 telli prob:** `config.h` içinde `PT100_THREE_WIRE` değeri `true` yapılır ve modülün 3 tel köprüleri ayarlanır. Köprülerin yeri modüle göre değişir. Aynı renkteki iki tel probun aynı ucuna gider; aralarındaki direnç 0 ohm'a yakındır.
- **4 telli prob:** Ayar `false` kalır, köprü kullanılmaz.

Takmadan önce multimetreyle probun iki ucu arasını ölçün. Oda sıcaklığında yaklaşık 108 ohm PT100, yaklaşık 1080 ohm PT1000 demektir. Bu test PT100 içindir.

## 2. Testin adımları

1. **SPI bağlantısı:** Çipe iki değer yazılıp geri okunur. Çip bulunamazsa sebep ipucu yazılır ve art arda 3 deneme başarılı olana kadar yarım saniyede bir denenir.
2. **Arıza denetimi:** Çip PT100 devresinde kopukluk ya da kısa devre arar. Beklenen: `0x00`.
3. **Ham örnekler:** 10 ölçümden modülün referans direnci bulunur: 430 ya da 4300 ohm.
4. **Oda sıcaklığı:** 30 ölçüm. Beklenen: 10 ile 40 °C arası, standart sapma en fazla 0,2 °C.
5. **Isıtma:** Prob avuçta tutulur. Beklenen: 40 saniye içinde en az 2 °C artış.

Testten sonra her saniye bir "İzleme" satırı yazılır. Bu sırada PT100'ün bir ucunu sökün: satırda ARIZA görünmeli, takınca ölçüm geri gelmelidir.

## 3. Sonucu yorumlama

- **Test doğruluğu ölçmez:** Sıcaklığın makul olduğunu ve değiştiğini gösterir. Doğruluk için 4. adımın sonucunu bir termometreyle karşılaştırın.
- **Sıcaklık birkaç derece yüksek:** 2 telli bağlantıda kablo direnci sonuca eklenir; 0,39 ohm yaklaşık 1 °C eder.
- **Sıcaklık 15 °C ya da daha fazla kayık:** Modüldeki referans direnci 430 ohm değil, 400 ohm gibi başka bir değer olabilir. Direncin üstündeki yazıya bakın.

3. adımda bulunan referans direnci, asıl uygulamada `MAX31865_RREF_OHM` sabitine yazıldı (`src/apps/device/device_config.h`).

## 4. Kartta alınan sonuç (23 Aralık 2026)

Kayıt: `logs/device-monitor-261223-184446.log`. Seri ekran 4. adımın sonunda açıldığı için ilk üç adımın ayrıntı satırları kayıtta yok; sonuçları özet bölümünde var.

**Sonuç: 7 denetim geçti, uyarı ve kalan yok.** Prob 2 telli; test buna uygun ayarla çalıştı (`PT100_THREE_WIRE = false`).

- **SPI:** Çip ilk denemede cevap verdi.
- **Arıza denetimi:** Çip PT100 bağlantısında arıza görmedi.
- **Referans direnci:** 430 ohm. PT100 direnci 109,36 ohm ölçüldü. Modüldeki direncin üstünde 431 yazıyor; bu da 430 ohm demektir (43 × 10). Böylece probun PT1000 değil PT100 olduğu da doğrulandı.
- **Oda sıcaklığı:** 30 ölçümün hepsi arızasız. Ortalama 24,07 °C, en düşük 24,04, en yüksek 24,11, standart sapma 0,019 °C.
- **Isıtma:** 5 saniyede 2,00 °C arttı. İzleme sırasında yaklaşık 100 saniyede 33,86 °C'ye çıktı, sonra düzgün biçimde düştü.
- **Tepki süresi:** Prob avuçta, toplam artışın yaklaşık üçte ikisine 16 saniyede ulaştı. Motor gövdesindeki süre ölçülmedi; probun yüzeye temasına göre değişir.
- **Okuma süresi:** Bir ölçüm yaklaşık 86 ms sürüyor. İzleme satırlarının arası yaklaşık 1086 ms, bunun 1000 ms'si bekleme.

**Karar (23 Aralık 2026):** Proje sahibi bu sonucu yeterli buldu. Oda sıcaklığı makul çıktı, prob elle tutulunca sıcaklık yükseldi, bırakılınca geri düştü.

**Yapılmayan denemeler:**
- **Kopuk uç:** İzleme sırasında PT100'ün ucu sökülmedi; arıza satırı kartta görülmedi.
- **Doğruluk:** Sonuç bir termometreyle karşılaştırılmadı. Bağlantı 2 telli olduğu için kablo direnci sonuca eklenir; gerçek sıcaklık okunandan biraz düşük olabilir.

## 5. Fan dönerken bozulan okumalar ve çözümü (23 Aralık 2026)

Uzun testte (`logs/device-monitor-261223-191152.log`) 3949 okumanın 966'sı geçersiz çıktı. Hataların hepsi fan dönerken oluştu; fan kapalıyken hiç hata yok. Geçerli okumalarda sıçrama görülmedi.

- **Elle titreşim verildi, fan kapalı:** 0,26 g'ye kadar hiç hata çıkmadı.
- **Prob motordan ayrıldı, fan %70:** 101 okumanın 89'u geçersiz. Sorun probun motora bağlı olmasından gelmiyor.

**Neden:** Fan dönerken ESP32'nin MAX31865'e yazdığı SPI komutları bozuluyordu. `pt100_noise_test` fan dönerken 200 okumanın 178'ini bozuk buldu; hepsi SPI grubundaydı. Çip sıfırlanmadı, prob girişinde sorun çıkmadı. SPI'ı 100 kHz'e yavaşlatmak hatayı azaltmadı (`logs/device-monitor-261223-204842.log`).

**Çözüm:** GND bağlantısı ayrıldı. Aynı test yinelendi: fan dönerken 200 okumada ve 4000 SPI denemesinde hata 0 (`logs/device-monitor-261223-205749.log`). Uzun testte de fan dönerken geçersiz okuma çıkmadı; fan kapalıyken 2,5 dakikalık ayrı bir kesinti oldu (`UZUN-SURELI-TEST.md`, "Sonuçlar").

**Bağlantı kuralı:** Fan akımı MAX31865'in GND kablosundan geçmemeli. Modülün GND'si doğrudan ESP32'nin GND pinine, L9110'un GND'si doğrudan fan adaptörünün eksi ucuna bağlanır.

### Teşhis testi (`pt100_noise_test`)

- Yükleme: `pio run -e pt100_noise_test -t upload`
- Yaklaşık 1 dakika sürer. **Fan kendiliğinden döner**; pervaneden uzak durun.

Fan sırayla kapalı, %70, %100 ve yeniden kapalı çalışır. Her kademede iki ölçüm yapılır:
1. **SPI denemesi:** Çipe değer yazılıp iki kez geri okunur, 1 MHz ve 100 kHz hızda. Bozulan yazma, bozulan okuma ve çipin sıfırlanması ayrı sayılır.
2. **100 sıcaklık okuması:** Bozuk okumalarda çipin ayarları, eşikleri ve ham değeri yazılır. Her bozuk okuma üç gruptan birine girer:
   - **SPI:** Aynı değer iki okumada farklı geldi ya da ayarlar yazılandan farklı.
   - **Sıfırlanma:** Çipin bütün ayarları açılış değerine dönmüş. Besleme düşmesini gösterir.
   - **Prob girişi:** Haberleşme ve ayarlar sağlam, ama ölçüm bozuk.

Test sonunda en çok görülen grup yazılır.
