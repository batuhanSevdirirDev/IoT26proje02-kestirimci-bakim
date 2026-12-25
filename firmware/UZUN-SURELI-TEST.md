# Uzun süreli test (`endurance_test`)

Bu test, ürünün kalibrasyon ve alarm kurallarının gerçek sensörlerle ve uzun sürede doğru çalıştığını gösterir. Üç soruya ölçümle cevap verir:

1. Fan normal güçte (%70) çalışırken yarım saat boyunca **yanlış alarm çıkıyor mu?**
2. Fan anomali gücüne (%100) çıkınca **alarm çalıyor mu**, fan normale dönünce **kapanıyor mu?**
3. Motor çalışırken **sıcaklık nasıl değişiyor**, PT100 okuması motorun yanında bozuluyor mu?

Test, ürünün kendi kodunu kullanır:
- Eşik `lib/device_logic` içindeki `calibrateChannel` işleviyle hesaplanır.
- Alarm kararını aynı kütüphanedeki `ThresholdDetector` verir.

Ayarlar ürünle aynıdır:
- 10 pencerelik kalibrasyon.
- Titreşim eşiği μ + (3σ ile ortalamanın %10'undan büyüğü). %10 pay 23 Aralık 2026'da eklendi.
- Akım eşiği μ + (3σ ile 50 mA'den büyüğü).
- Art arda 3 pencere eşiği aşarsa alarm başlar, art arda 3 pencere aşmazsa biter.

---

## Çalıştırma

1. Fan, akım sensörü, MPU ve PT100 bağlı olsun. Probun metal ucunu motorun gövdesine sıkıca sabitleyin; pervaneye değmesin ve hava akımında kalmasın. Probu testten önce takın, çünkü titreşimi de değiştirir. Motor test başında soğuk olsun. Fan adaptörü takılı olsun.
2. IO0 basılıyken RST'ye basıp bırakın, sonra IO0'ı bırakın.
3. `pio run -e endurance_test -t upload`
4. Önce `pio device monitor` ile seri ekranı açın, sonra RST'ye basın.
5. Test yaklaşık **66 dakika** sürer. Bu sürede breadboard'a ve masaya dokunmayın. Bilgisayarın uykuya geçmesini kapatın; seri ekran kapanırsa log dosyası eksik kalır.
6. "Test bitti" satırından sonra seri ekranı **Ctrl+C** ile kapatın.

Süreler `include/config.h` içindeki `ENDURANCE_` ile başlayan ayarlardan değişir. Örneğin normal çalışmayı 60 dakika yapmak için `ENDURANCE_NORMAL_HOLD_SECONDS = 3600` yazılır.

---

## Adımlar

1. **MPU bağlantısı ve ayarlar.**
2. **PT100 bağlantısı.** Okunamıyorsa test durur.
3. **Akım sensörünün sıfır noktası.** Fan kapalıyken ölçülür. 2300–2700 mV dışındaysa test durur.
4. **Başlangıç sıcaklığı: 5 dakika, fan kapalı.** Isınma bu değere göre hesaplanır.
5. **Isınma: 3 dakika, fan %70.** Akım okumasının açılıştan sonraki kayması ve fanın ısınması bu sürede oturur.
6. **Kalibrasyon: 10 pencere, fan %70.** Her kanal için ortalama, standart sapma, 3σ, en küçük pay ve eşik yazılır. Satırın sonunda eşiği neyin belirlediği de yazar: "3σ belirledi" ya da "en küçük pay belirledi".
7. **Normal çalışma: 30 dakika, fan %70.** Bu sürede hiç alarm çıkmamalı.
8. **Anomali denemeleri: 5 kez.** Her denemede fan 30 saniye %100'de, sonra 60 saniye %70'te çalışır. Her denemede iki kanalın alarmı da çalmalı, fan normale dönünce kapanmalı.
9. **Sürekli yüksek güç: 10 dakika, fan %100.** 30 saniyelik denemeler ısınmayı görmek için kısa olduğundan eklendi. Alarm çıkması beklenir, denetlenmez.
10. **Soğuma: 10 dakika, fan kapalı.**

---

## Çıktı

**VERI satırları.** Her saniye bir satır yazılır. Sütunlar `;` ile ayrılır:

```
VERI;1534;normal;70;157.3;0.2891;0;0;0;0;0;26.41;0
```

Sütunların sırası:
1. `VERI`
2. Saniye: başlangıç fazından beri geçen süre.
3. Faz: `baslangic`, `isinma`, `kalibrasyon`, `normal`, `anomali`, `donus`, `tam_guc` ya da `soguma`.
4. Fan gücü (yüzde).
5. Akım (mA).
6. Titreşim (g). Penceredeki ivme örneklerinin %90'ı okunamadıysa burada `gecersiz` yazar.
7. Akım eşiğin üstünde mi (1 ya da 0).
8. Titreşim eşiğin üstünde mi (1 ya da 0).
9. Akım alarmı açık mı (1 ya da 0).
10. Titreşim alarmı açık mı (1 ya da 0).
11. Penceredeki I2C hatası sayısı.
12. Sıcaklık (°C). Okuma geçersizse `gecersiz` yazar.
13. MAX31865'in arıza register'ı; 0 arıza yok demektir.

Kalibrasyondan önce eşik olmadığı için 7–10. sütunlar 0'dır. Bu satırlar elektronik tabloya aktarılıp grafiği çizilebilir. Sayılarda ondalık ayırıcı noktadır.

**ÖZET satırları.** Her dakika iki satır yazılır; ikincisi sıcaklığın özetidir. İlk satırda o dakikadaki akımın ve titreşimin ortalaması, en küçüğü, en büyüğü, eşiği aşan pencere sayısı ve geçersiz pencere sayısı vardır.

**ALARM BAŞLADI / ALARM BİTTİ satırları.** Alarm durumu değiştiğinde yazılır. Satırda kanal, saniye, değer ve eşik vardır.

---

## Denetimler

Testin sonundaki SONUÇ bölümünde şu denetimler bulunur:

- **MPU ve sıfır noktası:** Test başlayabildi mi.
- **Kalibrasyon:** 10 geçerli pencere toplandı mı.
- **Yanlış alarm (her kanal için ayrı):** Normal çalışmada hiç alarm başladı mı. Tek bir alarm bile KALDI'dır. Eşiği aşan tek pencereler de sayılır, ama bunlar alarm başlatmadıkça sorun sayılmaz.
- **Akımın kayması:** Normal çalışmanın ilk dakikası ile son dakikası arasındaki fark. Fark, en küçük payın (50 mA) yarısından küçük olmalı. Büyükse daha uzun çalışmada yanlış alarm çıkabileceği için UYARI verilir.
- **Algılama (her kanal için ayrı):** Alarm 5 anomali denemesinin hepsinde çaldı mı. En geç kaç saniyede çaldığı da yazılır.
- **Kapanma (her kanal için ayrı):** Alarm, fan normale dönünce her denemede kapandı mı.
- **Pencereler:** Geçersiz ve yavaş pencere var mı, toplam kaç I2C hatası oldu.
- **Sıcaklık okumaları:** Hepsi geçerli olmalı.
- **Sıcaklıkta sıçrama:** Art arda iki okuma arasındaki fark en fazla 1 °C olmalı. Daha büyük fark gevşek uç ya da motorun gürültüsü demektir.
- **En yüksek sıcaklık:** Ürünün varsayılan alarm eşiği olan 50 °C'nin altında kalmalı.

Isınma miktarı denetlenmez, yalnız yazılır: her fazın son dakikasının ortalaması ve başlangıca göre farkı. Fan küçük olduğu ve kendi havasıyla soğuduğu için artış çok az çıkabilir. Oda sıcaklığı ayrıca ölçülmediği için 1 °C civarındaki farklar odadan kaynaklanabilir.

Normal çalışmanın sonunda iki bilgi satırı daha yazılır:
- En yüksek akımın ve titreşimin eşiğe ne kadar yaklaştığı.
- İlk dakika ile son dakika arasındaki kayma.

Bu iki satır, eşiğin ve 50 mA'lik payın ne kadar boşlukla çalıştığını gösterir.

---

## PWM frekansı (2026-12-22)

Fan 1050 Hz PWM ile sürülür (`FAN_PWM_FREQUENCY_HZ`). 21 Aralık'taki ilk çalıştırmada PWM 1000 Hz'ti ve akım örnekleri PWM'e kilitlendi: fan %70'te gerçek ortalama yaklaşık 160 mA iken test 213 mA ölçtü ve %70 ile %100 arasında fark göremedi. Bu yüzden o çalıştırmanın akım sonuçları geçerli değil. Ayrıntı `CIHAZ-YAZILIMI-MIMARISI.md`, bölüm 7.6, "Akımın PWM'e kilitlenmesi".

---

## Bilinen sınırlar

- Akım sensörünün IP+ ve IP− uçları ters bağlı. Test bunu ürün gibi düzeltir (`ENDURANCE_CURRENT_POLARITY = -1`). Uçlar düzeltildiğinde bu değer ve ürünün `CURRENT_SENSOR_POLARITY` değeri `+1` yapılmalıdır.
- Testin kalibrasyon ve alarm ayarları `include/config.h` içinde ayrıca yazılı. `src/apps/device/device_config.h` içindeki ürün ayarları değişirse buradakiler de aynı yapılmalıdır.
- Sıcaklığı 2 telli PT100 ölçer; kablo direnci sonuca eklenir. Bu, fazlar arasındaki farkı çok az etkiler.
- Test, sürekli %100 fazında titreşimin birden artmasını denetlemez; ÖZET satırlarına bakılmalıdır.

---

## Sonuçlar (23 Aralık 2026)

İki çalıştırma da %10 titreşim payı eklenmeden önce yapıldı. Yeni kural bu testle henüz denenmedi.

**1. çalıştırma** (`logs/device-monitor-261223-191152.log`): 13 geçti, 2 kaldı.
- Titreşimde 20 yanlış alarm.
- 3949 sıcaklık okumasının 966'sı geçersiz. Nedeni ortak GND hattıydı (`PT100-TESTI.md`, bölüm 5).

**2. çalıştırma, GND ayrıldıktan sonra** (`logs/device-monitor-261223-211123.log`): 14 geçti, 1 kaldı.
- Fan dönerken geçersiz sıcaklık okuması yok. Kalan denetim, fan kapalıyken yaşanan 2,5 dakikalık tek kesintiden (151 okuma). Neden gevşek temastı: bağlantıya elle bastırınca düzeldi, sonra sıkıca bağlandı.
- Akım ve titreşimde yanlış alarm yok. İki alarm da 5 denemenin hepsinde 3 saniyede çaldı.
- Isınma: başlangıç 24,52 °C, %70 sonunda 29,89 °C, %100 sonunda 30,27 °C, en yüksek 31,19 °C.
- %100'ün son dakikasında titreşim 0,44 g'den 1 g'ye çıktı; bir sabitleme gevşemiş olabilir.
- Fan kapalıyken akım -17 ile -51 mA arasında okundu; sıfır noktası kayıyor.
