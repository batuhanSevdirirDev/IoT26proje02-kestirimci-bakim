# 10. Simülatör: `src/Iot26.Simulator/`

Donanım olmadan geliştirme yapmak için ESP32'nin MQTT davranışını taklit eden konsol uygulaması. Aynı konuları, aynı JSON alanlarını ve aynı son vasiyet mesajını kullanır; konu adları ve mesaj tipleri `Iot26.Contracts` projesinden gelir. Sunucu simülatörü gerçek bir cihazdan ayırt edemez.

Dört dosya vardır:
- `Program.cs`: komut satırı seçeneklerini okur ve simülatörü başlatır.
- `Scenarios.cs`: beş senaryonun ölçümlere etkisi.
- `ThresholdDetector.cs`: tek bir ölçüm kanalı için alarm mantığı.
- `DeviceSimulator.cs`: ölçüm üretme, kalibrasyon, alarm, komut ve bağlantı.


## `Program.cs`

Seçenekleri `--ad değer` çiftleri olarak okur:
- `--device` (varsayılan `esp32-sim`), `--scenario` (varsayılan `normal`), `--host` (varsayılan `localhost`), `--port` (varsayılan `1883`), `--user` (varsayılan `esp32`), `--pass`.
- `--pass` verilmezse şifre `MQTT_ESP32_PASS` ortam değişkeninden okunur. İkisi de yoksa hata yazar ve çıkar.
- Cihaz kimliği `Topics.IsValidDeviceId` ile, senaryo adı `Scenarios.TryParse` ile denetlenir.

Ctrl+C programı hemen sonlandırmaz. `Console.CancelKeyPress` olayında iptal isteği gönderilir; simülatör `offline` durumunu yayınlar ve bağlantıyı düzgün kapatır.


## `Scenarios.cs`

Senaryonun ölçümlere etkisi, simülatörün başladığı andan itibaren geçen saniyeye bağlı saf işlevlerdir:

- **`VibrationMultiplier`:** `imbalance` senaryosunda 30. ile 60. saniye arasında 4, diğer zamanlarda 1.
- **`ExtraCurrentMa`:** `overload` senaryosunda 30. saniyeden sonra saniyede 2 mA artar, en fazla 200 mA.
- **`ExtraTemperatureC`:** `overload` senaryosunda 30. saniyeden sonra saniyede 0,3 °C artar, en fazla 45 °C.
- **`ShouldDropOut`:** `dropout` senaryosunda 20. saniyeden sonra `true`.
- **`FaultySensors`:** `sensor-fault` senaryosunda o anda ölçüm veremeyen sensörler: ilk 20 saniye sıcaklık, 40. ile 60. saniye arasında titreşim. Diğer senaryolarda boş liste.

Şartname `imbalance` için yalnızca "30 sn sonra titreşim ×4" diyordu. Kabul ölçütü alarmın açılıp sonra kapanmasını istediği için dengesizlik 30 saniye sürüp bitecek şekilde yazıldı.


## `ThresholdDetector`

Tek bir ölçüm kanalı (titreşim, akım ya da sıcaklık) için ESP32'deki alarm mantığının aynısı:
- Art arda 3 ölçüm eşiği aşarsa alarm başlar.
- Alarm sürerken art arda 3 ölçüm eşiğin altında kalırsa alarm biter.
- Tek bir sıçrama alarm başlatmaz, tek bir normal ölçüm alarmı bitirmez.

**`Update(value, threshold)`:** Ölçümü işler. Alarm bu ölçümle başladıysa `"start"`, bittiyse `"end"`, değişiklik yoksa `null` döndürür. İki sayaç tutar: art arda eşik üstü (`_consecutiveAbove`) ve art arda eşik altı (`_consecutiveBelow`) ölçüm sayısı. Biri artınca diğeri sıfırlanır.

**`IsAlarmActive`:** alarm sürüyor. **`IsLastSampleAbove`:** son ölçüm eşiğin üstündeydi.

**`Reset()`:** Yeniden kalibrasyonda sayaçları ve alarm durumunu sıfırlar.


## `DeviceSimulator`

### Normal değerler (sabitler)

- Titreşim ortalama 0,035 g, standart sapma 0,004 g.
- Akım ortalama 180 mA, standart sapma 3 mA, PWM 60 iken.
- Sıcaklık 28 °C'den başlar ve 35 °C'ye doğru yükselir. Zaman sabiti 120 saniyedir: iki dakikada aradaki farkın yaklaşık üçte ikisi kapanır. Üzerine 0,1 °C gürültü eklenir.
- Varsayılan sıcaklık eşiği 50 °C.
- Kalibrasyon eşiği: ortalama artı 3 standart sapma.

### `RunAsync`: ana döngü

Saniyede bir (`PeriodicTimer`) şu sırayla çalışır:
1. Senaryo `dropout` ve 20 saniye dolduysa `DropOutAsync` çağrılır ve döngü biter.
2. `EnsureConnectedAsync`: bağlı değilse bağlanmayı dener.
3. `ApplyPendingCommandsAsync`: kuyrukta bekleyen komutları uygular.
4. `TickAsync`: bir ölçüm üretir, işler ve gönderir.

### `TickAsync`: bir ölçüm turu

1. Üç değeri hesaplar:
   - Titreşim: normal dağılımlı rastgele değer, senaryo katsayısıyla çarpılır.
   - Akım: `180 × PWM / 60` artı gürültü artı senaryo eki. Akım PWM ile orantılıdır.
   - Sıcaklık: yükselme eğrisi artı gürültü artı senaryo eki.
2. Kalibrasyon sürüyorsa ölçüm örnek listelerine eklenir ve durum `calibrating` olur. 10 saniye dolduysa `FinishCalibrationAsync` çağrılır.
3. Kalibrasyon bittiyse `CheckThresholdsAsync` üç kanalı denetler ve gerekirse alarm mesajı gönderir. Durum `CurrentState` ile belirlenir.
4. Telemetri mesajı QoS 0 ile gönderilir ve konsola bir satır yazılır.

Arızalı sensörün değeri mesaja yazılmaz ve adı `sensor_faults` listesine eklenir. O kanalın alarm sayaçları değişmez, süren alarmı kapanmaz. Kalibrasyon sırasında titreşim ya da akım arızalıysa o saniye sayılmaz ve kalibrasyon bir saniye uzar.

**`CurrentState`:** Herhangi bir kanalda alarm sürüyorsa `alarm`. Alarm yok ama son ölçümü eşiğin üstünde olan bir kanal varsa `warning`. Diğer durumlarda `normal`. Şartname `warning` durumunun ne zaman gönderileceğini tanımlamıyordu; bu kural seçildi.

### Kalibrasyon

- **`StartCalibration`:** örnek listelerini temizler, bitiş zamanını 10 saniye sonraya ayarlar.
- **`FinishCalibrationAsync`:** titreşim ve akım örneklerinin ortalamasını ve standart sapmasını (`MeanAndStandardDeviation`) hesaplar, eşikleri bulur, `CalibPayload` oluşturur ve `calib` konusuna QoS 1 ve retain açık olarak gönderir. Broker son kalibrasyonu saklar; sonradan bağlanan sunucu da alır.

### Komutlar

Komutlar MQTTnet'in kendi iş parçacığında gelir (`OnMessageReceivedAsync`). Ölçüm döngüsüyle aynı anda durum değiştirmesinler diye önce bir `ConcurrentQueue` içine bırakılır; ölçüm döngüsü her turun başında kuyruğu boşaltıp komutları uygular (`ApplyPendingCommandsAsync`).

- **`calibrate`:** Önce süren alarmlar için `end` mesajı gönderilir (`EndActiveAlarmsAsync`), sonra kalibrasyon yeniden başlar. Süren alarmlar kapatılmasaydı sunucuda bitişi hiç gelmeyen açık alarmlar kalırdı.
- **`set_threshold`:** Sıcaklık eşiği değişir. Kalibrasyon varsa yeni eşikle yeniden yayınlanır, böylece paneldeki eşik çizgisi de güncellenir.
- **`set_pwm`:** PWM değişir, 0 ile 100 arasına sıkıştırılır. Akım bir sonraki ölçümden itibaren yeni PWM ile orantılı hesaplanır.

PWM artırılırsa akım kalibrasyondaki eşiği geçer ve akım alarmı başlar. Gerçek cihazda da beklenen davranış budur; PWM değiştirildikten sonra yeniden kalibrasyon yapılmalı.

### Bağlantı

**`EnsureConnectedAsync`:**
- İstemci kimliği cihaz kimliğiyle aynıdır.
- Son vasiyet mesajı: `iot26/p02/{id}/status`, `offline`, QoS 1, retain açık.
- Bağlanınca `cmd` konusuna abone olur, `online` durumunu retain açık yayınlar ve kalibrasyon varsa yeniden yayınlar.
- Bağlanamazsa log yazar; bir sonraki ölçümde yeniden dener. Gerçek cihazda olduğu gibi ölçüm ve alarm mantığı bağlantı olmadan da çalışmaya devam eder; bağlantı yokken üretilen mesajlar gönderilmez ve saklanmaz.

**`DropOutAsync`:** Bağlantıyı `NormalDisconnection` sebebiyle düzgün kapatır ve döner. MQTT 3.1.1'de broker son vasiyet mesajını yalnızca bağlantı düzgün kapatılmadan koptuğunda yayınlar. Burada düzgün kapatıldığı için broker `offline` yazmaz ve `status` konusunda saklı değer `online` kalır. Sunucu cihazın koptuğunu yalnızca sessizlikten, yani `OfflineMonitor` ile anlayabilir. Senaryonun amacı bu denetimi sınamaktır.

Şartname bu senaryo için "DisconnectAsync ile değil, soket kapatılmış gibi bitir, LWT tetiklenmesin" diyordu. Bu iki istek birbiriyle çelişir: soket kapatılırsa broker son vasiyet mesajını yayınlar. Senaryonun amacına uyan yol seçildi (bkz. 13-ACIK-KONULAR.md).

**`ShutdownCleanlyAsync`:** Ctrl+C ile kapatmada `offline` yayınlar ve bağlantıyı kapatır.

### Yardımcılar

- **`NextGaussian`:** Ortalaması 0, standart sapması 1 olan normal dağılımlı rastgele sayı (Box-Muller yöntemi). .NET'in `Random` sınıfında bu dağılım hazır olmadığı için iki düzgün dağılımlı sayıdan üretilir.
- **`PublishJsonAsync`:** Bağlı değilse hiçbir şey yapmaz. Yayın hatasını loglar, döngüyü durdurmaz.


## İncelerken bakılacaklar

- Simülatör için otomatik test yoktur. Davranışı uçtan uca denemelerde konsol logları ve sunucunun veritabanıyla doğrulandı.
- Denemede ilk bağlantı yaklaşık 3 saniye sürdü ve bu sürede biriken ilk üç ölçüm aynı saniyede gönderildi. Sebebi araştırılmadı. Doğrulanmamış bir tahmin: `localhost` adı önce IPv6 adresine (`::1`) çözülüyor, broker yalnızca IPv4'te dinlediği için o deneme başarısız olup IPv4'e geçiliyor.
- Komut onayı (cihazın komutu aldığını sunucuya bildirmesi) yoktur. Şartnamede bu sürüm için istenmedi.
