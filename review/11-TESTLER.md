# 11. Testler: `tests/Iot26.Server.Tests/`

Toplam 181 test durumu vardır ve hepsi geçiyor. 24 Aralık 2026'da arızalı sensörler, bitiş mesajı gelmeyen alarmlar, tekrarlanan alarm mesajları ve geçmiş grafiği için testler eklendi; çevrimdışı alarmını denetleyen testler o alarmla birlikte kaldırıldı. Bir test işlevi birden fazla veriyle çalışıyorsa (`[Theory]` ve `[InlineData]`) her veri ayrı bir test durumu sayılır.

Yeni testlerin hatayı gerçekten yakaladığı ayrıca denendi. Kodun bir kopyası bilerek bozuldu: arızalı sensörler için 5, bitiş mesajı gelmeyen alarmlar için 15, tekrarlanan mesajlar, cihaz durumu ve geçmiş grafiği için 11 ayrı bozma. İlk denemede bozmalardan biri hiçbir testte yakalanmadı: sessiz kalan cihazın durumunun canlı akışa gönderilmemesi. Bunun için test eklendi; şimdi her bozmada en az bir test kalıyor.

Çalıştırma: depo kök klasöründe `dotnet test`. Testler broker gerektirmez. Her test kendi geçici SQLite dosyasını açar ve sonunda siler.


## Dosyalar

### `TopicTests.cs`: 22 test durumu

Konu adlarının ayrıştırılması ve üretilmesi (`Topics` sınıfı).
- Geçerli beş konu doğru cihaz kimliğine ve türe ayrılıyor.
- On iki geçersiz konu reddediliyor: boş, eksik seviye, fazla seviye, yanlış kök, tanınmayan tür, büyük harf, 3 karakterden kısa kimlik, alt çizgi, sunucunun kendi durum konusu, joker karakter.
- 32 karakterlik kimlik kabul, 33 karakterlik reddediliyor.
- Sonunda satır sonu olan kimlik reddediliyor.
- `Build` ile üretilen her konu `TryParse` ile aynı kimliğe ve türe geri çözülüyor.
- `Build` geçersiz kimlikte istisna fırlatıyor.
- Sunucunun abonelik listesi tam olarak dört cihaz konusunu içeriyor.

### `PayloadValidatorTests.cs`: 67 test durumu

Gelen mesajların denetlenmesi (`PayloadValidator`).
- **Telemetri:** geçerli mesajın bütün alanları doğru okunuyor; isteğe bağlı alanlar olmadan kabul; fazladan alanlarla kabul; dört zorunlu alanın her biri eksikken ret ve sebepte alan adı; yanlış tipler (tırnaklı sayı, sayı olarak durum, ondalıklı `seq`, `NaN`) ret; mantıksız değerler (sıcaklık sınır dışı, negatif akım, negatif titreşim, tanınmayan durum, `pwm` 101, negatif `seq`, negatif `ts`) ret; tam sınırdaki değerler (250 °C, -50 °C, 0 mA) kabul; bozuk JSON (boş, `null`, yarım nesne, dizi, düz metin) istisnasız ret.
- **Telemetri, arızalı sensör:** arızalı sensörün değeri olmadan kabul ve yalnızca o ölçüm boş; mesajda değer varsa boşaltılıyor; mantıksız değer bile olsa kabul; üç sensör birden arızalıyken kabul; listede olmayan sensörün değeri eksikse ret; geçersiz liste (tanınmayan ad, büyük harf, yazım hatası, `null`, sayı, liste yerine metin) ret; boş ya da `null` listede bütün değerler yine zorunlu. `Telemetry_MessagesProducedByDeviceFirmware_AreAccepted`, cihaz yazılımının ürettiği üç metni aynen dener; cihazın bu metinleri ürettiğini cihazın kendi testleri denetler.
- **Alarm:** geçerli mesaj okunuyor; `offline` türü, tanınmayan tür, tanınmayan olay, eksik tür, eksik olay ret.
- **Durum:** `online`, `offline` ve sonunda satır sonu olan `online` kabul; boş, büyük harf, tırnaklı ve sayı ret; geçersiz UTF-8 baytları istisnasız ret.
- **Kalibrasyon:** geçerli mesaj okunuyor; eksik kanal, eksik eşik ve yanlış tip ret.

### `IngestServiceTests.cs`: 40 test durumu

İş kuralları (`IngestService`, `DeviceStatusTracker`, `OfflineMonitor`, `RetentionWorker`). Gerçek SQLite dosyası, gerçek EF Core migration'ı ve `FakeTimeProvider` ile çalışır.

- **Telemetri:**
  - Ölçüm kaydediliyor, cihaz oluşuyor ve çevrimiçi oluyor; `first_seen` ve `last_seen` alış zamanına eşit.
  - `ts` eksik, `0` ya da 5000 (1970) olduğunda alış zamanı kullanılıyor.
  - Güvenilir `ts` olduğu gibi saklanıyor.
  - Bozuk mesaj reddediliyor; ne ölçüm ne cihaz kaydı oluşuyor.
  - Ölçüm canlı akışa `telemetry` olayı olarak gidiyor.
- **Arızalı sensör:**
  - Diğer ölçümler saklanıyor, arızalı olan boş kalıyor; sensör düzelince değeri yeniden saklanıyor.
  - Sensörü açılıştan beri hiç başlamamış bir cihaz 30 saniye boyunca çevrimiçi kalıyor.
  - Boş ölçüm canlı akışa boş olarak gidiyor.
  - Arızalı sensörün açık alarmı değişmiyor, diğer alarmların tepe değeri yükseliyor.
  - Dakikalık ortalama boş değerleri saymıyor; bütün dakika boşsa ortalama da boş.
  - Arıza yalnızca başlarken ve biterken loglanıyor.
- **Alarm:**
  - Aynı türde üç `start` tek bir açık alarm bırakıyor ve tepe değer en büyük değer oluyor.
  - Farklı türlerde ayrı alarmlar açılıyor.
  - `end` alarmı kapatıyor; süre sahte saatle tam 30 saniye çıkıyor.
  - Açık alarm yokken gelen `end` hiçbir şey değiştirmiyor.
  - Kapandıktan sonra gelen `start` yeni alarm açıyor.
  - Süren alarm sırasında gelen telemetri yalnızca ilgili türün tepe değerini yükseltiyor.
  - Kapanmış alarmın tepe değeri sonraki telemetriden etkilenmiyor.
  - Veritabanındaki `ux_alarm_open` indeksi (`OpenAlarmUniqueIndex_RejectsSecondOpenAlarm_ButAllowsClosedOnes`): aynı cihaz ve türde iki kapanmış alarm ile bir açık alarm kabul ediliyor; ikinci bir açık alarm eklenmek istenince veritabanı reddediyor ve `SqliteErrors.IsDuplicateRow` bu hatayı tanıyor. Bu test `AlarmRepository`'yi değil, tabloya doğrudan `IotDbContext` ile yazarak kısıtın kendisini sınar. EF Core geçişinde eklendi.
- **Bitiş mesajı gelmeyen alarmlar:**
  - Cihaz yeniden başlayınca (ölçüm numarası 741'den 10'a düşüyor) eski iki alarm "bitişi bilinmiyor" olarak kapanıyor, tepe değerleri değişmiyor ve canlı akışa gidiyor.
  - Yeniden başladıktan sonra oluşan alarmın mesajı ilk ölçümden önce gelse de o alarm açık kalıyor, eskileri kapanıyor.
  - Bir cihazın yeniden başlaması başka cihazın alarmını etkilemiyor.
  - Başlangıcı daha yeni bir `start` eski alarmı kapatıp ayrı bir alarm açıyor; diğer türdeki alarm açık kalıyor.
  - Aynı `start` mesajı 10 saniye arayla iki kez gelirse tek alarm kalıyor.
  - Ölçüm numarası artmaya devam ederken bitiş mesajı hiç gelmezse alarm 15 saniye dolmadan açık, dolunca kapalı.
  - "normal" durumlu ölçümden hemen sonra gelen gerçek bitiş zamanı korunuyor.
  - Cihaz arada "alarm" bildirmeye devam ettikçe alarm iki dakika boyunca açık kalıyor; paket kaybı bunu değiştirmiyor.
  - Bağlantı kopukken saklanan eski ölçümler, kopukluk sırasında başlamış alarmı kapatmıyor.
- **Tekrarlanan alarm mesajı:**
  - Kartta 24 Aralık 2026'da görülen sıra: kart alarm sürerken yeniden başlıyor ve yeni alarmın zamansız mesajını iki kez gönderiyor. Üç kayıt oluşuyor (eski titreşim, yeni titreşim, yeni akım); tekrar gelen mesaj dördüncü bir kayıt açmıyor.
  - İki ayrı cihazın aynı içerikteki mesajları tekrar sayılmıyor.
- **Durum ve çevrimdışı:**
  - `online` ve `offline` mesajları cihazın durumunu değiştiriyor ve canlı akışa gidiyor; hiçbir alarm açılmıyor.
  - Alarm sürerken cihaz çevrimdışı olunca alarm açık kalıyor; cihaz geri gelip bitişi bildirince gerçek bitiş zamanı yazılıyor.
  - Geçersiz durum metni reddediliyor.
  - `OfflineMonitor`: 9 saniye sessizlikte cihaz çevrimiçi kalıyor, 11 saniyede çevrimdışı oluyor ve bu canlı akışa bir kez gidiyor. Sonraki turlar aynı cihazı yeniden işlemiyor.
  - Durumu `unknown` olan (yalnızca kalibrasyon göndermiş) cihaz çevrimdışı yapılmıyor.
  - Çevrimdışı sayılan cihazdan telemetri gelince cihaz çevrimiçi oluyor.
- **Kalibrasyon:** kalibrasyon cihaz satırına yazılıyor, tanınmayan alanlar atılıyor.
- **Saklama:** 8 günlük ölçüm siliniyor, 6 günlük ölçüm kalıyor.

### `MigrationTests.cs`: 3 test durumu

İçinde veri olan eski bir veritabanının güncellenmesi. Diğer testler boş veritabanıyla başladığı için bunu göstermez. Üç testte de veritabanı eski şemayla kurulur, satırlar yazılır ve uygulamanın açılıştaki servisi çalıştırılır.
- **`AllowMissingSensorValues`:** Eski ölçümlerin bütün değerleri korunuyor, boş ölçüm artık yazılabiliyor, satır numarası kaldığı yerden devam ediyor ve grafik indeksi duruyor.
- **`AddAlarmEndUnknown`:** Biten ve süren eski alarmların bütün değerleri korunuyor, ikisinin de bitişi "bilinmiyor" sayılmıyor ve `ux_alarm_open` indeksi ikinci açık alarmı hâlâ reddediyor.
- **`RemoveOfflineAlarms`:** Yalnızca `offline` türündeki alarmlar siliniyor; diğerleri kimlikleri ve bütün değerleriyle duruyor.

### `ApiTests.cs`: 48 test durumu

REST ve SSE uç noktaları. Sunucu `WebApplicationFactory` ile bellekte çalışır.

- Sağlık yanıtının üç alanı.
- `/` adresi HTML döndürüyor.
- Cihaz listesinde durum, son ölçüm ve kalibrasyon var.
- Bilinmeyen cihaz için telemetri ve alarm adresleri 404 ve `application/problem+json` döndürüyor.
- Telemetri: varsayılan aralık son 10 dakika ve eskiden yeniye sıralı; `limit` en yeni satırları döndürüyor; 6 saatten uzun aralıkta aynı dakikadaki iki ölçüm tek satırda ortalanıyor ve `state` boş; `from > to` ve `limit=0` 400.
- Alarmlar yeniden eskiye sıralı; `active=true` yalnızca süren alarmı döndürüyor. Bitişi bildirilen alarmda `end_unknown` `false`, cihaz yeniden başladığı için kapatılan alarmda `true`. `from` ve `to` verilince yalnızca o aralığa denk gelen alarmlar dönüyor; açık alarm sonraki aralıklara da giriyor.
- Geçmiş grafiği: kısa aralıkta her ölçüm kendi satırıyla dönüyor ve arızalı sensörün değeri `null`; uzun aralıkta aralığın tamamı dönüyor ve kısa bir sıçramanın en yüksek değeri kaybolmuyor; sekiz farklı aralık için dilim süresi doğru; eksik ya da ters aralık 400.
- Arızalı sensörün ölçümü telemetri yanıtında, cihaz listesinde ve canlı akışta `null` olarak dönüyor.
- Komutlar: üç geçerli komut 202 ve doğru parametrelerle yayıncıya ulaşıyor; on iki geçersiz istek 400 ve yayıncıya hiçbir şey gitmiyor; bilinmeyen cihaz 404; MQTT bağlı değilken 503.
- Canlı akış: yanıt türü `text/event-stream`; ilk satır `: connected`; yayınlanan bir olay `event: status` ve beklenen `data:` satırı olarak geliyor.


## Yardımcı sınıflar

**`IngestTestContext` (`IngestTestContext.cs`):** `IngestService` testleri için hazır ortam.
- Geçici klasörde rastgele adlı bir veritabanı dosyası kullanır.
- `DbContext` üretecini uygulamadakiyle aynı yoldan oluşturur: küçük bir `ServiceCollection` içinde `AddDbContextFactory<IotDbContext>` ve `IotDatabase.Configure`. Üreteç `ContextFactory` özelliğiyle testlere açıktır; benzersiz indeks testi tabloya bu yolla doğrudan yazar.
- Şemayı uygulamanın kendi `DatabaseInitializer` servisiyle kurar. Böylece her test EF Core migration'ını da çalıştırmış olur.
- Sahte saat `FakeTimeProvider`, 18 Aralık 2026 10:00 UTC'de başlar ve yalnızca test `Time.Advance` çağırınca ilerler.
- Dört tablo sınıfı, `LiveHub`, `DeviceStatusTracker`, `IngestService`, `OfflineMonitor` ve `RetentionWorker` nesnelerinin gerçeklerini oluşturur. Loglar `NullLogger` ile atılır.
- `SendAsync`, `SendTelemetryAsync`, `SendAlarmAsync`: mesajı sahte saatin şu anında alınmış gibi doğrudan `IngestService.HandleAsync` işlevine verir.
- `DisposeAsync`: servis kaplarını kapatır, bağlantı havuzunu boşaltır (`SqliteConnection.ClearAllPools`) ve veritabanı dosyalarını siler. Havuz dosyayı açık tuttuğu için önce boşaltılır.

**`ApiTestFactory` (`ApiTestFactory.cs`):** API testleri için sunucu.
- Ortamı `Testing` yapar; geliştirme ortamına özgü user-secrets yüklenmez.
- `Mqtt:Password` için deneme şifresi, `Storage:DbPath` için geçici bir dosya verir. Veritabanı uygulamanın kendi `AddDbContextFactory` kaydı ve `DatabaseInitializer` servisiyle kurulur; EF Core geçişinde bu sınıfta değişiklik gerekmedi.
- `MqttWorker` servisini kayıtlardan çıkarır; hiçbir broker'a bağlanılmaz.
- `IMqttPublisher` ve `IMqttConnectionState` yerine `FakeMqttPublisher` koyar.

**`FakeMqttPublisher`:** Komutları broker'a göndermek yerine bir listeye yazar. `IsConnected` yanlış yapılırsa gerçek yayıncı gibi `MqttNotConnectedException` fırlatır.


## Testlerin kapsamadığı yerler

- **`MqttWorker` ve `MqttPublisher`'ın gerçek broker'la davranışı:** bağlanma, yeniden bağlanma, abonelik, mesaj alma, komut yayını. Bunlar uçtan uca elle denendi: broker kapatılıp açıldı, sunucu kendiliğinden yeniden bağlandı ve abone oldu; komutlar simülatöre ulaştı.
- **Simülatör:** test yok. Beş senaryo elle çalıştırıldı ve sonuçlar sunucunun veritabanında denetlendi.
- **Panel (`app.js`):** test yok. Ekran görüntüleri ve sayfanın içinden düğme tıklatmayla denetlendi.
- **Docker dosyaları ve şifre betiklerinin Docker yolu:** geliştirme bilgisayarında Docker olmadığı için hiç çalıştırılmadı.
- **Çok cihazlı yük ve uzun süre çalışma:** sınanmadı. Denemelerde en fazla üç simülatör aynı anda yaklaşık 45 dakika çalıştı.
- **Saklı (retain) durum mesajlarının sunucu yeniden bağlandığında işlenmesi:** test yok. Bu konudaki hata 13-ACIK-KONULAR.md içinde.
- **Aynı anda iki iş arasındaki yarışlar:** `DeviceRepository.UpdateOrInsertAsync` içindeki "arada başka bir iş aynı cihazı ekledi" yolu ve `AlarmRepository.OpenOrRaisePeakAsync` içindeki "alarm okunmadan önce kapatıldı" yolu testle sınanmadı. Bu yolları güvenilir biçimde tetiklemek için iki işin zamanlamasını dışarıdan denetlemek gerekir. Benzersiz indeksin kendisi ve "alarm zaten açık" yolu test edildi; ikincisi ayrıca uçtan uca denemede elle gönderilen ikinci bir `start` mesajıyla da görüldü.
