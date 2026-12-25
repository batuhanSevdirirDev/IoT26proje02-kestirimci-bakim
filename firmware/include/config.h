#pragma once

#include <stdint.h>

// Testin bütün sayısal ayarları bu dosyadadır.

// ---- Seri ekran ----
constexpr uint32_t SERIAL_BAUD_RATE = 115200;
// Serial.begin'den sonra USB-TTL dönüştürücünün ve seri ekranın hazır olması için beklenen süre.
constexpr uint32_t SERIAL_START_DELAY_MS = 500;

// ---- ADC ----
// 12 bit çözünürlükte ADC 0 ile 4095 arasında bir sayı verir.
constexpr uint8_t ADC_RESOLUTION_BITS = 12;
constexpr uint16_t ADC_RAW_MAXIMUM = 4095;

// ---- ACS712 30 A sürümü ----
// Sensör her 1 A için çıkış gerilimini 66 mV değiştirir.
constexpr float ACS712_MILLIVOLTS_PER_AMP = 66.0f;
// Akım yokken çıkış, sensörün besleme geriliminin yarısıdır. 5 V beslemede yaklaşık 2500 mV olur.
// Bu aralığın dışındaki bir sıfır noktası bağlantı ya da besleme sorunu gösterir.
constexpr float ACS712_ZERO_MINIMUM_MILLIVOLTS = 2300.0f;
constexpr float ACS712_ZERO_MAXIMUM_MILLIVOLTS = 2700.0f;

// ---- Ölçüm süreleri ----
// Her ölçümün süresi örnek sayısı ile örnekler arası sürenin çarpımıdır.

// Ham örnek bloğu: 100 örnek, istenen aralık 100 µs.
// Gerçekte her örnekte iki ADC okuması (analogRead ve analogReadMilliVolts) yapıldığı için örnekler
// yaklaşık 350 µs arayla alınır ve blok yaklaşık 35 ms sürer (2026-12-19 ölçümü). Bu aralıkla PWM'in
// şekli ham satırlarda görülemez; PWM'in açık ve kapalı kısmını pwm_sampling_test'in faz taraması gösterir.
constexpr uint32_t RAW_BLOCK_SAMPLE_COUNT = 100;
constexpr uint32_t RAW_BLOCK_INTERVAL_US = 100;
// Ham örnekler seri ekrana her satırda bu kadar yazılır.
constexpr uint32_t RAW_SAMPLES_PER_LINE = 10;

// Ortalama ölçüm: 1000 örnek, istenen aralık 50 µs. Bir okuma bundan uzun sürdüğü için ölçüm
// yaklaşık 190 ms sürer ve yüzlerce PWM periyodunu kapsar. Örnekler PWM'e kilitlenmez.
constexpr uint32_t AVERAGE_SAMPLE_COUNT = 1000;
constexpr uint32_t AVERAGE_SAMPLE_INTERVAL_US = 50;

// Yumuşak kalkışın her adımında akım kısa bir ortalamayla ölçülür: 20 örnek, 50 µs arayla, 1 ms.
constexpr uint32_t SOFT_START_SAMPLE_COUNT = 20;
constexpr uint32_t SOFT_START_SAMPLE_INTERVAL_US = 50;

// Gürültü ölçümü: fan kapalıyken 100 ms arayla 10 ortalama ölçüm.
constexpr uint32_t NOISE_MEASUREMENT_COUNT = 10;
constexpr uint32_t NOISE_MEASUREMENT_INTERVAL_MS = 100;

// ---- Karar sınırları ----
// Fanın akım çektiğine karar vermek için ölçülen akımın aşması gereken eşik:
// fan kapalıyken görülen en büyük sapmanın NOISE_MARGIN_FACTOR katı alınır.
// Bu değer MINIMUM_DETECTION_MILLIAMPS'ten küçükse MINIMUM_DETECTION_MILLIAMPS kullanılır.
// 50 mA, ESP32 ADC'siyle bu ölçümde beklenen oynamadır.
constexpr float MINIMUM_DETECTION_MILLIAMPS = 50.0f;
constexpr float NOISE_MARGIN_FACTOR = 2.0f;
// Fan kapalıyken ham örneklerin standart sapması bundan büyükse uyarı verilir.
// OUT ucu boşta kaldığında ya da beslemede gürültü olduğunda sapma büyür.
constexpr float QUIET_MAXIMUM_DEVIATION_MILLIVOLTS = 30.0f;

// ---- Fan ----
// Fanın PWM frekansı. Arduino çekirdeğinin varsayılanı 1000 Hz'tir; 1050 Hz bilerek seçildi.
// Sebep: akım 2 ms'lik örnekleme adımlarında ölçülür. 1000 Hz'te 2 ms tam iki PWM periyodu eder ve
// örnekler her seferinde PWM'in aynı anına düşer; ortalama gerçek akımı değil o anki akımı verir
// (fan %40'ta gerçek 93 mA yerine 247 mA ölçüldü). 1050 Hz'te periyot 952,4 µs ve 2000 / 952,4 = 2,10:
// faz her adımda periyodun onda biri kadar ilerler, 1 saniyelik pencerede periyodun 10 noktası eşit
// sayıda örneklenir. 2026-12-22 deneyinde (pwm_sampling_test) bu yöntem fan %70'te referanstan
// 0,7 mA farklı çıktı. Değer 2000 µs'yi PWM periyoduna bölünce kesirli kısmı 0,1 olacak biçimde seçildi;
// değiştirilirse bu oran korunmalıdır.
constexpr uint32_t FAN_PWM_FREQUENCY_HZ = 1050;
// Yumuşak kalkışta güç her adımda bu kadar yüzde artar ve her adımdan sonra bu kadar beklenir.
constexpr int FAN_SOFT_START_STEP_PERCENT = 5;
constexpr uint32_t FAN_SOFT_START_STEP_DELAY_MS = 30;
// Fan durdurulduktan sonra motorun tamamen durması için beklenen süre.
constexpr uint32_t FAN_STOP_WAIT_MS = 2000;
// Fan yeni hıza geçtikten sonra ölçümden önce hızın oturması için beklenen süre.
constexpr uint32_t FAN_SETTLE_MS = 1500;

// ---- Test sonrası izleme ----
// Test bittikten sonra fan kapalıyken akım sensörü bu aralıkla okunup yazdırılır.
constexpr uint32_t MONITOR_INTERVAL_MS = 1000;

// ======================================================================
// I2C ve MPU-6050
// ======================================================================

// I2C hızı. 100 kHz, uzun kablolarda ve klon modüllerde en güvenli hızdır.
constexpr uint32_t I2C_CLOCK_HZ = 100000;
// Art arda bu kadar okuma başarısız olursa I2C hattı kapatılıp yeniden açılır ve
// MPU-6050 yeniden ayarlanır.
constexpr uint32_t MPU_CONSECUTIVE_ERROR_LIMIT = 5;

// İlk taramada MPU-6050 bulunamazsa tarama bu aralıkla tekrarlanır. Test, cihaz art arda
// MPU_CONTINUOUS_SCAN_REQUIRED_HITS taramada bulununca devam eder. Tek bir anlık temasta
// testin başlayıp hemen ardından başarısız olmaması için art arda bulunması istenir.
constexpr uint32_t MPU_CONTINUOUS_SCAN_INTERVAL_MS = 500;
constexpr uint32_t MPU_CONTINUOUS_SCAN_REQUIRED_HITS = 3;

// Titreşim ölçümü: 500 örnek, 2000 µs arayla (500 Hz), toplam 1 saniye.
// İvmenin 3 eksende ortalamadan sapmasının karekök ortalaması (RMS) titreşim değeridir.
constexpr uint32_t VIBRATION_SAMPLE_COUNT = 500;
constexpr uint32_t VIBRATION_SAMPLE_INTERVAL_US = 2000;

// Ham örnekler: 20 örnek, 50 ms arayla, toplam 1 saniye. Her örnekte ivme, sıcaklık ve
// dönü hızının ham register değerleri yazdırılır.
constexpr uint32_t MPU_RAW_SAMPLE_COUNT = 20;
constexpr uint32_t MPU_RAW_SAMPLE_INTERVAL_MS = 50;

// ---- MPU-6050 karar sınırları ----
// Kart dururken titreşim değerinin üst sınırı. Gürültü yoğunluğu ile 184 Hz filtre bant
// genişliğinden kabaca şu hesaplanır:
//   MPU-6050, 400 µg/√Hz (PS-MPU-6000A): her eksende 400 µg × √184 ≈ 5,4 mg, üç eksen ≈ 9,4 mg.
//   MPU-6500 ailesi, 250 µg/√Hz (RM-MPU-9250A): her eksende ≈ 3,4 mg, üç eksen ≈ 5,9 mg.
// Sınır, büyük olan değerin yaklaşık iki katıdır.
constexpr float MPU_REST_VIBRATION_MAXIMUM_G = 0.02f;
// Dururken ölçümden önce kullanıcıya kartı bırakması için tanınan süre (geri sayım).
constexpr uint32_t MPU_REST_COUNTDOWN_SECONDS = 5;
// Çipin sıcaklık okumasının makul aralığı. Oda sıcaklığında çip birkaç derece daha sıcak okur.
constexpr float MPU_TEMPERATURE_MINIMUM_C = 5.0f;
constexpr float MPU_TEMPERATURE_MAXIMUM_C = 60.0f;
// Örnekleme süresinin istenen süreden bu orandan fazla uzaması uyarı sayılır.
constexpr float MPU_TIMING_TOLERANCE_RATIO = 0.05f;

// ---- Fan ve titreşim testi ----
// Fan her kademeye geçtikten sonra titreşimin oturması için beklenen süre.
constexpr uint32_t FAN_VIBRATION_SETTLE_MS = 2000;
// Her kademede yapılan 1 saniyelik titreşim ölçümü sayısı. Ölçümlerin birbirinden ne kadar
// farklı olduğu, şartnamedeki μ+3σ eşiğinin σ'sını gösterir.
constexpr uint32_t FAN_VIBRATION_WINDOW_COUNT = 5;
// Her kademede yazdırılan ham ivme örnekleri: 50 örnek, 2000 µs arayla, 100 ms.
constexpr uint32_t FAN_VIBRATION_RAW_SAMPLE_COUNT = 50;
constexpr uint32_t FAN_VIBRATION_RAW_SAMPLES_PER_LINE = 5;
// Fan %100'de çalışırken titreşim, fan kapalıykenki değerin en az bu katı olmalıdır.
// Bu kadar fark varsa fanın titreşimi sensöre ulaşıyor demektir.
constexpr float FAN_VIBRATION_DETECTION_RATIO = 3.0f;
// Fan durduktan sonraki titreşim, testin başındaki fan kapalı değerinin en fazla bu katı olmalıdır.
constexpr float FAN_VIBRATION_FINAL_OFF_MAXIMUM_RATIO = 2.0f;

// ---- Uzun süreli test (endurance_test) ----
// Fanın normal gücü ve anomaliyi canlandırmak için kullanılan güç (yüzde).
constexpr int ENDURANCE_NORMAL_PWM_PERCENT = 70;
constexpr int ENDURANCE_ANOMALY_PWM_PERCENT = 100;
// Kalibrasyondan önce fanın normal güçte çalıştırıldığı süre. Akım okumasının açılıştan sonraki
// kayması ve fanın ısınması bu sürede oturur.
constexpr uint32_t ENDURANCE_WARMUP_SECONDS = 180;
// Kalibrasyondan sonra fanın normal güçte tutulduğu süre. Bu sürede hiç alarm çıkmamalıdır.
constexpr uint32_t ENDURANCE_NORMAL_HOLD_SECONDS = 1800;
// Anomali denemesi: fan ENDURANCE_ANOMALY_SECONDS boyunca anomali gücünde, sonra
// ENDURANCE_RECOVERY_SECONDS boyunca normal güçte çalışır. Bu, ENDURANCE_ANOMALY_CYCLE_COUNT kez tekrarlanır.
constexpr uint32_t ENDURANCE_ANOMALY_CYCLE_COUNT = 5;
constexpr uint32_t ENDURANCE_ANOMALY_SECONDS = 30;
constexpr uint32_t ENDURANCE_RECOVERY_SECONDS = 60;
// Sıcaklık için eklenen fazlar: başta fan kapalı (başlangıç sıcaklığı), anomali denemelerinden sonra
// fan sürekli ENDURANCE_ANOMALY_PWM_PERCENT'te, en sonda fan kapalı (soğuma).
constexpr uint32_t ENDURANCE_REST_SECONDS = 300;
constexpr uint32_t ENDURANCE_FULL_POWER_SECONDS = 600;
constexpr uint32_t ENDURANCE_COOLDOWN_SECONDS = 600;
constexpr uint32_t ENDURANCE_TEMPERATURE_INTERVAL_MS = 1000;
// Art arda iki sıcaklık okuması arasında izin verilen en büyük fark. Prob avuçta tutulurken fark
// saniyede yaklaşık 0,5 °C çıktı (2026-12-23); motor gövdesi daha yavaş ısınır. Daha büyük bir
// fark ısınmayı değil, elektriksel gürültüyü ya da gevşek ucu gösterir.
constexpr float ENDURANCE_TEMPERATURE_MAXIMUM_STEP_C = 1.0f;
// Ürünün varsayılan sıcaklık alarm eşiği (device_config.h, DEFAULT_TEMPERATURE_THRESHOLD_C).
constexpr float ENDURANCE_TEMPERATURE_THRESHOLD_C = 50.0f;
// Bu kadar saniyede bir özet satırı yazılır.
constexpr uint32_t ENDURANCE_SUMMARY_INTERVAL_SECONDS = 60;
// Kalibrasyonda en fazla bu kadar pencere denenir; geçerli pencere sayısı yetmezse test durur.
constexpr uint32_t ENDURANCE_CALIBRATION_MAX_WINDOWS = 30;
// Bir pencere bu süreden uzun sürerse yavaş sayılır (1 saniye + %5).
constexpr uint32_t ENDURANCE_SLOW_WINDOW_US = 1050000;

// Aşağıdaki değerler asıl uygulamadakilerle (src/apps/device/device_config.h) aynı tutulmalıdır.
// Test, ürünün kalibrasyon ve alarm kurallarını sınar; değerler farklı olursa sonuç ürünü göstermez.
// CALIBRATION_WINDOW_COUNT
constexpr uint32_t ENDURANCE_CALIBRATION_WINDOW_COUNT = 10;
// THRESHOLD_SIGMA_MULTIPLIER
constexpr double ENDURANCE_THRESHOLD_SIGMA_MULTIPLIER = 3.0;
// CALIBRATION_MINIMUM_MARGIN_VIBRATION_RATIO ve CALIBRATION_MINIMUM_MARGIN_CURRENT_MA (gerçek sensör)
constexpr double ENDURANCE_MARGIN_VIBRATION_RATIO = 0.10;
constexpr double ENDURANCE_MARGIN_CURRENT_MA = 50.0;
// CURRENT_SENSOR_POLARITY: ACS712'nin IP+ ve IP- uçları ters bağlıyken -1.
constexpr int ENDURANCE_CURRENT_POLARITY = -1;
// CURRENT_SAMPLES_PER_TICK: her 2 ms'lik adımda alınan ADC örneği sayısı.
constexpr uint32_t ENDURANCE_CURRENT_SAMPLES_PER_TICK = 2;
// MINIMUM_VALID_SAMPLE_RATIO: penceredeki ivme örneklerinin bu oranından azı okunabildiyse
// titreşim değeri geçersiz sayılır.
constexpr float ENDURANCE_MINIMUM_VALID_SAMPLE_RATIO = 0.9f;
// VIBRATION_DECIMALS, CURRENT_DECIMALS, CALIBRATION_CURRENT_STD_DECIMALS: kalibrasyon sonucunun
// yuvarlanması. Ürün eşiği yuvarlanmış hâliyle kullandığı için test de öyle kullanır.
constexpr int ENDURANCE_VIBRATION_DECIMALS = 4;
constexpr int ENDURANCE_CURRENT_DECIMALS = 1;
constexpr int ENDURANCE_CURRENT_STD_DECIMALS = 2;

// ---- PWM ve akım örnekleme deneyi (pwm_sampling_test) ----
// Akımın ölçüldüğü fan kademeleri (yüzde). 0, fan kapalıyken üç yöntemin aynı sonucu verdiğini gösterir.
constexpr int PWM_EXPERIMENT_LEVELS_PERCENT[] = {0, 40, 70, 100};
// Her kademede üç yöntemin her biri bu kadar kez, sırayla (A, B, C, A, B, C ...) ölçülür. Sırayla
// ölçmek, akımın zamanla kayması üç yönteme eşit dağılsın diyedir.
constexpr uint32_t PWM_EXPERIMENT_REPETITIONS = 5;
// Kademe değiştikten sonra fanın hızının oturması için beklenen süre.
constexpr uint32_t PWM_EXPERIMENT_SETTLE_MS = 3000;
// Örnekleme adımı ve bir ölçümdeki adım sayısı: ürünle aynı, 2000 µs ve 500 adım (1 saniye).
constexpr uint32_t PWM_EXPERIMENT_TICK_US = 2000;
constexpr uint32_t PWM_EXPERIMENT_TICKS = 500;
// Ürünle aynı: her adımda iki örnek.
constexpr uint32_t PWM_EXPERIMENT_SAMPLES_PER_TICK = 2;
// Rastgele kaydırmanın üst sınırı. Bir PWM periyodu (1000 Hz için 1000 µs) seçildi: kaydırma
// 0-999 µs arasında eşit dağılırsa örnekler PWM periyodunun her anına eşit sıklıkta düşer.
constexpr uint32_t PWM_EXPERIMENT_DITHER_RANGE_US = 1000;
// Serbest akan ölçümün süresi.
constexpr uint32_t PWM_EXPERIMENT_FREE_RUN_US = 1000000;
// Faz taraması: örneğin adım içindeki anı 0'dan başlayıp bu adımla kaydırılır, her an için bu
// kadar adım (her adımda tek örnek) alınır.
constexpr uint32_t PWM_EXPERIMENT_PHASE_STEP_US = 100;
constexpr uint32_t PWM_EXPERIMENT_PHASE_COUNT = 10;
constexpr uint32_t PWM_EXPERIMENT_PHASE_TICKS = 250;
// Hipotezin değerlendirilmesi (fan %70'te): eşzamanlı yöntem referanstan en az bu kadar sapıyor ve
// rastgele kaydırmalı yöntem referansa en fazla bu kadar yakınsa hipotez doğrulanmış sayılır.
constexpr float PWM_EXPERIMENT_CONFIRM_DIFFERENCE_MA = 30.0f;
constexpr float PWM_EXPERIMENT_AGREE_DIFFERENCE_MA = 15.0f;
constexpr int PWM_EXPERIMENT_EVALUATION_LEVEL_PERCENT = 70;
// Yöntem D (açık kısımda örnekleme): faz taramasında en yüksek ile en düşük değer arasındaki fark
// bundan küçükse PWM'in açık ve kapalı kısmı ayırt edilemiyor sayılır (fan kapalı ya da %100).
// O durumda D, doluluk çarpanı kullanmadan doğrudan ortalama alır.
constexpr float PWM_EXPERIMENT_MINIMUM_PHASE_SPREAD_MA = 40.0f;
// Yöntem E: PWM frekansı, 2 ms'lik örnekleme adımıyla kilitlenmeyecek bir değere alınır.
// 1050 Hz'te PWM periyodu 952,4 µs ve 2000 / 952,4 = 2,10: her adımda faz, periyodun onda biri
// kadar ilerler; 500 adımlık pencerede periyodun 10 noktası eşit sayıda (tam 50 tur) örneklenir.
constexpr uint32_t PWM_EXPERIMENT_DEFAULT_FREQUENCY_HZ = 1000;
constexpr uint32_t PWM_EXPERIMENT_E_FREQUENCY_HZ = 1050;
// Frekans değiştikten sonra fanın oturması için beklenen süre.
constexpr uint32_t PWM_EXPERIMENT_FREQUENCY_SETTLE_MS = 1500;

// Vurma testi: kullanıcı masaya vururken her biri 1 saniyelik bu kadar titreşim ölçümü yapılır.
// En büyük değer, kart dururken ölçülen değerin en az TAP_MINIMUM_RATIO katı olmalıdır.
constexpr uint32_t TAP_MEASUREMENT_COUNT = 5;
// Geri sayım uzun tutuldu: seri ekran geride kalsa da kullanıcı vurmaya hazırlanabilsin.
constexpr uint32_t TAP_COUNTDOWN_SECONDS = 10;
constexpr float TAP_MINIMUM_RATIO = 3.0f;

// ======================================================================
// MAX31865 ve PT100 (pt100_test)
// ======================================================================

// PT100'ün kablo sayısı. 3 telli prob kullanılıyorsa true yapılır; 2 ve 4 telli bağlantıda false kalır.
// Modülün üstündeki lehim köprüleri de kablo sayısına uygun olmalıdır (PT100-TESTI.md).
constexpr bool PT100_THREE_WIRE = false;
// PT100'ün 0 °C'deki direnci.
constexpr float PT100_NOMINAL_OHM = 100.0f;
// Modüldeki referans direncinin (RREF) iki yaygın değeri. Test hangisinin takılı olduğunu ölçümden bulur.
constexpr float MAX31865_RREF_PT100_BOARD_OHM = 430.0f;
constexpr float MAX31865_RREF_PT1000_BOARD_OHM = 4300.0f;
// Hesaplanan direnç bu aralıktaysa denenen RREF değeri doğru sayılır (yaklaşık -50 ile 130 °C).
constexpr float PT100_PLAUSIBLE_MINIMUM_OHM = 80.0f;
constexpr float PT100_PLAUSIBLE_MAXIMUM_OHM = 150.0f;

// Modül bulunamazsa deneme bu aralıkla tekrarlanır; art arda bu kadar başarı istenir.
constexpr uint32_t MAX31865_RETRY_INTERVAL_MS = 500;
constexpr uint32_t MAX31865_REQUIRED_HITS = 3;

constexpr uint32_t PT100_RAW_SAMPLE_COUNT = 10;
constexpr uint32_t PT100_ROOM_SAMPLE_COUNT = 30;
// Oda sıcaklığı için makul aralık ve art arda ölçümlerin standart sapmasının üst sınırı.
constexpr float PT100_ROOM_MINIMUM_C = 10.0f;
constexpr float PT100_ROOM_MAXIMUM_C = 40.0f;
constexpr float PT100_MAXIMUM_DEVIATION_C = 0.2f;
// Isıtma adımı: prob elle tutulurken sıcaklık en az bu kadar artmalıdır.
constexpr uint32_t PT100_HEAT_COUNTDOWN_SECONDS = 5;
constexpr uint32_t PT100_HEAT_DURATION_SECONDS = 40;
constexpr float PT100_HEAT_MINIMUM_RISE_C = 2.0f;

// ---- PT100 teşhis testi (pt100_noise_test) ----
// Fan kademeleri (yüzde). İlk ve son kademede fan kapalıdır; hatanın fana bağlı olduğunu gösterirler.
constexpr int NOISE_TEST_LEVELS_PERCENT[] = {0, 70, 100, 0};
constexpr uint32_t NOISE_TEST_SETTLE_MS = 2000;
// Her kademede, her SPI hızında yazılıp geri okunan değer sayısı.
constexpr uint32_t NOISE_TEST_LINK_COUNT = 1000;
constexpr uint32_t NOISE_TEST_SLOW_CLOCK_HZ = 100000;
constexpr uint32_t NOISE_TEST_READ_COUNT = 100;
// Her kademede ayrıntısı yazılan en fazla bozuk okuma sayısı.
constexpr uint32_t NOISE_TEST_MAX_DETAIL_LINES = 12;
