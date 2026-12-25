# Telemetri ve Alarm Akışının Değerlendirmesi

- **Durum:** Değerlendirme ve öneri. Bu belgedeki değişiklikler henüz uygulanmadı. Eksik 5, 24 Aralık 2026'da burada önerilenden farklı bir yolla, yalnızca sunucuda giderildi. Eksik 3'ün alarmla ilgili kısmı aynı gün bölüm 5.6'da önerildiği gibi cihazda giderildi; telemetri kısmı uygulanmadı.
- **Tarih:** 21 Aralık 2026
- **Kimin için:** Yazılımı geliştirecek ya da inceleyecek kişiler.
- **Konu:** Cihazın sunucuya telemetri ve alarm bilgisini nasıl göndermesi gerektiği. Bu belge, `CIHAZ-YAZILIMI-MIMARISI.md` üzerine 20-21 Aralık'ta yapılan tartışmanın sonuçlarını, araştırma bulgularını ve önerilen değişiklikleri kaydeder.
- **Seçim (21 Aralık 2026):** Bu belgedeki seçenekler arasından seçim ve açık soruların cevabı `MIMARI-INCELEME.md` bölüm 3 ve 4'tedir. Oradaki seçimler:
  - Son 30 saniyenin yeniden gönderilmesi.
  - Periyodun 1 saniye kalması.
  - Akımda alt sınır alarmı.
  - Bu belgedeki özet kapsamı.
  - Süren alarmda geçici özet.
- **İlk tasarımla ilişkisi:** Proje sahibinin kararı: kod önce `CIHAZ-YAZILIMI-MIMARISI.md` belgesinin bugünkü hâline göre yazılır. Bu belgedeki değişiklikler, ilk tasarımla yapılan denemelerde bölüm 2'deki eksikler görülürse ya da proje sahibi karar verirse uygulanır.

Belgede kod satır numarasıyla değil, dosya, işlev ve bölüm adıyla anılır. "İlk tasarım" ifadesi `CIHAZ-YAZILIMI-MIMARISI.md` belgesini kasteder.


## 1. Kısa sonuç

- Alarm bilgisi için ayrı MQTT konusu (`iot26/p02/{id}/alarm`) **kalır**. Sunucunun alarmı telemetriden kendisinin hesaplaması önerilmez.
- Telemetriye, şartnamenin izin verdiği ek alanlar eklenir: o ölçümün karşılaştırıldığı eşikler, eşiği aşan kanallar ve alarmı süren kanallar. Panel bu alanlarla eşiği aşan noktaları sarı, alarm süresindeki noktaları kırmızı çizer ve eşik çizgisini her noktanın kendi eşiğinden basamaklı çizer.
- Alarm mesajları, alarmı başlatan ve bitiren ölçümleri ve alarm süresinin özetini (en düşük, ortalama, en yüksek, ölçüm sayısı) taşır. Telemetri kaybolsa da alarmın sebebi ve seyri alarm kaydından okunur.
- Cihaz her MQTT bağlantısında güncel alarm durumunu yeniden gönderir. Böylece cihaz alarm sürerken yeniden başlarsa sunucuda kapanmayan alarm kalmaz.
- Telemetri QoS 0 kalır. Telemetri periyodu için öneri 1 saniyenin korunması; karar proje sahibinde.
- Bu değişikliklerin hiçbiri şartnamedeki MQTT sözleşmesini bozmaz; hepsi ek alandır. Şartname 3.1: "Ek alanlar gelirse yok say."

Açık sorular bölüm 9'da.


## 2. İlk tasarımın bilinen eksikleri

Tartışmada ilk tasarımda ve bugünkü sunucuda aşağıdaki eksikler bulundu. Her birinin hangi denemede görüleceği ve hangi değişiklikle giderildiği yazılı. Bu denemeler yapılır ve sonuca göre değişiklik kararı verilir.

**Eksik 1 · Eşik çizgisi sonradan değişince alarm grafikte açıklanamaz**
- Ne olur: Panel eşik çizgisini 5 dakikalık pencerenin tamamında tek bir yatay çizgi olarak çiziyor. Değeri son gelen `calib` mesajından alıyor (`app.js`, `applyCalibration` işlevi ve grafiğin ikinci veri dizisi). Fan hızı 80'e çekilip akım 180 mA'den 240 mA'e çıkınca akım alarmı 187,7 mA eşiğiyle başlar. Ardından yeniden kalibrasyon yapılınca eşik yaklaşık 250 mA olur. Panel çizgiyi bütün pencerede 250'ye taşır. Alarmı başlatan 240 mA'lik noktalar çizginin altında görünür, alarm ise tabloda durur. Sıcaklık eşiği `set_threshold` ile değişince de aynı şey olur.
- Görüldüğü deneme: UD-05 (fan hızı ve yeniden kalibrasyon) ve UD-06 (sıcaklık eşiği ve kalıcılık). Deneme bittikten sonra grafiğe bakılır.
- Giderilmesi: bölüm 5.1 (her telemetri kendi eşiğini taşır) ve bölüm 6.3 (basamaklı eşik çizgisi, alarm tablosunda eşik sütunu).

**Eksik 2 · Değer eşiğin tam üstünde görünür ama alarm sayılmıştır**
- Ne olur: İlk tasarımın bölüm 8.4'üne göre eşik denetimi yuvarlanmamış değerle yapılır, telemetriye yuvarlanmış değer gider. Cihaz `187,74 > 187,7` diye aşım sayar; grafiğe `187.7` gider ve nokta çizginin tam üstünde görünür. Sunucudaki simülatörde de aynı durum var: `DeviceSimulator.cs` yuvarlanmamış değeri yuvarlanmış eşikle karşılaştırıyor.
- Görüldüğü deneme: Belirli bir deneme yok; değer eşiğe çok yakınken rastgele görülür.
- Giderilmesi: bölüm 5.2 (cihaz yuvarlanmış değeri karşılaştırır). Simülatör de aynı biçimde değişir.

**Eksik 3 · Saat alınmadan önce oluşan alarm yanlış zamana yazılır**
- Ne olur: Saat alınmadan önce oluşan alarm olayının `ts` değeri 0'dır. Sunucu `ts: 0` görünce kendi alış zamanını kullanır. Alarm, bağlantının kurulduğu ana yazılır; grafikte o an normal değerler vardır. Aynı süredeki telemetri de saklanmadığı için alarm hem verisiz hem yanlış zamanda görünür.
- Görüldüğü deneme: UD-15 adım A (önce kart açılır, bilgisayar 2 dakika sonra bağlanır) `device_mock_imbalance` hedefi ve `CLOCK_START_BOOT` ayarıyla yapılırsa.
- Giderilmesi: bölüm 5.6 (zaman açılıştan beri geçen süreyle tutulur, saat alınınca çevrilir).

**Eksik 4 · Bağlantı sessizce koptuğunda alarm gelir, o aralığın telemetrisi gelmez**
- Ne olur: Bilgisayarın Wi-Fi bağlantısı kesildiğinde ESP32 bunu hemen anlamaz. MQTT bağlantısının koptuğunu en geç keepalive süresinin 1,5 katı sonra, yani yaklaşık 22 saniyede fark eder. Bu sürede telemetri ve alarm mesajları kopmuş bağlantıya yazılır. Alarm olayı broker onayı gelene kadar alarm gönderim kuyruğunda kalır ve yeniden gönderilir. Telemetri kaydı ise ilk tasarımın bölüm 12.8'ine göre MQTT istemcisine verildiği anda saklama kuyruğundan silinir ve kaybolur.
- Görüldüğü deneme: UD-09 (bilgisayarın Wi-Fi bağlantısının kesilmesi) `device_mock_imbalance` hedefiyle, kesinti alarmın başlangıcına denk getirilerek.
- Giderilmesi: bölüm 5.4 (alarm mesajı kendi ölçümlerini taşır), bölüm 6.2 (eksik veri gösterimi). Kaybın kendisini azaltmak için bölüm 5.9 (açık soru).

**Eksik 5 · Cihaz alarm sürerken yeniden başlarsa sunucudaki alarm hiç kapanmaz**
- Ne olur: Alarm gönderim kuyruğu RAM'de tutulur. Cihaz alarm sürerken yeniden başlarsa kuyruk silinir, dedektörler sıfırlanır ve `end` olayı hiçbir zaman üretilmez. Sunucuda o alarm açık kalır.
- Görüldüğü deneme: İlk tasarımda bu deneme yok. Önerilen yeni deneme: `device_mock_imbalance` hedefiyle titreşim alarmı başladıktan sonra kartın RST düğmesine basılır. Beklenen hatalı sonuç: alarm panelde açık kalır.
- Giderilmesi: bölüm 5.5 (her bağlantıda alarm durumunun yeniden gönderilmesi).
- Durum (24 Aralık 2026): Sunucuda giderildi, cihaz yazılımı değişmedi. Sunucu, `seq` düşüşünden cihazın yeniden başladığını anlar ve eski alarmı "bitişi bilinmiyor" olarak kapatır. `seq` yetmezse cihazın 15 saniye alarm bildirmemesine bakar. Ayrıntı `../review/04-MESAJ-ISLEME.md` içinde, `CloseAlarmsWithLostEndAsync` bölümünde. Bilgisayarda gerçek cihaz koduyla denendi, kartta denenmedi.

**Eksik 6 · Sonradan gönderilen telemetri canlı veri gibi işlenebilir**
- Ne olur: Bağlantı geri gelince saklanmış telemetri saniyede 20 kayıtla gönderilir. Sunucu bu kayıtları canlı veri gibi işlerse paneldeki durum rozeti birkaç saniye boyunca eski durumları gösterir.
- Doğrulanmadı: Sunucunun telemetrideki `state` alanıyla rozeti nasıl güncellediği bu tartışmada kodda denetlenmedi. Bu bir hipotezdir.
- Görüldüğü deneme: UD-07 ya da UD-09, bağlantı geri geldiği anda panelin durum rozetine bakılarak.
- Giderilmesi: bölüm 5.7 (`hist` işareti).

**Eksik 7 · Geçersiz okumada grafik aşım gösterir, alarm açılmaz**
- Ne olur: İlk tasarımdaki karar 5'in önerilen seçeneğine göre geçersiz okumada son geçerli değer gönderilir, ama bu değer eşik dedektörüne verilmez. Son geçerli değer eşiğin üstündeyse grafikte aşım görünür, alarm açılmaz.
- Görüldüğü deneme: UD-14 (geçersiz sensör okuması), karar 5 önerilen seçenekle verilirse.
- Giderilmesi: panel `sensor_faults` alanındaki kanalların noktalarını ayrı işaretler (bölüm 6.1).
- Durum (24 Aralık 2026): giderildi. Arızalı sensörün değeri artık gönderilmiyor; panel grafikte boşluk bırakıyor ve "Sensör Arızası" uyarısı gösteriyor.

**Eksik 8 · Yeniden kalibrasyonla kapanan alarmın sebebi görünmez**
- Ne olur: `calibrate` komutu süren alarmları kapatır. Değer hâlâ eşiğin üstünde olabilir. Alarm tablosunda alarm bitmiş görünür ama neden bittiği yazmaz.
- Görüldüğü deneme: UD-05.
- Giderilmesi: `end` mesajına `reason` alanı (bölüm 5.4).


## 3. Tartışmanın sırası ve sonuçları

Bu bölüm, proje sahibinin sorduğu soruları ve her birinin sonucunu sırasıyla kaydeder.

**3.1 · Alarm için ayrı konu gerekli mi? Sunucu alarmı telemetriden çıkaramaz mı?**
- Soru: Eşikler senkronlanırsa cihaz ve sunucu aynı alarmı bulur. Alarm konusu kaldırılır, sunucu alarm durumunu telemetriden oluşturur.
- Sonuç: Önerilmedi. Sebepler:
  - Telemetri QoS 0 ile gider ve kaybolabilir. Alarm "art arda 3 ölçüm" kuralıyla başlar. Ortadaki paket kaybolursa sunucu iki ölçüm görür ve alarmı açmaz.
  - Sunucu, cihazın karşılaştırdığı değeri görmez (Eksik 2). Geçersiz okumada da farklı karar verir (Eksik 7).
  - Bağlanınca önce yeni `calib`, sonra eski saklanmış telemetri gider. Sunucu eski ölçümleri yeni eşikle değerlendirir.
  - Şartname eşik denetiminin cihazda yapılmasını istiyor ("Eşik kontrolü ESP32 üzerinde yapılır"); LED alarmı bağlantı yokken de çalışmalı. Sunucu aynı kuralı ikinci kez yazarsa kural iki yerde, iki dilde bulunur ve zamanla ayrışır.
  - Kazanç çok küçük: konu sayısı 5'ten 4'e iner. Alarm mesajları yalnızca alarm başlarken ve biterken gider.
  - Alarm konusu şartnamedeki sözleşmenin parçası; şartname "değiştirme, gerekiyorsa önce sor" diyor.

**3.2 · Panelde aşım görünmeden alarm gelirse ne olacak?**
- Soru: Kullanıcı alarmı görür, grafiğe bakar, aşım yoktur. Bu tutarsızlık nasıl yönetilecek?
- Sonuç: Bu tutarsızlık ilk tasarımda gerçekten oluşuyor. Sebepleri bölüm 2'deki Eksik 1, 2, 3 ve 4. Temel kural: her alarm kaydı, alarmın neden açıldığını kendisi göstermeli; grafiğin o anki görünümüne bağlı kalmamalı.

**3.3 · Her telemetriye alarm alanı eklensin; alarm kuyruğu, başlangıç ve bitiş kaldırılsın; eşik zamana bağlı parçalı çizilsin; periyot 5 saniye olsun**
- Proje sahibinin önerisi:
  - Her telemetri, o ölçümün alarmı tetikleyip tetiklemediğini söylesin.
  - Alarm gönderim kuyruğu ve başlangıç/bitiş olayları kaldırılsın; süre telemetrinin zaman damgalarından çıkar.
  - Eşiği aşan noktalar grafikte sarı işaretlensin; gürültü ile alarm başlangıcı ayrılsın.
  - Eşik çizgisi zamana bağlı, parçalı alt ve üst sınır olarak çizilsin; geçmiş kalibrasyonlara göre verilen kararlar kaybolmasın.
  - Telemetri periyodu 1 saniye yerine 5 saniye olsun.
- Sonuç:
  - **Her telemetride alarm durumu:** Kabul edildi, ek alan olarak (bölüm 5.1). Sunucu bu alanlarla alarmı hesaplamaz, cihazın her ölçüm için verdiği kararı okur. Bu yüzden 3.1'deki itirazlara takılmaz.
  - **Sarı ve kırmızı işaret:** Kabul edildi (bölüm 6.1).
  - **Parçalı eşik:** Kabul edildi, bir farkla: eşik kalibrasyon geçmişinden değil, her telemetrinin kendi taşıdığı eşikten çizilir (bölüm 5.1). Kalibrasyon geçmişinden çizilirse bağlanınca önce yeni `calib`, sonra eski telemetri gittiği için eski noktalar yanlış eşikle eşleşir.
  - **Alarm konusunun ve kuyruğunun kaldırılması:** Araştırmadan sonra önerilmedi (bölüm 4). Alarm konusu ve kuyruğu kalır.
  - **Alt ve üst sınır:** Açık soru (bölüm 9). Bugün yalnızca üst eşik var.
  - **5 saniyelik periyot:** Öneri 1 saniyenin korunması. Karar proje sahibinde (bölüm 5.8).

**3.4 · Telemetri QoS 1'e geçsin mi?**
- Soru: Alarm bilgisi telemetriye taşınınca telemetri de QoS 1 ile güvenceye alınsın.
- Sonuç: Önerilmedi. Sebepler bölüm 4'te: endüstri standardı ölçüm verisi için QoS 0 kullanıyor; QoS 1 temiz oturumda kopan bağlantıdaki mesajı kendiliğinden yeniden göndermiyor; QoS 1 aynı mesajın iki kez gelmesine yol açıyor. Bağlantı kopunca kaybolan telemetri sorunu bölüm 5.9'daki açık soruyla ele alınabilir.

**3.5 · Endüstride telemetri ve alarm nasıl kullanılıyor?**
- Proje sahibinin isteği: Standartların bu konudaki uygulaması araştırılsın ve kanıta dayalı bir mimari kararı verilsin.
- Sonuç: Bölüm 4.

**3.6 · Alarm gitti ama telemetri gitmedi; ya da veri sınırda göründüğü hâlde alarm oluştu. Bunlar nasıl ele alınacak?**
- Sonuç:
  - Alarm var, veri yok: Alarm mesajı kendi ölçümlerini taşır (bölüm 5.4); panel eksik veriyi açıkça gösterir (bölüm 6.2).
  - Veri sınırda, alarm var: Yuvarlama ve eşik çizgisi düzeltildikten sonra kalan farklar kuralın kendisinden gelir: alarm başlamadan önceki 2 ölçüm eşiğin üstündedir ama alarm yoktur (sarı); değer düştükten sonraki 2 ölçüm eşiğin altındadır ama alarm sürer (kırmızı), çünkü alarm 3 normal ölçümden sonra biter. Panel bunu açıklama satırında yazar (bölüm 6.1). Bunun dışındaki her fark yazılım hatasıdır ve sunucu tarafından loglanır (bölüm 6.4).

**3.7 · Alarm kaydına en yüksek, en düşük ve ortalama eklensin**
- Proje sahibinin önerisi: Bakım yapılırken alarmın ne kadar sürdüğü ve hangi seviyede seyrettiği görülsün.
- Sonuç: Kabul edildi. Değerleri cihaz hesaplar, çünkü cihaz her ölçümü görür; sunucu eksik telemetriden hesaplarsa en yüksek değer tam kaybolan aralıkta olabilir (bölüm 5.4). Kapsam ve süren alarmın gösterimi açık soru (bölüm 9).


## 4. Araştırma bulguları

Kaynaklar 21 Aralık 2026'da açılıp okundu. Sparkplug ve MQTT metinleri indirilip içinde arama yapıldı. Alıntılar kaynağın dilinde bırakıldı.

**4.1 · Ölçüm verisi ve alarm olayları ayrı tutulur**
- OPC UA Bölüm 9 (Alarms and Conditions), endüstriyel alarm standardı. Alarmlar "Condition" olarak tanımlanır ve durum değiştikçe olay bildirimi (Event) üretir: "Unlike the BaseEventType, Conditions are not transient." Ölçüm değerleri ayrı bir abonelikle izlenir (bölüm 4.10).
- Ignition, yaygın bir SCADA yazılımı. Ölçüm geçmişi (Tag History) ile alarm kaydı (Alarm Journal) ayrı sistemlerdir. Alarm kaydı her geçişi zaman damgasıyla saklar: "An event is a transition for an alarm between active, cleared, or acknowledged." Forumda bir cevap: "Tag History is separate from Alarming (and associated storing of alarm events via Alarm Journal)."
- Azure IoT: telemetri cihazın gönderdiği veridir ("Telemetry a device sends to a service"), özellikler cihazın sunucuyla eşitlediği durumdur ("Properties a device synchronizes with a service").

**4.2 · Ölçüm verisi QoS 0 ile gider**
- MQTT 5.0 standardı, QoS 0'ın açıklamasında örnek olarak ölçüm verisini veriyor: "This level could be used, for example, with ambient sensor data where it does not matter if an individual reading is lost as the next one will be published soon after."
- Sparkplug (Eclipse, endüstriyel MQTT standardı): "NDATA messages MUST be published with MQTT QoS equal to 0 and retain equal to false." DDATA için de aynı kural var. Kayıp `seq` alanıyla fark edilir; eksik mesaj belirli bir süre içinde gelmezse sunucu cihazdan bütün güncel değerleri yeniden göndermesini ister (Rebirth).

**4.3 · QoS 1 kopan bağlantıdaki mesajı kendiliğinden yeniden göndermez**
- MQTT 5.0, bölüm 4.4: "When a Client reconnects with Clean Start set to 0 and a session is present, both the Client and Server MUST resend any unacknowledged PUBLISH packets [...] This is the only circumstance where a Client or Server is REQUIRED to resend messages."
- Şartname ve ilk tasarım temiz oturum kullanıyor (ilk tasarım bölüm 12.3, `disable_clean_session: 0`). Bu durumda QoS 1 tek başına kopan bağlantıdaki mesajı kurtarmaz; uygulamanın kendi kuyruğu gerekir. İlk tasarımdaki alarm gönderim kuyruğunun gerekçesi budur.
- MQTT 5.0, bölüm 4.3.2: "After it has sent a PUBACK packet the receiver MUST treat any incoming PUBLISH packet that contains the same Packet Identifier as being a new Application Message, irrespective of the setting of its DUP flag." Yani QoS 1'de aynı mesaj iki kez gelebilir.
- MQTT 5.0, bölüm 4.6: Sıra yalnızca aynı konu ve aynı QoS içinde garanti edilir ("Application Messages in that Topic from the same Client and at the same QoS").

**4.4 · Bağlantı kurulunca güncel alarm durumu yeniden gönderilir**
- OPC UA Bölüm 9, 4.5: "Clients are not informed of currently Active Alarms until a new state change occurs." Bu yüzden istemci bağlanınca ve bağlantı kesintilerinden sonra `ConditionRefresh` yöntemini çağırır; sunucu süren alarmları yeniden gönderir. Bölüm 5.5.7: "A Client would typically invoke this Method when it initially connects to a Server and following any situations, such as communication disruptions..."

**4.5 · Alarm durumu ölçümlerin yanında zaman serisi olarak da tutulabilir**
- Prometheus: "For pending and firing alerts, Prometheus also stores synthetic time series of the form `ALERTS{alertname="<alert name>", alertstate="<pending or firing>", ...}`. The sample value is set to 1 as long as the alert is in the indicated active (pending or firing) state."
- Prometheus alarmı sunucuda hesaplıyor. Bizim şartname eşik denetimini cihaza veriyor. Bu yüzden Prometheus'tan yalnızca alarm durumunun ölçümlerin yanında kaydedilmesi örnek alındı (bölüm 5.1).

**4.6 · Sonradan gönderilen veri işaretlenir, zaman damgası ölçüm anıdır**
- Sparkplug, `is_historical` alanı: "In some cases, it may be desirable to send metrics after they were acquired from a device or Edge Node. This can be done for batching, store and forward, or sending local backup data during network communication loses. This flag denotes that the message should not be considered a real time/current value."
- Sparkplug, ölçüm zaman damgası: "Timestamp associated with data acquisition time".

**4.7 · Alarm başlama ve bitme gecikmesi**
- OPC UA Bölüm 9, B.1.5 (OnDelay örneği): "the value has to be above the alarm threshold for the duration of OnDelay". OffDelay: "it will keep a Value in alarm even if it drops below a limit, but only very briefly."
- Bizim "art arda 3 ölçüm aşarsa başlar, art arda 3 ölçüm normal kalırsa biter" kuralı bunun karşılığıdır. Değerin eşiğin altına inip alarmın sürmesi bu yüzden normaldir.

**4.8 · Periyot**
- Kaynaklarda ölçüm periyodu için bir kural bulunamadı.
- Sparkplug periyodik gönderim yerine yalnızca değer değişince göndermeyi öneriyor: "as a general rule periodic publishing should not be used." Ama bu, cihazın oturum durumunun doğum ve ölüm mesajlarıyla (NBIRTH, NDEATH) takip edilmesine dayanıyor. Bizim sunucu ise cihazın çevrimdışı olduğunu sessizlikten anlıyor (10 saniye mesaj gelmezse).


## 5. Önerilen değişiklikler: cihaz ve mesajlar

**5.1 · Telemetriye ek alanlar**
- Eklenen alanlar:
  - `limits`: bu ölçümün karşılaştırıldığı eşikler, kanal başına.
  - `above`: bu ölçümde eşiği aşan kanallar.
  - `alarm`: bu ölçümün sonunda alarmı süren kanallar.
  - `hist`: kayıt bağlantı yokken saklanıp sonradan gönderildiyse `true` (bölüm 5.7). Canlı kayıtta alan yazılmaz.
  - `sensor_faults`: geçersiz okunan kanallar (ilk tasarımdaki karar 5'in önerisi).
- Örnek:
  ```json
  {"seq":1234,"ts":1797788891605,"vib_rms_g":0.0421,"current_ma":187.8,"temp_c":31.62,"pwm":60,"state":"warning",
   "limits":{"vib":0.0472,"current":187.7,"temp":50},"above":["current"],"alarm":[]}
  ```
- Boyut yaklaşık 200-230 bayt; 512 baytlık tampona sığar.
- Değerler aynı ondalık sayısıyla yazılır: titreşim 4, akım 1, sıcaklık 2 ondalık (ilk tasarım bölüm 8.4).
- Kural iki yerde tek: kararı cihaz verir. Sunucu bu alanları yalnızca gösterir ve saklar, kendi hesabını yapmaz.
- Saklama kuyruğundaki `TelemetryRecord` yapısına üç eşik (float) ve kanal bitleri eklenir. Kayıt başına yaklaşık 32 bayttan yaklaşık 48 bayta çıkar; 600 kayıt yaklaşık 29 KB eder. Boş bellek uygulamada ölçülmeli.

**5.2 · Cihaz yuvarlanmış değeri karşılaştırır**
- Ölçüm, eşik dedektörüne verilmeden önce gönderileceği ondalık sayısına yuvarlanır. Kalibrasyonla hesaplanan eşik de aynı ondalığa yuvarlanır.
- Sonuç: Grafikteki sayı ve eşik, cihazın karşılaştırdığı sayıların tam aynısıdır. Eşiğe eşit bir değer hiçbir zaman aşım sayılmaz (kural "büyükse").
- Akımda 0,1 mA çözünürlük kaybı, ±50 mA'lik gürültünün yanında önemsizdir.
- İlk tasarımdaki "cihaz simülatörle aynı davranır" kuralı yüzünden simülatör de aynı biçimde değişir.
- Değişen yer: ilk tasarım bölüm 8.4 ("eşik denetimi yuvarlanmamış değerle çalışır" cümlesi).

**5.3 · Alarm konusu ve alarm gönderim kuyruğu kalır**
- `iot26/p02/{id}/alarm`, QoS 1, retain kapalı. İlk tasarımdaki `AlarmOutbox` (16 olay, broker onayıyla silme) aynen kalır.
- Gerekçe: bölüm 4.1 ve 4.3.

**5.4 · Alarm mesajına ölçümler, özet ve sebep eklenir**
- `start` mesajına alarmı başlatan 3 ölçüm eklenir (`samples`).
- `end` mesajına şunlar eklenir:
  - alarmı bitiren 3 ölçüm (`samples`),
  - alarm süresinin özeti (`summary`),
  - bitişin sebebi (`reason`): `normal` (3 normal ölçüm), `recalibration` (kalibrasyon komutu) ya da `state_refresh` (bölüm 5.5).
- Örnek `end` mesajı:
  ```json
  {"ts":1797788951605,"type":"current","event":"end","value":185.2,"threshold":187.7,"reason":"normal",
   "samples":[{"ts":1797788949605,"v":186.1},{"ts":1797788950605,"v":185.9},{"ts":1797788951605,"v":185.2}],
   "summary":{"from":1797788889605,"to":1797788950605,"n":61,"above_n":58,"invalid_n":0,
              "min":186.9,"avg":195.4,"max":201.3,"threshold_at_start":187.7,"threshold_at_end":187.7}}
  ```
- Özetin alanları:
  - `from`, `to`: özetin kapsadığı ilk ve son ölçümün zamanı.
  - `n`: özetteki geçerli ölçüm sayısı.
  - `above_n`: bunlardan eşiğin üstünde olanların sayısı. "Alarm 60 saniye sürdü, değer 58 saniye eşiğin üstündeydi" bilgisini verir.
  - `invalid_n`: alarm süresindeki geçersiz okuma sayısı. Geçersiz okumalar özete katılmaz.
  - `min`, `avg`, `max`: en düşük, ortalama ve en yüksek değer.
  - `threshold_at_start`, `threshold_at_end`: alarmın başındaki ve sonundaki eşik. Yalnızca sıcaklıkta farklı olabilir, çünkü sıcaklık eşiği alarm sürerken `set_threshold` ile değişebilir.
- Özetin kapsamı (önerilen, onay bekliyor): alarmı başlatan 3 ölçümün ilkinden, alarmı bitiren ölçümden bir öncekine kadar. Başlangıçtaki 3 aşım ve sondaki 2 normal ölçüm dahildir; alarmı bitiren 3. normal ölçüm dahil değildir.
- Cihaz bunun için kanal başına dört değer biriktirir: toplam, sayı, en düşük, en yüksek. Hesap `lib/device_logic/` içinde yeni bir saf C++ dosyasında yazılır (örneğin `alarm_summary.h/.cpp`) ve bilgisayarda birim testiyle sınanır.
- `AlarmEvent` yapısı (ilk tasarım bölüm 12.6) ölçümleri ve özeti taşıyacak biçimde büyür.
- Mesaj boyutu yaklaşık 370-400 bayt. 512 baytlık sınıra yakın olduğu için uygulamada ölçülmeli; gerekirse `PAYLOAD_BUFFER_SIZE` ve `MQTT_BUFFER_SIZE` 1024 yapılır.
- Sunucu bugün bu alanları yok sayar: `Iot26.Contracts/Json.cs` içindeki `Json.Options` bilinmeyen alanlar için ayar içermiyor; System.Text.Json varsayılan olarak bilinmeyen alanları atlar. Saklamak için sunucu değişikliği gerekir (bölüm 6).

**5.5 · Her bağlantıda alarm durumu yeniden gönderilir**
- Ne zaman: Her MQTT bağlantısında, alarm gönderim kuyruğu tamamen boşaldıktan ve broker son olayı onayladıktan sonra.
- Ne gönderilir: Her kanal için güncel durum `alarm` konusuna gider:
  - Alarm sürüyorsa `start` (o anki değer ve eşikle).
  - Alarm sürmüyorsa `end`, `reason: "state_refresh"`, özetsiz.
- Sunucunun buna davranışı kodda denetlendi (`IngestService`):
  - İkinci `start` yeni alarm açmaz, yalnızca tepe değeri günceller (`OpenOrRaisePeakAsync`).
  - Açık alarm yokken gelen `end` hiçbir şeyi değiştirmez (`CloseOpenAsync` boş döner, sunucu bir log satırı yazar).
- Sonuç: Cihaz alarm sürerken yeniden başlarsa (Eksik 5) sunucudaki açık alarm ilk bağlantıda kapanır. Bitiş zamanı gerçek bitiş değil, yeniden bağlanma anıdır; sunucu bunu bölüm 6.5'teki notla işaretler.
- Not (24 Aralık 2026): Eksik 5 sunucuda giderildiği için eski alarmın kapanması artık bu bölüme bağlı değil. Kalan yararı, sunucu kapalıyken başlamış bir alarmın sonradan öğrenilmesidir. Bu bölüm uygulanırsa yeniden gönderilen `start`, o anki zamanı değil alarmın ilk başlangıç zamanını taşımalıdır; sunucu artık daha yeni zamanlı bir `start` mesajını yeni alarm sayar.
- Sıra: Alarm olayları ve durum mesajları aynı konuda ve aynı QoS ile gittiği için MQTT sırayı korur (bölüm 4.3).
- Gerekçe: bölüm 4.4.

**5.6 · Zaman açılıştan beri geçen süreyle tutulur**
- Alarm olayı ve saklanan telemetri kaydı, oluştukları anı `ts` yerine `millis()` olarak saklar.
- Saat alındığında (ya da kayıt oluşurken saat zaten alınmışsa) her kayıt bir kez epoch zamanına çevrilir ve sabitlenir:
  ```
  ts = simdiki_epoch_ms - (simdiki_millis - kayit_millis)
  ```
- Çevirme bir kez yapılır. Gönderirken yeniden hesaplanmaz; aksi hâlde iki gönderim arasında saat düzeltilirse aynı kaydın iki kopyası farklı `ts` taşır.
- `millis()` açılıştan beri kesintisiz arttığı için hesap doğrudur. Sunucu bulma görevi saati MQTT bağlantısından önce aldığı için gönderim anında saat neredeyse her zaman hazırdır.
- Sonuç: Saatten önce oluşan alarm doğru zamana yazılır (Eksik 3). Saatten önceki telemetri artık atılmak zorunda kalmaz; o da saklanabilir. `ts: 0` yalnızca sunucudan hiç saat alınamadığında gider (UD-10).
- Değişen yerler: ilk tasarım bölüm 12.2 (`epochMillisOrZero`), 12.4 (`seq` ve atılan telemetri), 12.8 (saat yoksa atılır kuralı).

**5.7 · Sonradan gönderilen telemetri işaretlenir**
- Saklama kuyruğundan gönderilen her kayda `"hist":true` yazılır.
- Sunucu bu kayıtları kaydeder ve grafiğe yerleştirir, ama paneldeki anlık durum rozetini bu kayıtlarla değiştirmez.
- Gerekçe: bölüm 4.6.

**5.8 · Telemetri periyodu (karar bekliyor)**
- Öneri: 1 saniye kalır. Bu öneri belgeyi yazanın çıkarımıdır; bir kaynağa dayanmaz.
- 5 saniyeye geçilirse:
  - İvme örneklemesi yine 2 ms'de bir olur. Değişen şey penceredir: RMS ve ortalama 5 saniyelik pencerede hesaplanır, eşik denetimi ve gönderim 5 saniyede bir yapılır. Böylece "grafikteki nokta, cihazın karşılaştırdığı değerdir" kuralı korunur.
  - Alarm 3 saniye yerine 15 saniyede başlar ve 15 saniyede biter.
  - Kalibrasyon 10 pencere olduğu için 50 saniye sürer. Kalibrasyon da 5 saniyelik pencereyle yapılmalıdır; 1 saniyelik pencerelerden çıkan standart sapma 5 saniyelik pencerelere uymaz.
  - Sunucu 10 saniye mesaj gelmeyen cihazı çevrimdışı sayıyor; tek bir kayıp paket sahte çevrimdışı alarmı açar. `Monitor__OfflineAfterSeconds` ayarı en az 20 yapılmalı (kod değişikliği gerekmez).
  - Saklama kuyruğu 600 kayıtla 10 dakika değil 50 dakika tutar.
  - Simülatör de 5 saniyeye geçmelidir.
  - Şartnamedeki "Her 1 sn ölçüm" maddesinden sapılır.
- Kazanç: trafik saniyede yaklaşık 120 bayttan yaklaşık 24 bayta iner.

**5.9 · Kopan bağlantıdaki telemetrinin yeniden gönderilmesi (açık soru)**
- Ne yapılır: Telemetri kaydı gönderilince saklama kuyruğundan hemen silinmez; son 30 saniyenin kayıtları tutulur. Bu süre, bağlantının koptuğunun fark edilme süresini (yaklaşık 22 saniye) kapsar. Yeniden bağlanınca bu kayıtlar `hist` işaretiyle tekrar gönderilir.
- Sunucu, aynı cihazdan aynı `ts` ile gelen ikinci kaydı atar. Bunun için sunucudaki `ix_tel_dev_ts` dizini tekil yapılır.
- Sonuç: Eksik 4'teki kayıp tamamen kapanır; QoS 1'in sağlayacağını şartnameden sapmadan sağlar.
- Bedeli: cihazda biraz daha kod, sunucuda tekil dizin ve kopya ayıklama.

**5.10 · Telemetri QoS 1'e geçmez**
- Gerekçe: bölüm 4.2 ve 4.3.
- Kaybolan telemetriyi sunucu `seq` ile zaten görüyor ve logluyor. Panel o aralığı boşluk olarak gösterir (bölüm 6.2). Boşluk bir tutarsızlık değil, "bu aralıkta veri yok" bilgisidir.


## 6. Önerilen değişiklikler: sunucu, panel ve simülatör

Bunlar sunucu deposunda yapılacak işlerdir. Kod değişince `review/` klasöründeki ilgili inceleme belgeleri de güncellenmelidir.

**6.1 · Panel: noktaların işaretlenmesi**
- Eşiği aşan ama alarmı sürmeyen nokta sarı, alarmı süren nokta kırmızı çizilir (`above` ve `alarm` alanlarından).
- Geçersiz okunan kanalın noktası ayrı bir işaretle çizilir (`sensor_faults`).
- Alarm mesajındaki ölçümler (`samples`) grafikte ayrı bir işaretle, "alarm kaydından" diye çizilir. Aynı `ts` ile telemetri noktası varsa ikisi üst üste düşer.
- Grafiğin altına açıklama satırı yazılır: "Sarı: eşik aşıldı, alarm için art arda 3 aşım gerekir. Kırmızı: alarm sürüyor; değer eşiğin altına inse de alarm 3 normal ölçümden sonra biter."

**6.2 · Panel ve sunucu: eksik verinin gösterilmesi**
- Sunucu, her alarm için alarm süresince kaç ölçüm beklendiğini (süre ÷ periyot) ve kaç ölçüm geldiğini sayar.
- Alarm tablosunda "Ölçüm verisi: 18 / 30" biçiminde yazılır.
- Grafikte telemetrinin olmadığı aralık gri bir şeritle "veri yok" diye işaretlenir.

**6.3 · Panel: eşik çizgisi ve alarm tablosu**
- Eşik çizgisi her noktanın `limits` değerinden basamaklı çizilir. `limits` alanı olmayan eski kayıtlarda bugünkü gibi son `calib` değeri kullanılır.
- Alarm tablosuna şu sütunlar eklenir: Eşik, En düşük, Ortalama, En yüksek, Eşik üstünde geçen süre, Ölçüm verisi, Bitiş sebebi.
- Sunucu her alarmın eşiğini bugün de saklıyor (`alarms.threshold` kolonu) ve API bu alanı döndürüyor; panel bugün göstermiyor.
- Süren alarmda özet yoktur, çünkü özet `end` ile gelir. Önerilen (onay bekliyor): Alarm sürerken panel özeti gelen telemetriden hesaplar ve "geçici, eksik veri olabilir" diye işaretler. Alarm bitince cihazın özeti bunun yerine geçer.

**6.4 · Sunucu: tutarlılık denetimi**
- Her `start` geldiğinde sunucu, mesajdaki 3 ölçümü aynı `ts` değerine sahip telemetriyle karşılaştırır:
  - Telemetri gelmişse değer aynı olmalı ve o kanal `above` alanında bulunmalı.
  - Telemetri gelmemişse bu eksik veridir (bölüm 6.2).
  - Telemetri gelmiş ama değer ya da `above` tutmuyorsa bu bir yazılım hatasıdır. Sunucu "alarm ile telemetri tutarsız" uyarısı loglar.
- Telemetri alarmdan sonra gelebileceği için (farklı konular, sıra garantisi yok) denetim alarmdan bir süre sonra (örneğin 30 saniye) yapılmalıdır.

**6.5 · Sunucu: saklama ve kayıt**
- Telemetri tablosuna `limits`, `above`, `alarm`, `hist`, `sensor_faults` için kolonlar eklenir (EF migration).
- Alarm tablosuna `samples`, özet alanları ve `reason` için kolonlar eklenir. Alarm bitince `peak_value` cihazın `max` değeriyle değiştirilir.
- `reason: "state_refresh"` ile gelen ve açık alarm bulamayan `end` için sunucu uyarı yazmaz; bu beklenen bir durumdur.
- `state_refresh` ile kapanan alarm, `seq` düşüşü de görüldüyse "cihaz yeniden başladı, bitiş zamanı yaklaşık" notunu alır.
- `hist` işaretli kayıtlar anlık durumu (rozet) değiştirmez.
- Bölüm 5.9 kabul edilirse `ix_tel_dev_ts` dizini tekil yapılır ve aynı (cihaz, ts) ile gelen kayıt atılır.
- Bölüm 5.8'de 5 saniye seçilirse `Monitor__OfflineAfterSeconds` en az 20 yapılır.

**6.6 · Simülatör**
- Yuvarlanmış değeri yuvarlanmış eşikle karşılaştırır (bölüm 5.2).
- Telemetriye ve alarm mesajlarına aynı ek alanları yazar.
- Bölüm 5.8'de 5 saniye seçilirse periyodu ve kalibrasyon penceresi değişir.


## 7. İlk tasarımda değişecek bölümler

Değişiklikler uygulanmaya karar verilirse `CIHAZ-YAZILIMI-MIMARISI.md` içinde şu bölümler güncellenir:
- Bölüm 2.1 (Konular): telemetri ve alarm mesajlarının ek alanları.
- Bölüm 4.1 (Bir saniyede olanlar): yuvarlanmış karşılaştırma, kayıtların `millis()` ile saklanması.
- Bölüm 4.3 (Bağlantının kurulması) adım 8: bağlanınca alarm durumunun yeniden gönderilmesi.
- Bölüm 8.4 (Gönderilen sayıların yuvarlanması): yuvarlanmış değerle karşılaştırma.
- Bölüm 9.1 ve 9.2: dedektöre yuvarlanmış değer verilmesi, eşiğin yuvarlanması, alarm özetinin biriktirilmesi.
- Bölüm 12.2 (Saat ve `ts`): `millis()` ile saklama ve bir kez çevirme.
- Bölüm 12.4 (Mesajların gönderilme kuralları): durum yenileme, gönderim sırası.
- Bölüm 12.5 (JSON): yeni alanlar, tampon boyutu.
- Bölüm 12.6 (Alarm gönderim kuyruğu): `AlarmEvent` yapısının büyümesi.
- Bölüm 12.8 (Telemetri saklama kuyruğu): `hist`, `TelemetryRecord` boyutu, saatten önceki kayıtların saklanması, bölüm 5.9 kabul edilirse son 30 saniyenin tutulması.
- Bölüm 14.3 (sayısal ayarlar): yeni sabitler.
- Bölüm 17 (Test ve doğrulama): yeni birim testleri (alarm özeti, `millis` çevirme, yuvarlanmış karşılaştırma) ve Eksik 5 için yeni deneme.
- Bölüm 19 (Kararlar): bu belgedeki kararlar.
- Bölüm 21 (Sunucu tarafında yapılacak işler): bölüm 6.


## 8. Ne zaman uygulanır

Proje sahibinin kararıyla kod önce ilk tasarıma göre yazılır. Sonra bölüm 2'deki eksiklerin denemeleri yapılır. Bir eksik görülür ve demo için önemli bulunursa ilgili değişiklik uygulanır.

Değişiklikler birbirine bağlıdır. Birlikte uygulanması gerekenler:
- Bölüm 5.1 (telemetri ek alanları) ile bölüm 6.1 ve 6.3 (panel).
- Bölüm 5.4 (alarm ölçümleri ve özeti) ile bölüm 6.2, 6.3 ve 6.5.
- Bölüm 5.5 (durum yenileme) ile bölüm 6.5'teki `state_refresh` maddeleri.
- Bölüm 5.2 (yuvarlama) ile bölüm 6.6 (simülatör).

Tek başına uygulanabilenler: bölüm 5.6 (`millis` ile zaman), bölüm 5.7 (`hist`, sunucuda rozet kuralıyla birlikte).


## 9. Açık sorular

1. **Alt sınır:** Alt sınır da alarm üretsin mi (örneğin akım `ortalama - 3σ` altına düşerse; fan durursa ya da kablo koparsa yakalanır), yoksa yalnızca grafikte normal bandın alt kenarı olarak mı görünsün? Birinci seçenek alarm kuralını, alarm türlerini ve sunucudaki denetimi değiştirir.
2. **Telemetri periyodu:** 1 saniye mi, 5 saniye mi (bölüm 5.8)?
3. **Kopan bağlantıdaki telemetri:** Son 30 saniyenin tutulup yeniden gönderilmesi (bölüm 5.9) yapılsın mı?
4. **Alarm özetinin kapsamı:** Bölüm 5.4'teki önerilen kapsam uygun mu?
5. **Süren alarmda geçici özet:** Bölüm 6.3'teki geçici özet gösterilsin mi?
6. **Şartname:** Bu belgedeki öneriler şartnameden sapmıyor. 5 saniye seçilirse "Her 1 sn ölçüm" maddesinden sapılır; şartnamenin sahibinden onay gerekir mi?


## 10. Doğrulanmamış bilgiler

- **ISA-18.2 / IEC 62682:** Standardın metni ücretli. Siemens'in ISA-18.2 belgesi indirildi ama metni çıkarılamadı. Alarm tanımı ("operatörün yanıt vermesini gerektiren gösterge") yalnızca arama özetinde görüldü. Bu belgedeki alarm gecikmesi bilgisi OPC UA'nın örneğine dayanıyor.
- **Sparkplug sürümü:** Metin GitHub'daki `master` dalından okundu; `v3.0.0` etiketiyle karşılaştırılmadı.
- **ESP-IDF MQTT istemcisi:** ESP-IDF 4.4'teki istemcinin varsayılan olarak MQTT 3.1.1 kullandığı varsayıldı. Alıntılar MQTT 5.0 metninden. İstemcinin kendi kuyruğundaki onaysız mesajları yeniden bağlanınca gönderip göndermediği doğrulanmadı (ilk tasarım bölüm 20'de de açık).
- **Sunucunun rozeti telemetriyle güncellemesi:** Eksik 6 bir hipotezdir; sunucu kodunda denetlenmedi.
- **Bağlantı kopmasının fark edilme süresi:** Keepalive süresinin 1,5 katı (yaklaşık 22 saniye) olduğu MQTT kuralından çıkarıldı; kartta ölçülmedi.
- **Mesaj boyutları:** Tahmindir; uygulamada `serializeJson` dönüş değeriyle ölçülmeli.


## 11. Kaynaklar

- OPC UA Bölüm 9, 4.5 Condition state synchronization: https://reference.opcfoundation.org/Core/docs/Part9/4.5
- OPC UA Bölüm 9, 5.5 Condition Model: https://reference.opcfoundation.org/Core/Part9/v105/docs/5.5
- OPC UA Bölüm 9, B.1.5 OnDelay ve OffDelay örneği: https://reference.opcfoundation.org/specs/OPC-10000-9/b-1-5
- MQTT 5.0 OASIS standardı (bölüm 1, 3.1.2.4, 4.3.2, 4.4, 4.6): https://docs.oasis-open.org/mqtt/mqtt/v5.0/os/mqtt-v5.0-os.html
- Sparkplug kaynak metni (bölüm 2, 4, 5, 6): https://github.com/eclipse-sparkplug/sparkplug/tree/master/specification/src/main/asciidoc/chapters
- Prometheus alerting rules: https://prometheus.io/docs/prometheus/latest/configuration/alerting_rules/
- Ignition Alarm Journal: https://docs.inductiveautomation.com/docs/8.1/platform/alarming/alarm-journal
- Ignition forumu, Alarm Journal ve Tag History: https://forum.inductiveautomation.com/t/question-about-alarm-journal-vs-tag-history/89006
- Azure IoT telemetry, property ve command: https://learn.microsoft.com/azure/iot/concepts-message-payloads
- Metni okunamayan kaynak: Siemens, ISA-18.2 alarm yönetimi belgesi: https://support.industry.siemens.com/cs/attachments/109772836/WP_Alarm_Management_ISA_18.pdf
