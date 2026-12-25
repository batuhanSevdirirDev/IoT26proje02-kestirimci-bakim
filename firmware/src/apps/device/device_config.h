#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config.h"

// Asıl uygulamanın (device hedeflerinin) derleme seçenekleri ve bütün sayısal ayarları bu dosyadadır.
// Test hedeflerinin ayarları include/config.h dosyasındadır. Bu dosya oradaki seri ekran ve fan
// ayarlarını aynen kullanır: SERIAL_BAUD_RATE, SERIAL_START_DELAY_MS, FAN_SOFT_START_STEP_PERCENT,
// FAN_SOFT_START_STEP_DELAY_MS, FAN_SETTLE_MS.

// ======================================================================
// Derleme seçenekleri
// ======================================================================
// Seçenekler platformio.ini dosyasında -D ile verilir. Önişlemci #if ile karşılaştırabilsin diye
// alabilecekleri değerler #define ile tanımlanır.

// Sensör kaynakları.
#define SOURCE_MOCK 1
#define SOURCE_MPU6050 2
#define SOURCE_ESP_ADC 3
#define SOURCE_ADS1115 4
#define SOURCE_MAX31865 5
#define SOURCE_PT100_ADS1115 6

// Ağ kipi.
#define NETWORK_MODE_ACCESS_POINT 1
#define NETWORK_MODE_STATION 2

// Fan çıkışı. FAN_OUTPUT_NONE ile pinlere hiçbir şey yazılmaz; fan modülü bağlı değilken kullanılır.
#define FAN_OUTPUT_L9110 1
#define FAN_OUTPUT_NONE 2

// Sahte veri senaryoları. Sayılar lib/device_logic/mock_models.h içindeki MockScenario sırasıyla aynıdır.
#define MOCK_SCENARIO_NORMAL 0
#define MOCK_SCENARIO_IMBALANCE 1
#define MOCK_SCENARIO_OVERLOAD 2
#define MOCK_SCENARIO_SENSOR_FAULT 3

// Sahte kaynakların senaryo saatinin başladığı an.
#define CLOCK_START_FIRST_MQTT_CONNECT 1
#define CLOCK_START_BOOT 2

// Harici bağlantı LED'i (GPIO4) takılıysa 1 yapılır ve include/pins.h dosyasına
// PIN_LINK_LED = 4 eklenir. Takılı değilse bağlantı durumu yalnızca seri ekranda izlenir.
#ifndef LINK_LED_INSTALLED
#define LINK_LED_INSTALLED 0
#endif

// ---- Seçeneklerin denetimi ----
// Eksik ya da geçersiz bir seçenek derlemeyi anlaşılır bir mesajla durdurur.
#if !defined(NETWORK_MODE) || \
    (NETWORK_MODE != NETWORK_MODE_ACCESS_POINT && NETWORK_MODE != NETWORK_MODE_STATION)
#error "NETWORK_MODE tanımlı değil ya da geçersiz. platformio.ini dosyasındaki hedefe bakın."
#endif

#if !defined(FAN_OUTPUT) || (FAN_OUTPUT != FAN_OUTPUT_L9110 && FAN_OUTPUT != FAN_OUTPUT_NONE)
#error "FAN_OUTPUT tanımlı değil ya da geçersiz. platformio.ini dosyasındaki hedefe bakın."
#endif

#if !defined(VIBRATION_SOURCE) || !defined(CURRENT_SOURCE) || !defined(TEMPERATURE_SOURCE)
#error "VIBRATION_SOURCE, CURRENT_SOURCE ve TEMPERATURE_SOURCE tanımlı olmalı."
#endif

// Bu sürümde yazılmış kaynaklar: titreşim için sahte ve MPU, akım için sahte ve ESP32 ADC,
// sıcaklık için sahte ve MAX31865. ADS1115 kaynakları parça gelince yazılacak.
#if VIBRATION_SOURCE != SOURCE_MOCK && VIBRATION_SOURCE != SOURCE_MPU6050
#error "Bu titreşim kaynağı henüz yazılmadı. VIBRATION_SOURCE=SOURCE_MOCK ya da SOURCE_MPU6050 kullanın."
#endif
#if CURRENT_SOURCE != SOURCE_MOCK && CURRENT_SOURCE != SOURCE_ESP_ADC
#error "Bu akım kaynağı henüz yazılmadı. CURRENT_SOURCE=SOURCE_MOCK ya da SOURCE_ESP_ADC kullanın."
#endif
#if TEMPERATURE_SOURCE != SOURCE_MOCK && TEMPERATURE_SOURCE != SOURCE_MAX31865
#error "Bu sıcaklık kaynağı henüz yazılmadı. TEMPERATURE_SOURCE=SOURCE_MOCK ya da SOURCE_MAX31865 kullanın."
#endif

#if !defined(MOCK_SCENARIO) || MOCK_SCENARIO < MOCK_SCENARIO_NORMAL || \
    MOCK_SCENARIO > MOCK_SCENARIO_SENSOR_FAULT
#error "MOCK_SCENARIO tanımlı değil ya da geçersiz. platformio.ini dosyasındaki hedefe bakın."
#endif

#if !defined(MOCK_SCENARIO_CLOCK_START) || (MOCK_SCENARIO_CLOCK_START != CLOCK_START_FIRST_MQTT_CONNECT && \
                                            MOCK_SCENARIO_CLOCK_START != CLOCK_START_BOOT)
#error "MOCK_SCENARIO_CLOCK_START tanımlı değil ya da geçersiz. platformio.ini dosyasındaki hedefe bakın."
#endif

#if !defined(MOCK_RANDOM_SEED)
#error "MOCK_RANDOM_SEED tanımlı olmalı. platformio.ini dosyasındaki hedefe bakın."
#endif

// ======================================================================
// Seri ekran
// ======================================================================
// Seri ekrana giden satırlar önce bu büyüklükteki bellek alanına yazılır ve arka planda gönderilir.
// Böylece bir satır yazan görev, satır 115200 baud'da tamamen gidene kadar beklemez.
constexpr size_t SERIAL_TX_BUFFER_SIZE = 2048;

// ======================================================================
// Örnekleme
// ======================================================================
// Örnekleme görevi her 2 ms'de bir uyanır; 500 uyanış 1 saniyelik bir pencere eder.
constexpr uint32_t SAMPLE_TICK_MS = 2;
constexpr uint32_t TICKS_PER_WINDOW = 500;
// Bir uyanış bir öncekinden bu süreden daha geç gelirse geç kalmış sayılır.
constexpr uint32_t LATE_TICK_LIMIT_US = 2500;
// Pencerede beklenen örneklerin bu oranından azı alınabildiyse titreşim değeri geçersiz sayılır.
constexpr float MINIMUM_VALID_SAMPLE_RATIO = 0.9f;
// Gerçek akım kaynağı her uyanışta bu kadar ADC örneği alır.
constexpr uint32_t CURRENT_SAMPLES_PER_TICK = 2;

// Titreşim sensörü açılışta bulunamazsa bu kadar pencerede (saniyede) bir yeniden denenir.
constexpr uint32_t MPU_START_RETRY_WINDOWS = 5;

// ======================================================================
// Sıcaklık
// ======================================================================
constexpr uint32_t TEMPERATURE_READ_INTERVAL_MS = 1000;
// Sunucunun kabul ettiği aralık. Bu aralığın dışındaki okuma geçersiz sayılır.
constexpr float TEMPERATURE_VALID_MINIMUM_C = -50.0f;
constexpr float TEMPERATURE_VALID_MAXIMUM_C = 250.0f;
// Takılı MAX31865 modülündeki referans direnci. 2026-12-23'te pt100_test ile ölçümden bulundu;
// direncin üstündeki 431 yazısı da 430 ohm demektir.
constexpr float MAX31865_RREF_OHM = MAX31865_RREF_PT100_BOARD_OHM;

// ======================================================================
// Kalibrasyon
// ======================================================================
// Bu kadar geçerli pencere toplanınca eşikler hesaplanır.
constexpr uint32_t CALIBRATION_WINDOW_COUNT = 10;
// Bu kadar pencere içinde yeterli geçerli pencere toplanamazsa kalibrasyon başarısız olur.
constexpr uint32_t CALIBRATION_MAX_WINDOWS = 30;
// Eşik = ortalama + THRESHOLD_SIGMA_MULTIPLIER × standart sapma.
constexpr double THRESHOLD_SIGMA_MULTIPLIER = 3.0;
// Eşiğin ortalamadan en az bu kadar yukarıda olması: eşik = ortalama + (3σ ile bu paydan büyüğü).
// Sahte veriyle 0'dır; böylece eşikler simülatörle aynı çıkar.
// Titreşim: gerçek sensörde ortalamanın %10'u. 10 saniyelik kalibrasyon titreşimin yavaş oynamasını
// yakalayamıyor: iki uzun testte (2026-12-21 ve 2026-12-23) 30 dakikada 20'şer yanlış alarm çıktı.
// Üç uzun testin verisinde kalibrasyon 60 farklı anda başlatılıp hesaplandı; %10 payla hiçbirinde
// yanlış alarm çıkmadı. Fan %70 ile %100 arasındaki titreşim farkı montaja bağlıdır; fark %10'a
// yakınsa bu pay anomaliyi kaçırabilir.
#if VIBRATION_SOURCE == SOURCE_MOCK
constexpr double CALIBRATION_MINIMUM_MARGIN_VIBRATION_RATIO = 0.0;
#else
constexpr double CALIBRATION_MINIMUM_MARGIN_VIBRATION_RATIO = 0.10;
#endif
// Akım: ESP32 ADC'siyle 50 mA. 2026-12-21 ölçümlerinde fan kapalıyken akım okuması açılıştan sonra
// 30-47 mA kaydı; bu kayma 3σ'yı (yaklaşık 18 mA) geçiyor ve normal çalışmada yanlış alarm verebilir.
// Pay, %70 (yaklaşık 158 mA) ile %100 (225-245 mA) arasındaki farktan küçük kalmalıdır; aksi hâlde
// %100'deki anomali yakalanmaz. Değer uzun süreli testle (endurance_test) doğrulanacak.
#if CURRENT_SOURCE == SOURCE_MOCK
constexpr double CALIBRATION_MINIMUM_MARGIN_CURRENT_MA = 0.0;
#else
constexpr double CALIBRATION_MINIMUM_MARGIN_CURRENT_MA = 50.0;
#endif

// ======================================================================
// Gönderilen sayıların ondalık basamak sayıları (simülatörle aynı)
// ======================================================================
constexpr int VIBRATION_DECIMALS = 4;
constexpr int CURRENT_DECIMALS = 1;
constexpr int TEMPERATURE_DECIMALS = 2;
// Kalibrasyon mesajında akımın standart sapması 2 ondalıkla yazılır.
constexpr int CALIBRATION_CURRENT_STD_DECIMALS = 2;

// ======================================================================
// Eşik denetimi
// ======================================================================
constexpr float DEFAULT_TEMPERATURE_THRESHOLD_C = 50.0f;

// ======================================================================
// Akım (gerçek ADC kaynağı kullanır)
// ======================================================================
// ACS712'nin IP+ ve IP- uçları ters bağlı olduğu sürece -1, bağlantı düzeltilince +1.
constexpr int CURRENT_SENSOR_POLARITY = -1;
// Bundan küçük artı akım 0 gönderilir.
constexpr float CURRENT_ZERO_DEADBAND_MA = 50.0f;
// Bu değere kadar eksi akım da 0 gönderilir; daha eksi değer "aralık dışı" sayılır. Sıfır noktası
// açılıştan sonra kaydığı için fan dururken akım eksi okunur (2026-12-23 uzun testlerinde en düşük
// -69 mA). Sınır 50 mA iken bu okumalar sensör arızası sayılıyor ve LED yanıp sönüyordu.
constexpr float CURRENT_NEGATIVE_TOLERANCE_MA = 100.0f;
// Bundan büyük akım sensör arızası sayılır. Fan %100'de en fazla yaklaşık 250 mA çekti (2026-12-24
// ölçümü); bu kadar büyük bir değer gerçek akım olamaz. ACS712'nin OUT kablosu çıkınca pin boşta kalır
// ve rastgele bir gerilim okur; hesap bundan 39 A'e kadar bir akım çıkarabilir. Sınır olmasaydı bu değer
// akım alarmı başlatırdı. Fanın yerine daha çok akım çeken bir motor takılırsa sınır yükseltilmelidir.
constexpr float CURRENT_MAXIMUM_PLAUSIBLE_MA = 2000.0f;
// Sıfır noktası fan dururken bu kadar örneğin ortalamasıdır.
constexpr uint32_t CURRENT_ZERO_SAMPLE_COUNT = 1000;
// ESP32'nin ADC'si 11 dB zayıflatmada yaklaşık 3,1 V'ta ölçme aralığının sonuna gelir. Penceredeki
// bir örnek bu gerilime ulaşırsa akım "aralık dışı" sayılır. Örnekler analogReadMilliVolts ile
// alındığı için ham ADC sayısı (4095) yerine gerilime bakılır.
constexpr float CURRENT_ADC_SATURATION_MILLIVOLTS = 3100.0f;

// ======================================================================
// Fan
// ======================================================================
// Kalıcı ayarlarda PWM yoksa açılışta fan bu güce çıkarılır (simülatörle aynı).
constexpr uint8_t DEFAULT_PWM_PERCENT = 60;

// ======================================================================
// Ağ ve sunucu bulma
// ======================================================================
// ESP32'nin kendi ağındaki adresi ve alt ağ maskesi. Açıkça yazılır, çünkü bilgisayardaki
// güvenlik duvarı kuralları 192.168.4.0/24 alt ağına göre yazılır.
constexpr uint8_t AP_LOCAL_IP[4] = {192, 168, 4, 1};
constexpr uint8_t AP_SUBNET_MASK[4] = {255, 255, 255, 0};
constexpr uint16_t MQTT_PORT = 1883;
constexpr uint16_t SERVER_HTTP_PORT = 8080;
// ESP32 ağ şifresinin uzunluk sınırları (WPA2).
constexpr size_t AP_PASSWORD_MINIMUM_LENGTH = 8;
constexpr size_t AP_PASSWORD_MAXIMUM_LENGTH = 63;
constexpr size_t AP_SSID_MAXIMUM_LENGTH = 32;
constexpr uint8_t AP_CHANNEL_MINIMUM = 1;
constexpr uint8_t AP_CHANNEL_MAXIMUM = 13;
// ESP32'nin erişim noktası kipinde kabul edebildiği en fazla cihaz sayısı.
constexpr uint8_t AP_MAX_CONNECTIONS_LIMIT = 10;
// Sunucu aranırken bağlı cihazların listesi bu aralıkla yeniden okunur.
constexpr uint32_t BROKER_CANDIDATE_REFRESH_MS = 3000;
// Bir adayın 1883 portuna bağlantı denemesinin süre sınırı.
constexpr int32_t BROKER_PROBE_TIMEOUT_MS = 500;
// MQTT bağlantısı bu süre içinde kurulmazsa aday bırakılır.
constexpr uint32_t BROKER_CONNECT_TIMEOUT_MS = 15000;
// Bırakılan aday bu süre boyunca denenmez.
constexpr uint32_t BROKER_REJECT_COOLDOWN_MS = 30000;
// Kopan bağlantı bu süre içinde aynı adrese yeniden kurulamazsa arama baştan başlar.
constexpr uint32_t BROKER_LOST_AFTER_MS = 15000;
// Bağlantı beklenirken ve bağlıyken bağlantı durumuna bu aralıkla bakılır.
constexpr uint32_t BROKER_CONNECTION_POLL_MS = 100;
constexpr uint32_t BROKER_MONITOR_POLL_MS = 500;
// Aynı anda beklemede tutulan (atlanan) en fazla aday sayısı.
constexpr size_t BROKER_COOLDOWN_CAPACITY = 8;
// Bağlı cihaz listesinde tutulan en fazla aday sayısı.
constexpr size_t BROKER_CANDIDATE_CAPACITY = 12;
constexpr uint32_t STATION_EVENT_QUEUE_LENGTH = 8;
// Ağa bağlı cihaz yokken bu aralıkla seri ekrana yazılır.
constexpr uint32_t NO_STATION_LOG_INTERVAL_MS = 10000;

// ======================================================================
// MQTT
// ======================================================================
// Broker, 1,5 × 15 = yaklaşık 22 saniye cihazdan haber alamazsa son vasiyet mesajını yayınlar.
constexpr int MQTT_KEEPALIVE_SECONDS = 15;
constexpr int MQTT_RECONNECT_TIMEOUT_MS = 5000;
constexpr int MQTT_BUFFER_SIZE = 512;
// İstemci oluşturulurken verilen geçici adres. İstemci gerçek adres verilmeden başlatılmaz.
constexpr char MQTT_PLACEHOLDER_URI[] = "mqtt://192.168.4.1:1883";
// "mqtt://255.255.255.255:65535" ve sondaki '\0' için yeterli uzunluk.
constexpr size_t MQTT_URI_BUFFER_SIZE = 32;
constexpr size_t PAYLOAD_BUFFER_SIZE = 512;
constexpr size_t COMMAND_PAYLOAD_MAX_BYTES = 256;

// ======================================================================
// Kuyruklar
// ======================================================================
constexpr uint32_t MEASUREMENT_QUEUE_LENGTH = 4;
constexpr uint32_t COMMAND_QUEUE_LENGTH = 8;
constexpr uint32_t PUBLISHED_QUEUE_LENGTH = 16;
// Ana döngüden yayın görevine giden mesajların kuyruğu.
constexpr uint32_t OUTGOING_QUEUE_LENGTH = 8;
// Yayın görevinin alarm olaylarının mesaj kimliğini ana döngüye bildirdiği kuyruk.
constexpr uint32_t PUBLISH_RESULT_QUEUE_LENGTH = 16;
constexpr size_t ALARM_OUTBOX_CAPACITY = 16;
// Gönderilen bir alarm olayının broker onayı bu süre içinde gelmezse olay yeniden gönderilir.
constexpr uint32_t ALARM_ACK_TIMEOUT_MS = 10000;
// Mesaj kimliği ana döngüye ulaşmadan gelen onayların tutulduğu yer.
constexpr size_t UNMATCHED_ACK_CAPACITY = 8;
// 600 kayıt, saniyede birden 10 dakika eder.
constexpr size_t TELEMETRY_BACKLOG_CAPACITY = 600;
constexpr uint32_t TELEMETRY_BACKLOG_SEND_PER_SECOND = 20;
constexpr uint32_t TELEMETRY_BACKLOG_SEND_INTERVAL_MS = 1000 / TELEMETRY_BACKLOG_SEND_PER_SECOND;

// ======================================================================
// Saat
// ======================================================================
constexpr char CLOCK_HTTP_PATH[] = "/api/health";
constexpr uint16_t CLOCK_HTTP_TIMEOUT_MS = 2000;
// Bağlıyken saat bu aralıkla yeniden alınır.
constexpr uint32_t CLOCK_RESYNC_INTERVAL_MS = 1800000;
// Saat alınamadıysa bağlıyken bu aralıkla yeniden denenir.
constexpr uint32_t CLOCK_RETRY_INTERVAL_MS = 60000;
// 1 Ocak 2020. Bundan eski saat güvenilmez sayılır; sunucunun sınırıyla aynıdır.
constexpr int64_t EARLIEST_TRUSTED_EPOCH_SECONDS = 1577836800;
// Date başlığındaki saniye yuvarlanmadan kesilmiştir; gerçek an o saniyenin içinde herhangi bir
// yerdedir. Ortalama olarak saniyenin ortası alınır.
constexpr int64_t HTTP_DATE_ROUNDING_MS = 500;

// ======================================================================
// Görevler
// ======================================================================
// Arduino loop 1. çekirdekte, 1 önceliğiyle çalışır. Wi-Fi ve TCP/IP 0. çekirdektedir.
constexpr int APP_TASK_CORE = 1;
constexpr uint32_t SAMPLER_TASK_STACK_BYTES = 4096;
constexpr uint32_t SAMPLER_TASK_PRIORITY = 5;
constexpr uint32_t TEMPERATURE_TASK_STACK_BYTES = 4096;
constexpr uint32_t TEMPERATURE_TASK_PRIORITY = 2;
constexpr uint32_t DISCOVERY_TASK_STACK_BYTES = 8192;
constexpr uint32_t DISCOVERY_TASK_PRIORITY = 1;
constexpr uint32_t PUBLISH_TASK_STACK_BYTES = 4096;
constexpr uint32_t PUBLISH_TASK_PRIORITY = 2;
// Ana döngü ölçüm kuyruğunu en fazla bu kadar bekler. Bekleme sırasında işlemci diğer görevlere
// geçer; süre LED ve fanın zamanlaması için yeterince kısadır.
constexpr uint32_t LOOP_IDLE_WAIT_MS = 10;

// ======================================================================
// Seri ekran satırları
// ======================================================================
constexpr uint32_t STATUS_LINE_INTERVAL_MS = 60000;
constexpr uint32_t BOOT_ERROR_LOG_INTERVAL_MS = 5000;
// Bir sensörden açılıştan beri hiç geçerli değer gelmediyse bu aralıkla yazılır.
constexpr uint32_t NO_VALID_VALUE_LOG_INTERVAL_MS = 10000;

// ======================================================================
// LED gösterimleri
// ======================================================================
constexpr uint32_t LED_SLOW_BLINK_MS = 500;
constexpr uint32_t LED_FAST_BLINK_MS = 150;
constexpr uint32_t LED_BOOT_ERROR_BLINK_MS = 50;
constexpr uint32_t LED_LINK_BLINK_MS = 1000;
// Sensör arızası gösterimi: 2 saniyede bir iki kısa yanma.
constexpr uint32_t LED_DOUBLE_BLINK_PERIOD_MS = 2000;
constexpr uint32_t LED_DOUBLE_BLINK_ON_MS = 150;
// Bağlantı LED'inin gösterimi bu aralıkla yeniden belirlenir.
constexpr uint32_t LINK_LED_REFRESH_MS = 500;
