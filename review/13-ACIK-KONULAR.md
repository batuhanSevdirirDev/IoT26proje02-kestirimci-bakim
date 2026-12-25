# 13. Açık Konular

Bu belge kodun şu anki hâlinde bilinen sorunları, şartnameden bilerek ayrılınan yerleri ve denenmemiş kısımları toplar.


## Karar bekleyen iki küçük sorun

İkisi de uçtan uca denemelerde bulundu. Çevrimdışı olmak 24 Aralık 2026'dan beri alarm olarak kaydedilmediği için artık kalıcı bir yanlış kayıt oluşturmuyorlar; yalnızca cihazın durumu birkaç saniye yanlış görünüyor.

### 1. Sunucu yeniden açılınca çalışan cihazlar kısa süre "Çevrimdışı" görünüyor

**Ne görüldü:** Sunucu 11 saniye kapatılıp açıldı. Bu sırada iki simülatör (`esp32-imb`, `esp32-ovl`) çalışmaya ve veri göndermeye devam ediyordu. Sunucu açıldıktan hemen sonra, daha MQTT'ye bağlanmadan, ikisi için de "Cihaz sessiz kaldı, çevrimdışı sayıldı" logu yazıldı. Sunucu bağlanıp ilk telemetri gelince cihazlar 14 saniye sonra yeniden çevrimiçi oldu.

**Sebep:** `OfflineMonitor.CheckOnceAsync`, bir cihazın son mesajını yalnızca şimdiki zamanla karşılaştırıyor. Sunucunun o süre boyunca mesaj alabilecek durumda olup olmadığına bakmıyor. Aynı durum broker kapalıyken de oluşur; panelde o sırada MQTT göstergesi de kırmızıdır.

**Önerilen düzeltme:** Çevrimdışı denetimi yalnızca MQTT bağlantısı açıkken ve bağlantı kurulduktan sonra en az `OfflineAfterSeconds` (10 saniye) geçmişse yapılsın. Bunun için `MqttWorker` bağlantının kurulduğu anı bir yerde tutmalı, `OfflineMonitor` onu okumalı.

### 2. Broker'ın saklı "online" mesajı, kapalı bir cihazı kısa süre çevrimiçi gösteriyor

**Ne görüldü:** `esp32-drop` cihazı `dropout` senaryosuyla sustu ve çevrimdışı sayıldı. Sunucu yeniden başlatıldığında broker bu cihazın saklı `online` durum mesajını yeni bağlanan sunucuya iletti. Sunucu cihazı çevrimiçi yaptı ve `last_seen` değerini o an olarak güncelledi. 10 saniye sonra `OfflineMonitor` cihazı yeniden çevrimdışı yaptı.

**Sebep:** `dropout` senaryosunda cihaz bağlantıyı düzgün kapattığı için broker son vasiyet mesajını yayınlamadı ve `status` konusunda saklı değer `online` kaldı. Sunucu, mesajın saklı olduğunu gösteren `Retain` bayrağına bakmıyor. Gerçek kartta bu görülmez: kart bağlantıyı düzgün kapatmadan kapandığı için broker'da `offline` saklıdır.

**Önerilen düzeltme:** `MqttWorker` mesajın `Retain` bayrağını `IncomingMessage` içine taşısın. `IngestService.HandleStatusAsync`, saklı bir `online` mesajında yalnızca durumu `unknown` olan ya da tabloda olmayan cihazı çevrimiçi yapsın ve `last_seen` değerini değiştirmesin. Çalışan cihaz zaten telemetrisiyle çevrimiçi olur.


## Şartnameden bilerek ayrılınan yerler

- **Veritabanı erişimi EF Core ile (20 Aralık 2026):** Şartnamenin teknoloji tablosu "`Microsoft.Data.Sqlite` + `Dapper` (SQL açıkça görünsün diye EF Core yok)" diyor. Bu kuraldan bilerek ayrılındı ve EF Core 10'a geçildi. Ayrıntılar 05-VERITABANI.md içinde; özet:
  - Tablo ve sütun adları, iki indeks ve sütun tipleri şartnamedeki şemayla aynı kaldı. Şema artık `schema.sql` dosyasıyla değil, migration'larla kuruluyor.
  - Şemaya iki şey eklendi: `ux_alarm_open` kısmi benzersiz indeksi (tek açık alarm kuralını veritabanı düzeyinde sağlar) ve EF Core'un `__EFMigrationsHistory` tablosu.
  - İlk sürümde tek SQL komutuyla yapılan üç iş artık birkaç komutla yapılıyor: cihaz ekleme ya da güncelleme (`DeviceRepository.UpdateOrInsertAsync`), alarm açma (`AlarmRepository.OpenOrRaisePeakAsync`) ve alarm kapatma (`AlarmRepository.CloseOpenAsync`). Doğrulukları birincil anahtara, benzersiz indekse ve `UPDATE` komutlarındaki koşullara dayanıyor.
  - Bu sürümün ilk SQLite dosyalarıyla (`schema.sql` ile oluşturulmuş) uyumu yok; o dosyalarda migration "tablo zaten var" hatası verir. Geçişte taşınacak veri yoktu.
  - Şartnamede yazan `PRAGMA busy_timeout=5000` ve `Cache=Shared` ayarları korundu.

- **Arızalı sensör (24 Aralık 2026):** Şartnamede `vib_rms_g`, `current_ma` ve `temp_c` her mesajda zorunlu. Kopan bir sensörün eski değeri sağlam bir ölçüm gibi görünmesin diye sözleşmeye `sensor_faults` listesi eklendi; listedeki sensörün değeri gönderilmez ve veritabanında boş saklanır. Arıza yokken mesaj şartnamedekiyle aynıdır.
- **Bitiş mesajı gelmeyen alarm (24 Aralık 2026):** Şartname, açık alarm varken gelen `start` için "yenisini açma, sadece `peak_value`'yu güncelle" diyor. Bu kural aynı mesajın tekrarında korunuyor. Başlangıcı daha yeni olan bir `start` geldiğinde ise eski alarm "bitişi bilinmiyor" olarak kapatılıp yenisi açılıyor. Kural olduğu gibi uygulansaydı, alarm sürerken yeniden başlayan cihazın yeni alarmı eskisinin devamı gibi görünürdü. Aynı mesajın tekrarı, bir önceki alarm mesajıyla birebir aynı olmasından anlaşılıyor. Sunucu, cihaz yeniden başladığında ya da 15 saniye alarm bildirmediğinde de açık kalmış alarmları aynı biçimde kapatıyor. Bunun için `alarms` tablosuna `end_unknown` sütunu eklendi. Ayrıntı 04-MESAJ-ISLEME.md içinde.
- **Çevrimdışı alarmı yok (24 Aralık 2026):** Şartname, cihaz `offline` olunca ya da sessiz kalınca "offline" türünde bir alarm açılmasını istiyor; `dropout` senaryosunun kabul ölçütü de bu alarm. İlk sürümde öyleydi, proje sahibinin isteğiyle kaldırıldı. Kartla yapılan denemede 9 saniyelik kesintiler 0 saniyelik alarm olarak kaydedildi, birkaç saniyelik bağlantı değişimleri de alarm listesini doldurdu. Cihazın durumu panelde rozetle ve son ölçümün zamanını yazan gri bildirimle gösteriliyor. Geçmişteki kesintiler ölçümlerin arasındaki boşluktan bulunuyor (05-VERITABANI.md).
- **Geçmiş grafiği (24 Aralık 2026):** Şartnamedeki panel yalnızca son 5 dakikayı gösteriyordu. Zaman aralığı seçimi ve onun kullandığı `GET /api/devices/{id}/history` adresi eklendi; `alarms` adresine `from` ve `to` parametreleri eklendi.
- **`dropout` senaryosu:** Şartname "DisconnectAsync ile değil, soket kapatılmış gibi bitir, LWT tetiklenmesin" diyor. MQTT'de soket bağlantı kapatılmadan koparsa broker son vasiyet mesajını yayınlar; bu iki istek birlikte sağlanamaz. Senaryonun amacı sunucunun sessizlikten çevrimdışı tespitini sınamak olduğu için bağlantı normal biçimde kapatıldı (`DeviceSimulator.DropOutAsync`). Broker son vasiyet mesajını yayınlamadı, sunucu cihazı `OfflineMonitor` ile buldu.
- **`imbalance` senaryosu:** Şartname "30 sn sonra titreşim ×4" diyor. Kabul ölçütü alarmın kapanmasını da istediği için titreşim 60. saniyede normale dönüyor.
- **Telemetri cihazı çevrimiçi yapıyor:** Şartnamenin telemetri adımlarında yok. Eklenmeseydi, `OfflineMonitor` çevrimdışı yaptıktan sonra yeniden bağlanmadan veri göndermeye devam eden bir cihaz panelde sürekli "Çevrimdışı" görünürdü (`IngestService.HandleTelemetryAsync`).
- **2020'den eski zaman damgası:** Şartname yalnızca `ts` eksik ya da `0` ise alış zamanını istiyor. NTP'siz bir ESP32'nin göndereceği 1970 tarihli değerler de alış zamanıyla değiştiriliyor (`IngestService.ResolveTimestamp`).
- **Negatif titreşim reddediliyor:** Şartname yalnızca sıcaklık aralığını ve negatif akımı sayıyor. Negatif RMS değeri fiziksel olarak mümkün olmadığı için o da reddediliyor.
- **`MqttWorker.StopAsync` sırası:** Şartname "yayınla, bağlantıyı kapat, `base.StopAsync`" diyor. Önce döngü durduruluyor, çünkü ters sırada döngü kapatılan bağlantıyı kopma sanıp yeniden bağlanabilir.
- **Cihaz kimliği düzenli ifadesi:** `$` yerine `\z`. Sondaki satır sonu karakterine izin verilmiyor.
- **`warning` durumu:** Şartname tanımlamıyor. Simülatörde "eşiği aşan ama henüz alarm başlatmamış bir kanal var" anlamında kullanıldı.


## Onay alınmadan eklenenler

Bunlar istenirse geri alınabilir:
- Panelde `?device=` adres parametresi (`app.js`, `loadDevices`).
- Log satırlarına saat (`appsettings.json`, `Logging.Console`).
- Panelde sayıların virgüllü yazılması (`app.js`, `formatNumber`).
- Docker'sız geliştirme için `mosquitto/config/mosquitto.local.conf`.
- Windows şifre betiğinde Docker yoksa yerel `mosquitto_passwd.exe` kullanımı.


## Denenmemiş kısımlar

- Docker: `Dockerfile`, `docker-compose.yml`, iki şifre betiğinin Docker yolu.
- Akım sensörünün çıkış kablosu geri takılınca ölçümün düzelmesi, gerçek kartta. Kablo çıkarılınca arızanın bildirildiği 24 Aralık 2026'da görüldü; düzelme görülmedi (`firmware/UCTAN-UCA-DOGRULAMA.md`, bölüm 4).
- Çok sayıda cihaz ve uzun süre çalışma.


## Bilinen küçük konular

- `GET /api/devices` her cihaz için ayrı bir son ölçüm sorgusu yapıyor.
- EF Core'a geçişten sonra bir telemetri mesajı altı SQL komutu çalıştırıyor (ilk sürümde üçtü). Cihaz 15 saniyedir alarm bildirmiyorsa, açık kalmış alarm aramak için bir komut daha çalışıyor. Saniyede bir mesaj gönderen birkaç cihaz için sorun değil; yük altında ölçülmedi.
- `DeviceRepository.UpdateOrInsertAsync` içindeki, iki işin aynı anda aynı cihazı eklediği durumu karşılayan yol testle sınanmadı (bkz. 11-TESTLER.md).
- EF Core, benzersiz indekse takılan eklemeleri normalde "hata" düzeyinde loglar. Bu iki olay (`SaveChangesFailed`, `CommandError`) `IotDatabase.Configure` içinde "Debug" düzeyine indirildi, çünkü aynı cihazın iki kez eklenmek istenmesi `DeviceRepository` içinde yakalanan normal bir durumdur. Yakalanmayan gerçek bir veritabanı hatası yine çağıran kodda loglanır.
- `telemetry.ts` sütununda tek başına indeks olmadığı için saatlik silme bütün tabloyu tarıyor.
- `commands` tablosu, gönderilmeye çalışılan komutları kaydediyor; yayın başarısız olsa bile satır kalıyor.
- Bir telemetri mesajının veritabanı adımları tek bir işlem (transaction) içinde değil.
- Kimlik doğrulama ve yetkilendirme yok (şartnamede istenmedi).
- Simülatörün ilk bağlantısı yaklaşık 3 saniye sürdü; sebebi araştırılmadı.
