# 09. Web Paneli: `src/Iot26.Server/wwwroot/`

Tek sayfalık, çatısız (framework kullanılmayan) bir paneldir. Üç dosya vardır:

- `index.html`: sayfanın yapısı.
- `style.css`: görünüm, açık ve koyu tema.
- `app.js`: veriyi yükleyen, grafikleri çizen ve komut gönderen kod.

Grafikler için Chart.js 4.4.1 kullanılır. Kütüphane sunucunun kendi dosyaları arasındadır ve panel internet olmadan çalışır:
- `wwwroot/lib/chart.js/chart.umd.js`: npm paketindeki `dist/chart.umd.js` dosyasının değiştirilmemiş kopyası (205 125 bayt). Paket npm deposundan indirildi ve deponun verdiği SHA-512 bütünlük özetiyle doğrulandı.
- `wwwroot/lib/chart.js/LICENSE.md`: kütüphanenin MIT lisansı.

İlk sürümde kütüphane `cdn.jsdelivr.net` adresinden yükleniyordu. 20 Aralık 2026'da yerel dosyaya alındı, çünkü demo internet olmayan bir ağda yapılacak. İnternet yokken eski hâliyle deneme yapıldı: Chart.js inmedi, `app.js` `const charts = { ... }` satırında "Chart is not defined" hatasıyla durdu ve dosyanın sonundaki `start()` hiç çalışmadı. Sonuç olarak cihaz listesi, alarmlar ve düğmeler de çalışmadı; sorun yalnızca grafiklerle sınırlı değildi.


## `index.html`: sayfanın bölümleri

Sayfa göreve göre gruplandı:

- **Üst bar:** Projenin adı (tıklanınca eMuderris sitesindeki proje başlığını yeni sekmede açar; internet ister), altında projede çalışanlar, cihaz seçici (`#device-select`), büyük durum rozeti (`#status-badge`), iki bağlantı göstergesi (`#mqtt-indicator`, `#live-indicator`).
- **Sensör arızası uyarısı** (`#sensor-fault-notice`): Üst barın altında, yalnızca bir sensör ölçüm vermediğinde görünen kırmızı şerit. Hangi sensörlerin arızalı olduğunu yazar.
- **Çevrimdışı bildirimi** (`#offline-notice`): Aynı yerde, yalnızca cihaz çevrimdışıyken görünen gri şerit. Son ölçümün ne zaman alındığını yazar.
- **Zaman aralığı (sol sütunun başında):** **Canlı**, **1 Saat**, **6 Saat**, **24 Saat**, **7 Gün** düğmeleri; Başlangıç ve Bitiş kutuları ile **Göster**; **Önceki**, **Sonraki** ve **Uzaklaş**. Altındaki satır grafiklerin neyi gösterdiğini yazar.
- **Ölçümler (sol sütun):** Titreşim, Akım, Sıcaklık için üç kart. Her kartta başlık, anlık değer (`#reading-vib` gibi) ve bir grafik (`#chart-vib` gibi).
- **Kontroller (sağ sütun):** **Kalibre Et** düğmesi, Motor Hızı (PWM) kaydırıcısı, Sıcaklık Eşiği girişi ve **Uygula** düğmesi. Her kontrolün altında ne yaptığını anlatan kısa bir not.
- **Aktif Alarmlar (sağ sütun):** Bitişi gelmemiş alarmların listesi.
- **Son Alarmlar (alt):** Son 20 alarmın tablosu. Bir zaman aralığı seçiliyse o aralıktaki alarmları gösterir ve başlığı "Seçilen Aralıktaki Alarmlar" olur. Sütunlar: Tür, Başlangıç, Bitiş, Süre, Tepe Değer. Başlangıç saatine tıklanınca grafikler o alarmın olduğu aralığı gösterir.
- **Bildirim alanı** (`#toast-area`): Komut sonucu gibi kısa mesajlar sağ altta 4 saniye görünür.


## `style.css`

- Bütün renkler `:root` içinde değişken olarak tanımlı (`--normal`, `--warning`, `--alarm` gibi).
- İşletim sistemi koyu temadaysa `@media (prefers-color-scheme: dark)` bloğu renkleri değiştirir.
- Rozet renkleri: Normal yeşil, Uyarı turuncu, Alarm kırmızı, Çevrimdışı gri, Kalibrasyon mavi.
- Yerleşim CSS Grid ile yapıldı. 900 pikselden dar ekranda tek sütuna geçer ve kontroller en üste çıkar.


## `app.js`

Dosya bölümlere ayrıldı. Her bölümün başında bir yorum satırı var.

### Sabitler ve durum

- `WINDOW_MS`: canlı görünümde gösterilen süre, 5 dakika.
- `MAX_POINTS`: canlı görünümde grafik başına en fazla 300 nokta.
- `MAX_LINE_GAP_MS`: iki ölçüm arasında 3 saniyeden uzun süre veri yoksa grafik çizgisi kesilir.
- `OFFLINE_NOTICE_AFTER_MS`: çevrimdışı bildirimi son ölçümden 10 saniye sonra görünür. Birkaç saniyelik kopmalarda bildirim görünüp kaybolmaz ve sayfa aşağı yukarı oynamaz.
- `ZOOM_FACTOR`, `MIN_RANGE_MS`, `ALARM_MARGIN_MS`: geçmiş görünümünde yakınlaşma katsayısı (5), en kısa aralık (1 dakika) ve bir alarm açılınca iki yanında gösterilen süre (1 dakika).
- `HEALTH_POLL_MS`: MQTT göstergesinin yenilenme aralığı, 5 saniye.
- `ALARM_TYPE_NAMES`: alarm türlerinin Türkçe adları (`vibration` için "Titreşim" gibi).
- `STATE_BADGES`: cihaz durumuna göre rozet metni ve CSS sınıfı.
- `panel` nesnesi: seçili cihaz kimliği (`deviceId`), cihaz listesi (`devices`, bir `Map`), son telemetrideki durum (`lastState`), son ölçümün zamanı (`lastMeasurementAt`), seçili geçmiş aralığı (`range`; `null` ise canlı görünüm).
- `elements` nesnesi: sayfadaki öğelere bir kez alınmış başvurular.

### Grafikler

- **`createChart(canvasId, label, unit, colorVar, decimals)`:** Bir Chart.js çizgi grafiği oluşturur. Dört veri dizisi vardır: ölçüm çizgisi, kırmızı kesikli eşik çizgisi, en düşük ve en yüksek değerler. Son ikisinin arası açık renkle boyanır ve yalnızca uzun bir geçmiş aralığında doludur. X ekseni tarih eklentisi gerektirmeyen düz sayı eksenidir; değerler epoch ms'dir.
- **`buildTimeTicks(axis)` ve `formatAxisTime(ms)`:** Zaman ekseninin işaretlerini tam dakika, saat ya da güne denk getirir. Gün başında saat yerine tarih yazılır.
- **`isolatedPointRadius(context)`:** İki yanı boş olan tek bir nokta çizgiye bağlanamaz ve görünmezdi; yerine küçük bir daire çizilir.
- **`charts` nesnesi ve `createChannel(...)`:** Üç ölçüm kanalı. Her kanalın grafiği, kart başlığındaki anlık değer öğesi, adı, birimi, telemetri alanı (`vib_rms_g`, `current_ma`, `temp_c`) ve eşiği bir aradadır.
- **`hasMeasurement(row, entry)`:** Satırda o kanalın ölçümü var mı. Sunucu arızalı sensörün ölçümünü `null` gönderir; `0` geçerli bir ölçümdür.
- **`appendPoint(points, previousTs, ts, value)`:** Noktayı ekler. Önceki ölçümden bu yana 3 saniyeden uzun süre veri gelmediyse araya boş bir nokta koyar ve çizgi orada kesilir. İlk sürümde iki ölçüm arası her zaman birleştiriliyordu; cihazın kapalı olduğu süre, ölçüm varmış gibi düz çizgiyle geçiliyordu.
- **`addTelemetryPoint(row, redraw)`:** Bir ölçümü canlı görünümdeki üç grafiğe ekler. Ölçüm yoksa çizgi o noktada kesilir. Nokta sayısı 300'ü geçerse en eskiler atılır.
- **`redrawCharts()`:** Canlı görünümde kayan pencereyi uygular: X ekseninin başı "şimdi eksi 5 dakika", sonu "şimdi" olur, pencerenin dışına düşen noktalar atılır ve eşik çizgisi pencere boyunca yeniden çizilir. Geçmiş görünümünde eksen seçilen aralıkta sabit durur. `chart.update("none")` ile animasyonsuz çizilir. Veri gelmese de pencere ilerlesin diye canlı görünümde saniyede bir çağrılır.
- **`applyCalibration(calib)`:** Kalibrasyondaki üç eşiği grafiklere uygular ve sıcaklık eşiğini giriş kutusuna yazar.
- **`showReadings(row)`:** Kart başlıklarındaki anlık değerleri yazar. Ölçüm yoksa değer yerine "Sensör Arızası" yazar.

Sayılar `formatNumber` ile Türkçe biçimde (ondalık ayırıcı virgül) yazılır.

### Durum rozeti ve bildirimler

**`updateStatusDisplay()`:**
- **Rozet:** Cihazın durumu `offline` ise "Çevrimdışı". Değilse son telemetrideki `state` değerine göre "Normal", "Uyarı", "Alarm" ya da "Kalibrasyon". Durum "Normal" ama bir sensör arızalıysa "Sensör Arızası" yazar. Hiç veri yoksa "Veri Yok".
- **Kırmızı şerit ve kırmızı kenarlı kart:** Son telemetride ölçümü olmayan sensörler için gösterilir. Cihaz çevrimdışıyken gizlenir, çünkü o anda sensörlerin durumu bilinmez. Geçmiş görünümünde kart kırmızı olmaz, çünkü kart eski kayıtları gösterir; şerit yine görünür.

**`updateOfflineNotice()`:** Çevrimdışı bildirimini gösterir ya da gizler ve son ölçümün zamanını yazar. Saniyede bir çağrılır.

### Veri yükleme

- **`loadDevices()`:** `GET /api/devices` ile cihaz listesini alır ve seçiciyi doldurur. Hangi cihazın seçileceği sırasıyla şöyle belirlenir: şu an seçili cihaz listede hâlâ varsa o; yoksa adresteki `?device=` değeri; yoksa bu tarayıcıda son seçilen cihaz (`localStorage`); yoksa listedeki ilk cihaz.
- **`selectDevice(deviceId)`:** Grafikleri temizler, cihazın son durumunu, PWM değerini ve kalibrasyonunu uygular, sonra `loadCharts` çağırır. Seçili geçmiş aralığı cihaz değişince de korunur.
- **`loadCharts()`:** Grafikleri ve alarm tablosunu seçili görünüme göre baştan doldurur: canlı görünümde `loadLiveWindow`, geçmiş görünümünde `loadRange`.
- **`loadLiveWindow(deviceId)`:** `GET /api/devices/{id}/telemetry?from=<şimdi eksi 5 dk>` ile son 5 dakikayı alır. Yanıt beklenirken canlı akıştan gelen daha yeni noktalar sona eklenir.
- **`loadRange(deviceId, range)`:** `GET /api/devices/{id}/history` ile seçilen aralığı alır. Kart başlığına anlık değer yerine aralığın en yüksek değeri yazılır.
- **`isStillShown(deviceId, range)`:** Yanıt beklenirken başka bir cihaz ya da aralık seçildiyse gelen yanıt kullanılmaz.
- **`loadAlarms()`:** Cihazların durumunu (`GET /api/devices`), aktif alarmları (`?active=true`) ve tablodaki alarmları (canlı görünümde `?limit=20`, geçmiş görünümünde seçilen aralık) aynı anda alır. Aktif alarmlar ayrı istenir, çünkü son 20 alarmın dışında kalmış eski bir alarm hâlâ sürüyor olabilir. Cihazın durumu da istenir, çünkü alarm etiketleri ona bağlıdır; canlı akıştaki bir durum olayı kaçırılmışsa rozet de burada düzelir.
- **`scheduleAlarmReload()`:** Arka arkaya gelen alarm ve durum olaylarında API'ye tek bir istek gitsin diye yeniden yüklemeyi 300 ms erteler.

### Zaman aralığı

Grafikler iki biçimde kullanılır. Canlı görünümde son 5 dakika gösterilir ve yeni ölçümler geldikçe grafik kayar. Geçmiş görünümünde seçilen aralık sabit durur; canlı ölçümler grafiğe eklenmez. Rozet, kontroller ve aktif alarmlar iki görünümde de cihazın şu anki durumunu gösterir.

- **`showLive()` ve `showRange(from, to, hours)`:** Görünümü değiştirir ve grafikleri yeniden yükler.
- **Hazır düğmeler:** Aralık son ölçümde biter. Cihaz kapalıyken "şimdi" ile bitseydi grafik boş kalabilirdi.
- **`shiftRange(direction)`, `zoomOut()`, `zoomTo(center)`:** Önceki ve sonraki aralık, 5 kat uzaklaşma, grafikte tıklanan ana 5 kat yakınlaşma.
- **`updateRangeNote()`:** Grafiklerin altında neyin gösterildiğini yazar. Aralık uzunsa çizginin kaç saniyelik ya da dakikalık ortalama olduğunu da belirtir. Son 5 dakikada ölçüm yoksa eski kayıtlar için aralık seçilmesini söyler.
- **`drawAlarmThresholds()`:** Geçmişteki eşikler saklanmaz; yalnızca alarm kayıtlarında alarmın eşiği yazılıdır. Bu yüzden geçmiş görünümünde kırmızı eşik çizgisi yalnızca alarmların sürdüğü aralıklarda çizilir. Bitişi bilinmeyen alarmda çizgi, verinin ilk kesildiği yerde biter.

### Alarm görünümü

Bir alarmın bittiğini cihaz bildirir. Cihaz bağlıyken süren alarmın etiketi kırmızı "Sürüyor" olur. Bitiş bilgisi yoksa etiket gri "Bitişi Bilinmiyor" olur. İki durumda böyledir:
- **Cihaz çevrimdışı:** Bitiş mesajı ancak cihaz geri gelince ulaşabilir. Cihaz geri gelince alarm sürüyorsa etiket yeniden "Sürüyor" olur, bittiyse gerçek bitiş saati yazılır. Bu yalnızca görünümdür; veritabanındaki kayıt değişmez.
- **Sunucu alarmı bitiş mesajı gelmeden kapattı (`end_unknown`):** Örneğin cihaz alarm sürerken yeniden başladı. Bu kalıcıdır; ne zaman yapıldığı 04-MESAJ-ISLEME.md içinde, `CloseAlarmsWithLostEndAsync` bölümünde.

- **`renderActiveAlarms(alarms, deviceOffline)`:** Her aktif alarm için tür, başlangıç, süre ve tepe değer. Cihaz bağlıyken kırmızı, çevrimdışıyken gri kenarlıkla gösterilir.
- **`renderAlarmTable(alarms, deviceOffline)`:** Tablo satırları. Bitişi bilinmeyen ya da süren alarmın Bitiş hücresine yukarıdaki etiketlerden biri yazılır (`createTag`).
- **`isEndUnknown(alarm, deviceOffline)`:** Yukarıdaki iki durumdan biri var mı.
- **`formatAlarmDuration(alarm)`:** Tablodaki Süre sütunu. Süre yalnızca cihazın bitişini bildirdiği alarmda yazılır. Süren ya da bitişi bilinmeyen alarmda çizgi görünür. Süren alarmın o ana kadarki süresi Aktif Alarmlar kutusunda yazar.
- **`createChartLink(alarm)`:** Alarmın başlangıç saatini tıklanabilir yazar; tıklanınca grafikler alarmın iki yanından birer dakika fazlasını gösterir.
- **`formatPeak(alarm)`:** Tepe değeri türüne göre birimiyle yazar (g, mA, °C).
- **`formatDuration(ms)`:** "45 dk 3 sn" gibi süre metni.

Metinler `textContent` ile yazılır, `innerHTML` ile değil. Cihazdan gelen bir metin HTML olarak yorumlanmaz.

### Canlı akış

**`connectLiveStream()`:** `new EventSource("/api/stream")` ile bağlanır.
- `onopen` ve `onerror` olayları "Canlı" göstergesini yeşil ya da kırmızı yapar.
- `telemetry` olayı: cihaz listede yoksa listeyi yeniden yükler. Seçili cihaza aitse rozeti günceller; canlı görünümdeyse grafiklere ekler ve anlık değerleri yazar.
- `status` olayı: cihazın durumunu günceller; seçili cihazsa rozeti yeniler ve alarm listelerinin yeniden yüklenmesini planlar.
- `alarm` olayı: seçili cihaza aitse alarm listelerinin yeniden yüklenmesini planlar.
- `calib` olayı: eşikleri günceller ve "Kalibrasyon güncellendi." bildirimini gösterir.

**`pollHealth()`:** Beş saniyede bir `GET /api/health` çağırır ve MQTT göstergesini boyar.

### Komutlar

**`sendCommand(cmd, params)`:** `POST /api/devices/{id}/commands`. 202 gelirse "Komut gönderildi (c-...)" bildirimi. Başka bir durum kodunda yanıttaki ProblemDetails `detail` alanını kırmızı bildirimde gösterir.

Kontrollerin davranışı:
- **Kalibre Et:** tıklanınca `calibrate`.
- **PWM kaydırıcısı:** sürüklerken yalnızca yanındaki sayı değişir (`input` olayı). Kaydırıcı bırakılınca bir kez `set_pwm` gönderilir (`change` olayı). Sürüklerken her adımda komut gitmez.
- **Uygula:** değer 20 ile 100 arasında değilse komut gönderilmez, uyarı gösterilir. Aynı kural sunucuda da denetlenir.

### Başlangıç

**`start()`:** Canlı akışa bağlanır, sağlık yoklamasını başlatır, saniyede bir grafikleri ve çevrimdışı bildirimini yenilemeyi, on saniyede bir `loadAlarms` çağırmayı zamanlar, sonra `loadDevices` çağırır.

`localStorage` erişimi `try/catch` içindedir. Gizli pencerede ya da depolama kapalıyken hata verirse panel yine çalışır, yalnızca seçilen cihaz hatırlanmaz.


## Nasıl doğrulandı

Panel, Chrome'da açılıp 8 saniye beklendikten sonra alınan ekran görüntüleriyle denetlendi: alarmdaki bir cihaz (kırmızı rozet, iki aktif alarm) ve normal bir cihaz (yeşil rozet, geçmiş alarmlar). Konsolda JavaScript hatası görülmedi. **Kalibre Et** düğmesine sayfanın içinden tıklatıldı; komut simülatöre ulaştı ve simülatör yeniden kalibre oldu.

**Sensör arızası (24 Aralık 2026):** Panel, gerçek cihaz kodunun bilgisayarda ürettiği mesajlarla görünmez tarayıcıda denendi. Denenen durumlar: sayfa arıza sürerken açılıyor, sensör canlı akışta geri geliyor, alarm ve kalibrasyon sırasında arıza, üç sensör birden arızalı, bütün ölçümler 0, cihaz arızalıyken çevrimdışı oluyor ve geri geliyor. Açık tema, koyu tema ve telefon genişliği (390 piksel) ekran görüntüsüyle denetlendi. JavaScript hatası görülmedi.

Aynı denemede eski bir yerleşim hatası bulundu ve düzeltildi: kaydırma çubuğu çıkınca ya da pencere küçülünce grafikler daralmıyor, sağ sütunla aralarındaki boşluk kapanıyordu.

**Çevrimdışı cihazın alarmları (24 Aralık 2026):** Gerçek veritabanının kopyası ve elle gönderilen cihaz mesajlarıyla görünmez tarayıcıda denendi. Denenen durumlar: cihaz bağlıyken alarm sürüyor, alarm sürerken bağlantı kopuyor, cihaz 13 saniye mesaj göndermiyor, cihaz geri gelip alarmın bitişini gönderiyor, başka cihaz seçiliyor. Etiketler sayfa yenilenmeden değişti. Açık tema, koyu tema ve telefon genişliği ekran görüntüsüyle denetlendi. JavaScript hatası görülmedi.

**Alarm sürerken yeniden başlama (24 Aralık 2026):** Gerçek cihaz kodu bilgisayarda, iki alarm sürerken yeniden başlatıldı ve ürettiği mesajlar gerçek zamanlı yayınlandı. Eski iki alarm gri kaldı. Yeniden başladıktan sonra süren arıza ayrı bir alarm olarak kaydedildi ve gerçek saatiyle kapandı. Sayfa yenilenince görünüm aynıydı. Simülatör de alarm sürerken zorla kapatılıp yeniden açıldı; sonuç aynıydı.

**Geçmiş görünümü (24 Aralık 2026):** Gerçek veritabanının kopyasıyla görünmez tarayıcıda denendi. Denenen durumlar: cihaz kapalıyken sayfa açılıyor, hazır aralıklar, elle yazılan aralık, ters aralık, kayıt olmayan aralık, alarmın saatine tıklama, grafikte yakınlaşma ve uzaklaşma, önceki ve sonraki aralık, geçmişe bakılırken cihazın geri gelmesi, canlı görünüme dönüş, başka cihaza geçiş. Açık tema, koyu tema ve telefon genişliği ekran görüntüsüyle denetlendi. JavaScript hatası görülmedi.

**İnternetsiz çalışma (20 Aralık 2026):** Chrome, `localhost` dışındaki hiçbir alan adını çözemeyecek biçimde açıldı (`--host-resolver-rules`). Panel `esp32-ef` cihazıyla açıldığında hiçbir istek başarısız olmadı ve JavaScript hatası yoktu. Chart.js 4.4.1 yüklendi, 3 grafik oluştu, cihaz listesi ve alarm tablosu doldu.


## İncelerken bakılacaklar

- Panel için otomatik test yoktur. Doğrulama yalnızca yukarıdaki elle yapılan denemedir.
- Bir cihazın durumu `offline` iken rozet son telemetri durumunu değil "Çevrimdışı" gösterir. Cihaz yeniden veri gönderip `status` olayı gelince rozet düzelir.
- Aralık uzadıkça kısa kesintiler grafikte görünmeyebilir. Çizgi, iki dilim arasındaki boşlukta kesilir; kesinti tek bir dilimin içinde kalırsa görünmez. Yakınlaşınca görünür.
- Cihaz alarm sürerken yeniden başlarsa eski alarm, cihaz bağlandıktan sonra sunucu onu kapatana kadar kısa süre "Sürüyor" görünebilir. Bu süre genellikle bir saniyeden kısadır; sunucu da yeniden başlamışsa yaklaşık 15 saniyedir.
- `?device=` adres parametresi şartnamede yoktu; ekran görüntüsünde belirli bir cihazı açmak için eklendi.
