# Cihaz Yazılımı Mimari İncelemesi: Eksikler, Standartlarla Karşılaştırma ve Seçilen Yöntem

- **Durum:** İnceleme ve karar önerisi (21 Aralık 2026). Bölüm 5'teki maddelerden uygulananların altında "Durum" satırı var; satırı olmayan madde uygulanmadı.
- **Tarih:** 21 Aralık 2026
- **Kimin için:** Yazılımı geliştirecek ya da inceleyecek kişiler.
- **İncelenenler:**
  - `CIHAZ-YAZILIMI-MIMARISI.md` (ilk tasarım).
  - 21 Aralık 2026'da yazılan cihaz kodu (`src/apps/device/`, `lib/device_logic/`).
  - `TELEMETRI-ALARM-DEGERLENDIRMESI.md` içindeki tartışma ve araştırma bulguları.
- **İlgili belgeler:**
  - `TELEMETRI-ALARM-DEGERLENDIRMESI.md`: seçenekleri, mesaj biçimlerini ve kaynakların alıntılarını içerir. Bu belge oradaki seçimi yapar; alıntıları tekrar etmez.

Belgede kod satır numarasıyla değil, dosya, işlev ve bölüm adıyla anılır. "UD-" ile başlayan adlar ilk tasarımın bölüm 17.2'sindeki uçtan uca denemelerdir; yanlarında ne denedikleri yazılı.


## 1. Kısa sonuç

Önem sırasıyla:

1. **Gönderim yöntemi tasarımda yanlıştı; düzeltildi.**
   - Sorun: Tasarımın seçtiği `esp_mqtt_client_enqueue`, kuyruktaki mesajları birer birer ve aralarında 1 saniyeye kadar bekleyerek gönderiyor. Ağ koptuğunda çağrının kendisi de saniyelerce bekleyebiliyor.
   - Çözüm: Kodda ayrı bir yayın görevi ve `esp_mqtt_client_publish` kullanıldı (bölüm 5.1).
2. **Sunucu kapalıyken gelen alarm kayboluyor.** Cihaz broker'ın onayını "teslim edildi" sayıyor. Ama sunucu temiz oturumla bağlandığı için kapalıyken gelen mesajı broker saklamıyor (bölüm 5.2).
3. **Fanın durması algılanmıyor.** Akım yalnızca üst eşikle denetleniyor; fan durunca akım düşer ve hiçbir alarm açılmaz (bölüm 5.3).
4. **Kayıtlı kalibrasyon başka bir fan gücüne ait olabilir.** Açılışta fan son PWM'e çıkar, kalibrasyon ise kalıcı ayardan yüklenir. İkisi farklıysa cihaz açılır açılmaz akım alarmı verir (bölüm 5.4).
5. **Telemetri ve alarm akışı.** İlk tasarımın sekiz bilinen eksiği için standartlarla uyumlu ve senaryolarımızda dayanıklı yöntem seçildi (bölüm 3 ve 4). Seçimin özü:
   - İki akış ayrı kalır: telemetri QoS 0, alarm QoS 1 ve cihazdaki alarm kuyruğu.
   - Her telemetri kaydı kendi eşiğini ve alarm durumunu taşır.
   - Bağlantı kurulunca alarm durumu yeniden gönderilir.
   - Kopan bağlantının son 30 saniyesi yeniden gönderilir; sunucu kopyaları ayıklar.
   - Zaman damgası ölçüm anıdır ve bir kez sabitlenir.
   - Periyot 1 saniye kalır.
6. **Görevlerin takılması fark edilmiyor ve sıfırlanma sebebi yazılmıyor** (bölüm 5.5, 5.6). Sahada ya da demoda cihaz kendiliğinden yeniden başlarsa sebebi bilinmez.
7. **Saat düzeltmesi zaman damgalarını geriye atlatabilir** (bölüm 5.7).
8. **Kalibrasyon 10 ölçümle istatistik olarak zayıf** (bölüm 5.8). Sahte veride sorun yok; gerçek sensörlerde eşikler her kalibrasyonda belirgin farklı çıkar.

Bu öneriler şartnamedeki MQTT sözleşmesini bozmaz. Hepsi ek alan ya da sunucu tarafında ayardır. Tek istisna akımın alt sınırıdır: alarm mesajına yön bilgisi eklemek gerekir; bu da yine ek alandır.


## 2. Değerlendirme ölçütü: senaryolarımız

Her seçenek aşağıdaki somut durumlarda ne olacağına bakılarak değerlendirildi. Durumlar ilk tasarımın denemelerinden ve demo düzeninden alındı.

**S1 · Bilgisayarın Wi-Fi bağlantısı sessizce kopar** (UD-09; demoda gösterilecek)
- ESP32 kopmayı hemen anlamaz. MQTT bağlantısının koptuğunu en geç keepalive süresinin 1,5 katı, yaklaşık 22 saniye sonra fark eder.
- İstenen: Kesinti boyunca alarm doğru zamanla gelir ve grafikteki boşluk tamamen dolar.

**S2 · Broker durur ve yeniden başlar** (UD-07)
- İstenen: Kesinti sırasında oluşan alarm, cihazın kendi zaman damgalarıyla açılıp kapanmış görünür.

**S3 · Cihazın elektriği kesilir ya da RST'ye basılır, o sırada alarm sürmektedir** (UD-08, değerlendirme belgesindeki Eksik 5)
- İstenen: Sunucuda açık kalan alarm kapanır, kapanışın yaklaşık olduğu belli olur.

**S4 · Saat alınmadan önce ölçüm ve alarm oluşur** (UD-15 adım A)
- İstenen: Alarm, bağlantının kurulduğu ana değil, oluştuğu ana yazılır.

**S5 · Saat hiç alınamaz** (UD-10: sunucu yalnızca `localhost` üzerinde dinliyor)
- İstenen: Telemetri reddedilmez, sunucu kendi alış zamanını kullanır.

**S6 · Kopukluk 10 dakikayı aşar**
- İstenen: Alarm bilgisi kaybolmaz; telemetri kaybı açıkça görünür.

**S7 · Yeniden kalibrasyon ya da sıcaklık eşiği değişir** (UD-05, UD-06)
- İstenen: Eski alarmlar grafikte kendi eşikleriyle açıklanır.

**S8 · Bir sensör geçersiz okuma verir** (UD-14)
- İstenen: Grafik aşım gösterip alarm açılmadığında sebebi görünür.

**S9 · Değer eşiğe çok yakındır**
- İstenen: Grafikteki sayı, cihazın karşılaştırdığı sayının tam aynısıdır.

**S10 · Sunucu kapalıyken cihaz mesaj gönderir**
- Broker açık, sunucu kapalı ya da yeniden başlıyor.
- İstenen: En azından alarm olayları kaybolmaz.

**S11 · Ağ yavaş ya da bağlantı sessizce kopmuş**
- İstenen: Ana döngü, LED ve eşik denetimi hiç beklemez.


## 3. Kritiklerin standartlarla karşılaştırılması

Her madde: tartışmadaki öneri ya da kritik, standardın ilgili kuralı, senaryolardaki sonucu ve karar. Kaynakların alıntıları değerlendirme belgesinin 4. bölümündedir.

**3.1 · Sunucu alarmı telemetriden kendisi hesaplasın, alarm konusu kalksın**
- Standart: OPC UA Bölüm 9 alarmları ölçüm verisinden ayrı, durum değişikliği olayları olarak taşır. Ignition'da alarm kaydı ile ölçüm geçmişi ayrı sistemlerdir. Şartname de eşik denetimini cihaza veriyor.
- Senaryolar:
  - S1 ve S11'de telemetri kaybolabilir (QoS 0). Sunucu "art arda 3 ölçüm" kuralını eksik veriyle yanlış sonuçlandırır.
  - S9'da sunucu cihazın karşılaştırdığı değeri görmez.
- Karar: **Reddedildi.**

**3.2 · Her telemetride alarm durumu ve eşik gitsin (proje ekibinin önerisi)**
- Standart:
  - Prometheus alarm durumunu ölçümlerin yanında zaman serisi olarak saklar.
  - OPC UA aynı durumu hem olay olarak hem de değer aboneliğiyle verir.
  - Sparkplug ve şartname tanınmayan ek alanlara izin verir.
- Senaryolar: S7, S8 ve S9'da grafik ile alarm arasındaki her fark açıklanır hâle gelir.
- Karar: **Kabul edildi**, alarm konusunun yerine değil yanına, gösterim için. Alarm kaydı yine alarm olaylarından tutulur.

**3.3 · Alarm kuyruğu ve başlangıç/bitiş olayları kalksın, süre telemetriden çıksın**
- Standart: Ignition alarm kaydı geçişleri (aktif, temizlendi, onaylandı) zaman damgasıyla saklar. OPC UA da durum geçişlerini olay olarak verir.
- Senaryolar:
  - S1'de telemetri kaybolur, alarm kuyruğu ise olayı broker onayına kadar tutar.
  - S6'da telemetri kuyruğu taşar, alarm kuyruğu taşmaz.
- Karar: **Reddedildi.** Alarm kuyruğu kalır.

**3.4 · Telemetri QoS 1'e geçsin**
- Standart:
  - MQTT 5.0, QoS 0'ı tam olarak ortam sensörü verisi için örnek veriyor.
  - Sparkplug veri mesajları için "MUST ... QoS equal to 0" diyor.
  - MQTT 4.4'e göre QoS 1 mesajı yalnızca oturum korunarak yeniden bağlanınca yeniden gönderilir. Bizim cihaz ve sunucu temiz oturum kullanıyor.
- Senaryolar: S1'de QoS 1 kendiliğinden hiçbir şey kurtarmaz. Yeniden gönderme yine uygulamanın işidir ve kopyalar yine ayıklanmalıdır.
- Karar: **Reddedildi.** Aynı sonuç bölüm 4.5'teki yöntemle QoS 0 kalarak alınır.

**3.5 · Telemetri 5 saniyede bir gönderilsin**
- Standart: Ölçüm periyodu için bir kural bulunamadı. Sparkplug periyodik yerine değişince göndermeyi öneriyor; bu, doğum ve ölüm mesajlarıyla oturum takibine dayanıyor.
- Senaryolar:
  - Sunucu 10 saniye sessizliği çevrimdışı sayıyor. 5 saniyede tek bir kayıp paket sahte çevrimdışı alarmı açar.
  - Alarm 15 saniyede başlar, kalibrasyon 50 saniye sürer.
- Karar: **Bu sürümde reddedildi; periyot 1 saniye kalır.** Bu, belgeyi yazanın çıkarımıdır.
  - 5 saniyeye geçmek için üç koşul gerekir: şartname sahibinin onayı, sunucuda `Monitor__OfflineAfterSeconds` en az 20 ve simülatörün de 5 saniyeye geçmesi.
  - Değişiklik derleme ayarıyla yapılabilecek biçimde tutulur.

**3.6 · Eşik çizgisi zamana bağlı parçalı çizilsin (proje ekibinin önerisi)**
- Standart: OPC UA olay bildirimi, olay anındaki değerleri taşır. Sparkplug'da ölçümün zaman damgası ölçüm anıdır.
- Senaryolar: S7'de kalibrasyon geçmişinden çizilen çizgi yanlış olur, çünkü bağlanınca önce yeni kalibrasyon, sonra eski telemetri gider.
- Karar: **Kabul edildi, bir farkla:** çizgi her telemetri kaydının kendi eşiğinden çizilir.

**3.7 · Alarm kaydında en düşük, ortalama ve en yüksek değer olsun (proje ekibinin önerisi)**
- Standart: Ignition alarm kaydı olayın değerini ve zamanını saklar. Özet değerler bakım için yaygın bir eklemedir. Bu ifade belgeyi yazanın çıkarımıdır; standartta bir kural bulunamadı.
- Senaryolar: S1 ve S6'da sunucu eksik telemetriden yanlış özet çıkarır; cihaz ise her ölçümü görür.
- Karar: **Kabul edildi; özeti cihaz hesaplar.**

**3.8 · Bağlantı kurulunca alarm durumu yeniden gönderilsin**
- Standart: OPC UA 4.5'e göre istemci, yeniden bağlanınca `ConditionRefresh` ile süren alarmları ister. Aksi hâlde yeni bir durum değişikliğine kadar süren alarmlardan haberi olmaz.
- Senaryolar: S3'te cihaz yeniden başlayınca sunucudaki açık alarm ilk bağlantıda kapanır.
- Karar: **Kabul edildi.**

**3.9 · Mesajlar `esp_mqtt_client_enqueue` ile gönderilsin (ilk tasarım)**
- Kaynak: ESP-IDF hata kaydı #15458. Kuyruktaki mesajlar her döngüde bir tane gönderiliyor, aralarında 1 saniyeye kadar bekleniyor, ağ kopukken çağrı saniyelerce bekleyebiliyor. Espressif bunu tasarım kararı sayıyor ve hemen gönderim için `esp_mqtt_client_publish`'i öneriyor.
- Senaryolar:
  - S1 sonrası saklanan telemetri saniyede 20 kayıtla gönderilemez.
  - S11'de ana döngü bekleyebilir.
- Karar: **Reddedildi; uygulandı.** Gönderim ayrı bir yayın görevinden `esp_mqtt_client_publish` ile yapılıyor.


## 4. Seçilen yöntem: telemetri ve alarm

Mesajların alan biçimleri değerlendirme belgesinin 5. bölümündedir. Burada yalnızca seçimler ve oradan farkları yazılıdır.

**4.1 · Akışlar**
- `telemetry`: QoS 0, saniyede bir.
- `alarm`: QoS 1 ve cihazdaki alarm kuyruğu.
- `status`: QoS 1, retain, son vasiyet mesajı.
- `calib`: QoS 1, retain.
- Konu ve alan adları şartnamedekiyle aynıdır. Yeni bilgiler yalnızca ek alandır.

**4.2 · Telemetri kaydı**
- Kaydın taşıdıkları:
  - `limits`: kendi eşikleri.
  - `above`: eşiği aşan kanallar.
  - `alarm`: alarmı süren kanallar.
  - `sensor_faults`: geçersiz okunan kanallar.
  - `hist`: sonradan gönderildiği bilgisi.
- Cihaz değeri gönderdiği ondalık sayısına yuvarlayıp karşılaştırır.

**4.3 · Alarm olayı**
- `start` mesajı alarmı başlatan 3 ölçümü taşır.
- `end` mesajı şunları taşır:
  - alarmı bitiren 3 ölçüm,
  - alarm süresinin özeti (en düşük, ortalama, en yüksek, ölçüm sayısı, eşik üstünde geçen ölçüm sayısı, geçersiz okuma sayısı),
  - bitiş sebebi (`normal`, `recalibration`, `state_refresh`).
- Özetin kapsamı (seçildi): alarmı başlatan 3 ölçümün ilkinden, alarmı bitiren ölçümden bir öncekine kadar.
- Olaylar sırayla ve tek tek gönderilir. Bu kod şimdiden böyle çalışıyor (`AlarmOutbox`).

**4.4 · Bağlantıda durum yenileme**
Alarm kuyruğu boşalınca her kanalın güncel durumu gönderilir:
- Alarm sürüyorsa `start`.
- Alarm sürmüyorsa `end`, sebebi `state_refresh`, özetsiz.

**4.5 · Kopan bağlantının telemetrisinin yeniden gönderilmesi (seçildi)**
- Sorun (S1): Kayıt yayın görevine verildiği anda silinirse, ESP32'nin kopmayı fark etmesine kadar geçen yaklaşık 22 saniyenin telemetrisi kaybolur. Demoda gösterilecek denemenin (UD-09) "grafikteki boşluk dolar" sonucu tam bu aralıkta tutmaz.
- Yöntem: Gönderilen kayıtlar son 30 saniye boyunca ayrı bir halka dizide tutulur. Her yeni bağlantıda bu kayıtlar saklama kuyruğunun başına alınır ve `hist` işaretiyle yeniden gönderilir.
- Sunucu tarafı: (cihaz, ts) çifti aynı olan ikinci kaydı atar; bunun için `ix_tel_dev_ts` dizini tekil yapılır.
- `ts` değeri 0 olan kayıtlar yeniden gönderilmez, çünkü ayıklanamazlar.
- Gerekçe: Bu, QoS 1'in "en az bir kez" güvencesinin uygulama düzeyindeki karşılığıdır. Temiz oturumda da çalışır. Sparkplug'daki "saklayıp sonra gönderme" yöntemi ve `is_historical` işareti ile aynı yoldur.
- Kopyanın zararsızlığı: Kopya, aynı `ts` ile geldiği için sunucuda tek satır kalır. Alarm başlangıç ve bitişi kopyadan etkilenmez.

**4.6 · Zaman**
- Kayıtlar ve olaylar oluştukları anı `millis()` olarak saklar. Saat alınınca epoch zamanına bir kez çevrilir ve sabitlenir.
- Saatin yeniden alınmasında küçük düzeltmeler adım adım değil, yavaşça uygulanır (bölüm 5.7).

**4.7 · Periyot:** 1 saniye (bölüm 3.5).

**4.8 · Alt sınır**
- Akım için alt sınır alarmı eklenir (bölüm 5.3).
- Titreşim ve sıcaklık için alt sınır yalnızca grafikte normal bandın alt kenarı olarak gösterilir; alarm üretmez.

**4.9 · Süren alarmda özet (seçildi)**
- Panel, süren alarmın özetini gelen telemetriden hesaplar ve "geçici, eksik veri olabilir" diye gösterir.
- Alarm bitince cihazın gönderdiği özet bunun yerine geçer.


## 5. Mimarinin diğer eksikleri ve çözüm önerileri

**5.1 · Gönderim yöntemi: uygulandı**
- Eksik: Bölüm 3.9.
- Çözüm: Ana döngü mesajı `mqttLinkSubmit` ile yayın görevinin kuyruğuna bırakır ve beklemez. Yayın görevi (`mqttPublishTask`) mesajı `esp_mqtt_client_publish` ile yazar.
- Alarm olaylarının onayı şöyle eşleştirilir:
  - Yayın görevi, alarm olayının mesaj kimliğini ana döngüye bildirir.
  - Onay, kimlik bildiriminden önce gelirse alarm kuyruğu onu saklar ve kimlik gelince eşleştirir.
  - Onay 10 saniyede gelmezse olay yeniden gönderilir.
- Durum: Kodda var (`comms/mqtt_link.*`, `app/alarm_outbox.*`) ve derlendi. Kartta denenmedi.

**5.2 · Sunucu kapalıyken gelen alarm kayboluyor** (S10)
- Eksik:
  - Cihaz, broker'ın QoS 1 onayını "teslim edildi" sayar ve olayı siler.
  - Sunucu broker'a temiz oturumla bağlanıyor (şartname: `WithCleanSession(true)`).
  - Temiz oturumda broker, bağlı olmayan aboneye mesaj saklamaz. Sunucu o sırada kapalıysa ya da yeniden başlıyorsa alarm hiçbir yere yazılmaz.
- Çözüm:
  - Sunucu kalıcı oturumla bağlanır: temiz oturum kapalı, sabit istemci kimliği, abonelikler QoS 1.
  - MQTT 3.1.1'de broker, kalıcı oturumun QoS 1 mesajlarını abone yokken saklar ve geri gelince iletir.
  - Mosquitto'da saklanacak en fazla mesaj sayısı `max_queued_messages` ayarıdır.
  - Telemetri QoS 0 olduğu için bu yolla saklanmaz; bu kabul edilir.
  - Cihazdaki bağlantıda durum yenileme (bölüm 4.4) ayrıca güncel durumu düzeltir.
- Not: Bu bir şartname sapmasıdır (temiz oturum). `review/13-ACIK-KONULAR.md` içindeki iki hatayla birlikte ele alınmalı.
- Öncelik: Yüksek. S2 ve S10 demoda kolayca oluşabilir.

**5.3 · Fanın durması algılanmıyor**
- Eksik:
  - Akım yalnızca üst eşikle denetleniyor.
  - Fan takılır, sürücü bozulur ya da kablo koparsa akım düşer ve hiçbir alarm açılmaz.
  - Kestirimci bakımda en açık arıza budur.
- Çözüm:
  - Akım için alt eşik eklenir: `ortalama - 3σ`, en az bir pay kadar aşağıda.
  - Kural aynıdır: art arda 3 ölçüm alt eşiğin altındaysa alarm başlar.
  - Fan gücü 0 iken (komutla durdurulmuşsa) alt eşik denetlenmez.
  - Alarm türü yine `current` kalır. Mesaja yön bilgisi eklenir: `"bound":"low"`. Sunucu bugün bu alanı yok sayar; panelin göstermesi için sunucu değişikliği gerekir.
- Öncelik: Orta. Demo senaryolarında yok.

**5.4 · Kayıtlı kalibrasyon başka bir fan gücüne ait olabilir**
- Eksik:
  - Açılışta kalibrasyon kalıcı ayardan yüklenir (karar 4), fan ise son verilen PWM'e çıkar (karar 12).
  - `set_pwm` komutu PWM'i kalıcı ayara yazar ama kalibrasyonu değiştirmez.
  - Komuttan sonra kalibrasyon yapılmadan cihaz yeniden başlarsa akım eşiği eski hıza göre kalır ve akım alarmı açılır.
- Çözüm: Açılışta kayıtlı kalibrasyonun `pwmPercent` değeri hedef PWM'den farklıysa kalibrasyon yüklenmez. Fan oturunca kalibrasyon kendiliğinden yapılır ve sebebi seri ekrana yazılır.
- Öncelik: Yüksek, küçük bir değişiklik. Kalibrasyon kaydı PWM'i zaten tutuyor (`CalibrationSet.pwmPercent`).

**5.5 · Görevlerin takılması fark edilmiyor**
- Eksik:
  - Görev izleyicisi (task watchdog) yalnızca 0. çekirdeğin boşta görevini denetliyor.
  - Ana döngü, örnekleme görevi ya da sunucu bulma görevi takılırsa cihaz sessizce çalışmaz hâle gelir. LED de son durumda kalır.
- Çözüm:
  - Ana döngü ve örnekleme görevi `esp_task_wdt_add` ile görev izleyicisine eklenir. Süre 10 saniye.
  - Sunucu bulma görevi ve yayın görevi ağda bekleyebildiği için izleyiciye eklenmez. Bunun yerine her döngüde bir sayaç artırırlar ve durum satırı bu sayaçları yazar.
- Öncelik: Orta.

**5.6 · Sıfırlanma sebebi yazılmıyor**
- Eksik: Cihaz kendiliğinden yeniden başlarsa sebebi bilinmez: güç düşmesi (brownout), görev izleyicisi ya da hata.
- Çözüm:
  - Açılışta `esp_reset_reason()` seri ekrana yazılır.
  - Açılış sayısı kalıcı olmayan RTC belleğinde tutulur ve durum satırında gösterilir.
- Öncelik: Yüksek, çok küçük bir değişiklik. Demoda beklenmedik bir yeniden başlamanın sebebini anında gösterir (bkz. demo belgesindeki besleme riski).

**5.7 · Saat düzeltmesi zaman damgalarını geriye atlatabilir**
- Eksik:
  - `serverClockSync`, saati `settimeofday` ile tek adımda değiştiriyor.
  - Düzeltme eksiyse (ESP32'nin saati ileri gitmişse) sonraki kayıtların `ts` değeri öncekilerden küçük olabilir.
  - Bölüm 4.5'teki (cihaz, ts) ayıklamasında 1 saniyeden büyük bir geri adım iki farklı kaydı aynı `ts` ile eşleştirebilir.
- Çözüm: 2 saniyeden küçük düzeltmeler `adjtime` ile yavaşça uygulanır; saat geri gitmez. Büyük düzeltmeler (ilk alma ya da uzun kopukluk) yine tek adımda yapılır.
- Doğrulanmadı: `adjtime`'ın ESP-IDF 4.4'te bulunduğu hatırlanan bir bilgidir; uygulanırken derlenerek denetlenmeli.
- Öncelik: Düşük. Düzeltmeler genelde birkaç yüz ms'dir.

**5.8 · Kalibrasyon 10 ölçümle istatistik olarak zayıf**
- Eksik (hesapla bulundu):
  - 10 ölçümden bulunan standart sapmanın göreli hatası yaklaşık `1 / karekök(2 × 9)`, yani yüzde 24'tür.
  - Eşik bir kalibrasyonda gerçekte 2,3σ'ya düşebilir. Normal dağılımda tek bir ölçümün 2,3σ'yı aşma olasılığı yüzde 1,1, 3σ'yı aşma olasılığı yüzde 0,13'tür.
  - Bu da uyarının (sarı) yaklaşık sekiz kat sık görülmesi demektir.
  - Gerçek sensör verisi normal dağılıma da uymayabilir.
- Çözüm: Sahte hedeflerde 10 kalır, çünkü simülatörle eşlik bozulmasın. Gerçek sensörlü hedeflerde iki ayar kullanılır:
  - `CALIBRATION_WINDOW_COUNT` 60 yapılır (bir dakika).
  - Karar 9'daki en küçük pay ölçümle belirlenir.
- Öncelik: Gerçek sensörlerin aşamasında.
- Durum (26 Aralık 2026): Kısmen. Kalibrasyon 10 pencerede kaldı. En küçük pay eklendi: titreşimde ortalamanın %10'u, akımda 50 mA.

**5.9 · Kalibrasyon sırasında arıza varsa eşikler yanlış olur**
- Eksik: Kalibrasyon, ölçülen durumu "normal" kabul eder. Fan o sırada zaten dengesizse eşik yüksek çıkar ve arıza hiç alarm vermez.
- Çözüm: Kalibrasyon yalnızca komutla ve bilinen iyi durumda yapılır. Panel, kalibrasyonun değerlerini bir önceki kalibrasyonla yan yana gösterir. Fark büyükse uyarı verir.
- Öncelik: Düşük; bir işletim kuralıdır.

**5.10 · Uzun çalışmada bellek parçalanması izlenmiyor**
- Eksik:
  - Her saniye JSON için yığın bellekten yer ayrılıp bırakılıyor (`JsonDocument`).
  - Saat alınırken `String` kullanılıyor.
  - Durum satırı boş belleği ve en düşük boş belleği yazıyor, ama en büyük boş bloğu yazmıyor. Parçalanma bu değerle görülür.
- Çözüm: Durum satırına `heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)` eklenir ve 8-12 saatlik bir çalışma denemesi yapılır.
- Öncelik: Orta; demo öncesi uzun deneme için.

**5.11 · PWM değişince akım alarmı açılıyor**
- Eksik: Simülatörle aynı davranış bu. Ama panelde "fanı hızlandırdım, alarm geldi" görüntüsü açıklama ister.
- Seçenekler:
  - Bugünkü gibi bırakmak ve demoda PWM değiştirdikten sonra hemen yeniden kalibrasyon yapmak.
  - PWM değişince akım denetimini fan oturana kadar askıya almak ve otomatik yeniden kalibrasyon yapmak.
- Öneri: Bugünkü gibi bırakmak. Simülatörle eşlik korunur. Demo akışında PWM değişikliğini hemen yeniden kalibrasyon izlesin.

**5.12 · Açılışta fan kendiliğinden döner**
- Eksik: Elektrik geri gelince fan, komut beklemeden son hızına çıkar (karar 12). Gerçek bir makinede beklenmedik yeniden çalışma bir güvenlik konusudur.
- Çözüm: Demoda bugünkü davranış kalır. Gerçek kullanım için açılışta fanın dönmesi bir ayara bağlanır.
- Öncelik: Düşük.

**5.13 · Komut API'sinde kimlik doğrulama yok**
- Eksik: ESP32'nin ağına bağlanan herkes sunucunun 8080 portundan komut gönderebilir.
- Mevcut koruma:
  - Ağ WPA2 ile şifreli.
  - En fazla 2 cihaz bağlanabiliyor.
  - Güvenlik duvarı kuralları yalnızca 192.168.4.0/24 alt ağına açık.
- Öneri: Demo için yeterli. Not olarak kalır.

**5.14 · Gönderim sırası kuralları bilgisayarda test edilmiyor**
- Eksik:
  - `AlarmOutbox`, `TelemetryBacklog` ve ana döngünün gönderim sırası en karmaşık kurallar.
  - İlk ikisi saf C++ olduğu hâlde `src/` altında duruyor ve birim testi yok.
- Çözüm:
  - İkisi `lib/device_logic/`'e taşınır.
  - Onay sırası, zaman aşımı ve sonuçtan önce gelen onay için testler yazılır.
- Öncelik: Orta.
- Durum (26 Aralık 2026): Kısmen. İki sınıf taşınmadı. `native_app` testleri gerçek `device_app.cpp` ile gönderim sırasını, bağlantının ölçüm beklenirken kurulmasını ve onayı gelmeyen alarmın yeniden gönderilmesini sınıyor (`test/test_device_app/`).

**5.15 · Cihaz ile simülatörün eşliği elle denetleniyor**
- Eksik: Sahte formüller simülatörle "aynı" olmalı ama bunu denetleyen bir test yok.
- Çözüm: Sunucu deposuna bir test eklenir. Test, simülatörün `Scenarios` değerlerini sabit zamanlarda hesaplar. Aynı değerler cihazın birim testinde de denetlenir.
- Öncelik: Düşük.

**5.16 · Uygulamada tasarımdan ayrılınan yerler**
Bunlar hata değil, kayıt için:
- **Gönderim:** Bölüm 5.1.
- **Derleme seçenekleri:** `platformio.ini` içinde `-U` ile bayrak kaldırma kullanılmadı. PlatformIO `-D` ve `-U` bayraklarını farklı yerlere koyduğu için sıraları korunmayabilir. Bunun yerine her hedef bütün seçeneklerini kendisi yazıyor (`[device_common]` bölümü).
- **Komutların okunması:** Komut JSON'u `payloads.cpp` yerine `lib/device_logic/command_rules.cpp` içinde okunuyor. Böylece sunucunun 15 örneğiyle bilgisayarda test edilebiliyor.
- **Kalıcı ayarlar:** `settings_store` aşama 4 yerine aşama 1'de yazıldı. UD-18 (bulunan adresin hatırlanması) bunu gerektiriyordu.
- **Sensör arızası senaryosu ve LED gösterimi:** Karar 5'in önerilen seçeneği uygulandı:
  - `sensor_faults` alanı,
  - son geçerli değer (24 Aralık 2026'da değişti: arızalı sensörün değeri artık gönderilmiyor),
  - 2 saniyede bir iki kısa yanma.


## 6. Seçilen yöntemin senaryolardaki sonucu

**S1 · Sessiz kopma**
- İlk tasarım: Alarm gelir. Yaklaşık 22 saniyelik telemetri kaybolur.
- Seçilen yöntem: Alarm gelir. Son 30 saniye yeniden gönderilir, boşluk tamamen dolar.

**S2 · Broker durur**
- İlk tasarım: Alarm cihazın zamanıyla gelir. Sunucu hatası yüzünden sahte çevrimdışı alarmı açılır.
- Seçilen yöntem: Aynı. Sahte alarm sunucu düzeltilince kalkar.
- Uygulanan (24 Aralık 2026): Çevrimdışı olmak artık alarm olarak kaydedilmiyor.

**S3 · Alarm sürerken yeniden başlama**
- İlk tasarım: Sunucuda alarm hiç kapanmaz.
- Seçilen yöntem: Alarm ilk bağlantıda `state_refresh` ile kapanır ve "yaklaşık" notu alır.
- Uygulanan (24 Aralık 2026): Cihaz yazılımı değişmeden sunucuda çözüldü. Sunucu yeniden başlamayı `seq` düşüşünden anlar ve alarmı "bitişi bilinmiyor" olarak kapatır.

**S4 · Saatten önce alarm**
- İlk tasarım: Alarm, bağlantı anına yazılır; telemetrisi atılmıştır.
- Seçilen yöntem: Alarm ve telemetri, oluştukları ana yazılır.
- Uygulanan (24 Aralık 2026): Alarm oluştuğu ana yazılır. Saatten önceki telemetri hâlâ atılır.

**S5 · Saat hiç yok**
- İlk tasarım ve seçilen yöntem: `ts: 0`, sunucu kendi zamanını kullanır. Bağlantı yokken saklama yapılmaz.

**S6 · 10 dakikadan uzun kopukluk**
- İlk tasarım: En eski telemetri atılır, alarmlar kalır.
- Seçilen yöntem: Aynı. Panelde eksik veri gri şeritle ve "18 / 30" biçiminde görünür.

**S7 · Yeniden kalibrasyon**
- İlk tasarım: Eski noktalar yeni çizginin altında kalır.
- Seçilen yöntem: Her nokta kendi eşiğiyle çizilir; alarm tablosunda eşik ve bitiş sebebi görünür.

**S8 · Geçersiz okuma**
- İlk tasarım: Grafik aşım gösterir, alarm açılmaz, sebebi görünmez.
- Seçilen yöntem: Nokta "sensör arızası" işaretiyle çizilir.

**S9 · Eşiğe çok yakın değer**
- İlk tasarım: Nokta çizginin tam üstünde görünür.
- Seçilen yöntem: Grafikteki sayı, karşılaştırılan sayının tam aynısıdır.

**S10 · Sunucu kapalı**
- İlk tasarım: Alarm kaybolur.
- Seçilen yöntem: Alarm, broker'da sunucunun kalıcı oturumunda bekler.

**S11 · Yavaş ağ**
- İlk tasarım: Ana döngü bekleyebilir; saklanan telemetri saniyede 1 kayıtla gider.
- Seçilen yöntem: Ana döngü beklemez; yayın görevi bekler.


## 7. Uygulama sırası

Yapılabilecek iş paketleri, öncelik sırasıyla:

1. **Küçük ve yüksek öncelikli cihaz değişiklikleri:**
   - sıfırlanma sebebi (5.6),
   - kayıtlı kalibrasyonun PWM denetimi (5.4),
   - görev izleyicisi (5.5),
   - durum satırına en büyük boş blok (5.10).
   Demodan önce yapılması önerilir.
2. **Telemetri ve alarm yöntemi, cihaz tarafı:**
   - yuvarlanmış karşılaştırma,
   - ek alanlar,
   - alarm ölçümleri ve özeti,
   - durum yenileme,
   - `millis()` ile zaman,
   - son 30 saniyenin yeniden gönderilmesi.
3. **Sunucu:**
   - kalıcı oturum (5.2),
   - kopya ayıklama,
   - yeni kolonlar,
   - `state_refresh` kuralları,
   - eksik veri sayımı,
   - tutarlılık denetimi.
4. **Panel:** sarı ve kırmızı işaretler, basamaklı eşik, "veri yok" şeridi, alarm tablosunun yeni sütunları.
5. **Akımın alt sınırı (5.3), saat düzeltmesi (5.7), testlerin taşınması (5.14).**
6. **Gerçek sensörlerle:** kalibrasyon penceresi ve en küçük pay (5.8).


## 8. Doğrulanmamış bilgiler

- **`esp_mqtt_client_enqueue`'nun gecikmesi:** ESP-IDF v5.1.5 ile bildirilen hata kaydından alındı. Projenin kullandığı ESP-IDF 4.4'te aynı davranışın olduğu kaynak kodla denetlenmedi; çekirdek MQTT kütüphanesini derlenmiş olarak getiriyor. Yayın görevi her iki durumda da doğru çalışır.
- **ESP-IDF MQTT istemcisinin kendi kuyruğu:** Onaysız QoS 1 mesajlarını yeniden bağlanınca kendisi de gönderip göndermediği doğrulanmadı. Gönderirse alarm olayı iki kez gider; sunucu bunu zararsız işler.
- **Mosquitto ayrıntıları:** Kalıcı oturum ve `max_queued_messages` ayarının davranışı MQTT 3.1.1 kuralına göre yazıldı; projenin Mosquitto 2.1.4 kurulumunda denenmedi.
- **`adjtime`:** ESP-IDF 4.4'te bulunduğu hatırlanan bir bilgidir.
- **Kalibrasyon hesabı:** Bölüm 5.8'deki sayılar normal dağılım varsayımıyla yapılmış kendi hesabımdır; gerçek sensör verisiyle denenmedi.


## 9. Kaynaklar

Değerlendirme belgesinin 11. bölümündeki kaynaklara ek olarak:
- ESP-IDF hata kaydı #15458, "Message queued with esp_mqtt_client_enqueue() are delayed": https://github.com/espressif/esp-idf/issues/15458
- MQTT 5.0 OASIS standardı, bölüm 4.4 (yeniden gönderme yalnızca oturum korunarak yeniden bağlanınca): https://docs.oasis-open.org/mqtt/mqtt/v5.0/os/mqtt-v5.0-os.html
- Kurulu çekirdekte denetlenenler: `sdkconfig.h` içinde `CONFIG_MQTT_PROTOCOL_311` (istemci MQTT 3.1.1 kullanıyor) ve `mqtt_client.h` içindeki `esp_mqtt_client_publish` ile `esp_mqtt_client_enqueue` tanımları.
