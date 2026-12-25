#pragma once

#include <stddef.h>

#include "app/calibration_runner.h"
#include "command_rules.h"
#include "common_texts.h"
#include "device_state.h"
#include "mock_models.h"
#include "sensors/sensor_types.h"

// Asıl uygulamanın seri ekrana yazdığı metinler. Bütün testlerin ortak kullandığı metinler
// common_texts.h dosyasındadır.
//
// TEXT_ ile başlayanlar logLine'a biçim olarak verilir; içlerinde yüzde işareti %% yazılır.
// Tablolardaki ve TEXT_ ile başlamayan metinler düz metindir ve biçimdeki bir %s yerine konur.
// Her tablonun sırası ilgili enum ile aynıdır; uzunlukları static_assert ile enum'un Count değerine
// bağlıdır.

// ======================================================================
// Tablolar
// ======================================================================

// Sıra SensorChannel ile aynıdır.
constexpr const char* CHANNEL_DISPLAY_NAMES[] = {"titreşim", "akım", "sıcaklık"};
static_assert(sizeof(CHANNEL_DISPLAY_NAMES) / sizeof(CHANNEL_DISPLAY_NAMES[0]) ==
                  static_cast<size_t>(SensorChannel::Count),
              "CHANNEL_DISPLAY_NAMES, SensorChannel ile aynı sayıda olmalı");

// Sıra SensorStatus ile aynıdır.
constexpr const char* SENSOR_STATUS_NAMES[] = {"geçerli", "başlatılamadı", "okuma hatası",
                                               "aralık dışı", "sensör arıza bildirdi"};
static_assert(sizeof(SENSOR_STATUS_NAMES) / sizeof(SENSOR_STATUS_NAMES[0]) ==
                  static_cast<size_t>(SensorStatus::Count),
              "SENSOR_STATUS_NAMES, SensorStatus ile aynı sayıda olmalı");

// Sıra CommandRejectReason ile aynıdır.
constexpr const char* COMMAND_REJECT_REASON_TEXTS[] = {
    "sebep yok",
    "JSON okunamadı",
    "JSON bir nesne değil",
    "cmd alanı yok ya da metin değil",
    "bilinmeyen komut; izin verilenler calibrate, set_threshold, set_pwm",
    "params alanı bir nesne değil",
    "calibrate komutu parametre almaz",
    "parametre eksik, fazla ya da adı yanlış",
    "parametre bir sayı değil",
    "pwm bir tam sayı olmalı",
    "parametre izin verilen aralığın dışında (temp 20-100, pwm 0-100)"};
static_assert(sizeof(COMMAND_REJECT_REASON_TEXTS) / sizeof(COMMAND_REJECT_REASON_TEXTS[0]) ==
                  static_cast<size_t>(CommandRejectReason::Count),
              "COMMAND_REJECT_REASON_TEXTS, CommandRejectReason ile aynı sayıda olmalı");

// Sıra CalibrationPhase ile aynıdır.
constexpr const char* CALIBRATION_PHASE_NAMES[] = {"yok", "ölçüm toplanıyor", "hazır"};
static_assert(sizeof(CALIBRATION_PHASE_NAMES) / sizeof(CALIBRATION_PHASE_NAMES[0]) ==
                  static_cast<size_t>(CalibrationPhase::Count),
              "CALIBRATION_PHASE_NAMES, CalibrationPhase ile aynı sayıda olmalı");

// Sıra MockScenario ile aynıdır.
constexpr const char* MOCK_SCENARIO_NAMES[] = {"normal", "imbalance (titreşim artışı)",
                                               "overload (aşırı yük)",
                                               "sensor_fault (sıcaklık sensörü arızası)"};
static_assert(sizeof(MOCK_SCENARIO_NAMES) / sizeof(MOCK_SCENARIO_NAMES[0]) ==
                  static_cast<size_t>(MockScenario::Count),
              "MOCK_SCENARIO_NAMES, MockScenario ile aynı sayıda olmalı");

constexpr char SOURCE_NAME_MOCK[] = "sahte";
constexpr char SOURCE_NAME_MPU[] = "MPU-6050/6500 (I2C)";
constexpr char SOURCE_NAME_ESP_ADC[] = "ESP32 ADC (GPIO34)";
constexpr char SOURCE_NAME_MAX31865[] = "MAX31865 + PT100 (SPI)";

// ---- Gerçek kaynaklar ----
constexpr char MPU_MODEL_NAME_MPU6050[] = "MPU-6050";
constexpr char MPU_MODEL_NAME_MPU6500_FAMILY[] = "MPU-6500 ailesi";
constexpr char MPU_MODEL_NAME_UNKNOWN[] = "bilinmeyen çip";
constexpr char TEXT_MPU_SOURCE_READY[] = "Titreşim kaynağı hazır: %s, ±4 g, ivme filtresi 184 Hz.";
constexpr char TEXT_MPU_SETTINGS_LOST[] =
    "Titreşim sensörünün ayarı kaybolmuş ya da okunamadı; çip yeniden ayarlanıyor. Beslemesini denetleyin.";
constexpr char TEXT_CURRENT_ZERO_MEASURED[] =
    "Akım sıfır noktası %.1f mV (fan dururken %lu örnek). Beklenen aralık %.0f-%.0f mV.";
constexpr char TEXT_CURRENT_ZERO_OUT_OF_RANGE[] =
    "Akım sıfır noktası %.1f mV, beklenen aralık %.0f-%.0f mV dışında. ACS712 bağlantısını denetleyin; "
    "fan durdurulup sıfır yeniden ölçülene kadar akım 'aralık dışı' sayılacak.";
constexpr char TEXT_CURRENT_ZERO_RECOVERED[] =
    "Akım sıfır noktası fan dururken yeniden ölçüldü: %.1f mV. Akım artık okunuyor.";
constexpr char TEXT_CURRENT_NEGATIVE[] =
    "Akım eksi çıktı (%.0f mA). OUT kablosunu, IP+/IP- bağlantısını ve CURRENT_SENSOR_POLARITY ayarını denetleyin. "
    "Eksi değerler 'aralık dışı' sayılır. Bu uyarı açılış başına bir kez yazılır.";
constexpr char TEXT_CURRENT_ADC_SATURATED[] =
    "Akım sensörünün çıkışı %.0f mV'a ulaştı; ADC ölçme aralığının sonuna gelindi. Değer 'aralık dışı' "
    "sayılır. Bu uyarı açılış başına bir kez yazılır.";
constexpr char TEXT_CURRENT_IMPLAUSIBLE[] =
    "Akım %.0f mA hesaplandı; fan bu kadar akım çekemez. ACS712'nin OUT kablosunu (GPIO34) denetleyin. Değer "
    "'aralık dışı' sayılır. Bu uyarı açılış başına bir kez yazılır.";
constexpr char TEXT_MAX31865_SOURCE_READY[] = "Sıcaklık kaynağı hazır: MAX31865, PT100, RREF %.0f ohm.";
constexpr char TEXT_MAX31865_FAULT[] =
    "Sıcaklık sensörü arıza bildirdi: arıza register'ı 0x%02X, ham değer %u. PT100 uçlarını denetleyin.";
constexpr char TEXT_MAX31865_NO_REPLY[] =
    "MAX31865 cevap vermiyor. Modülün beslemesini ve SPI bağlantısını denetleyin.";
constexpr char TEXT_MAX31865_RECOVERED[] = "Sıcaklık sensörü yeniden geçerli ölçüm veriyor.";
constexpr char TEXT_SCENARIO_CLOCK_BOOT[] = "açılışta";
constexpr char TEXT_SCENARIO_CLOCK_FIRST_CONNECT[] = "ilk MQTT bağlantısında";
constexpr char TEXT_CONNECTED[] = "bağlı";
constexpr char TEXT_NOT_CONNECTED[] = "bağlı değil";
constexpr char TEXT_CLOCK_STATE_SYNCED[] = "alındı";
constexpr char TEXT_CLOCK_STATE_MISSING[] = "alınmadı";

// ======================================================================
// Açılış
// ======================================================================
constexpr char TEXT_TITLE[] = "IoT26proje02 cihaz yazılımı";
constexpr char TEXT_DEVICE_ID[] = "Cihaz kimliği: %s";
constexpr char TEXT_SOURCES[] = "Sensör kaynakları: titreşim %s, akım %s, sıcaklık %s";
constexpr char TEXT_SCENARIO[] = "Sahte veri senaryosu: %s. Senaryo saati %s başlar.";
constexpr char TEXT_SCENARIO_CLOCK_STARTED[] = "Senaryo saati başladı.";
constexpr char TEXT_SETTINGS_LOADED[] = "Kalıcı ayarlar: sıcaklık eşiği %.1f °C, fan gücü %%%u.";
constexpr char TEXT_SOURCE_BEGIN_FAILED[] = "%s kaynağı (%s) başlatılamadı; okumaları geçersiz sayılacak.";
constexpr char TEXT_NETWORK_ACCESS_POINT_STARTED[] =
    "ağ açıldı: %s, kanal %u, ESP32'nin adresi %u.%u.%u.%u, en fazla %u cihaz.";
constexpr char TEXT_NETWORK_STATION_STARTED[] = "Wi-Fi: %s ağına bağlanılıyor.";
constexpr char TEXT_NETWORK_FAILED[] =
    "Wi-Fi başlatılamadı. Ölçüm ve yerel alarm çalışır, sunucuyla bağlantı kurulmaz.";
constexpr char TEXT_MQTT_INIT_FAILED[] =
    "MQTT istemcisi oluşturulamadı. Ölçüm ve yerel alarm çalışır, sunucuyla bağlantı kurulmaz.";
constexpr char TEXT_DISCOVERY_TASK_FAILED[] = "Sunucu bulma görevi başlatılamadı.";

// ---- Açılış hatası ----
constexpr char TEXT_BOOT_ERROR[] = "AÇILIŞ HATASI: %s Cihaz çalışmaya başlamadı.";
constexpr char TEXT_BOOT_ERROR_DEVICE_ID[] =
    "secrets.h: DEVICE_ID geçersiz. Yalnızca küçük harf, rakam ve tire; 3 ile 32 karakter.";
constexpr char TEXT_BOOT_ERROR_MQTT_USERNAME[] = "secrets.h: MQTT_USERNAME boş.";
constexpr char TEXT_BOOT_ERROR_MQTT_PASSWORD[] =
    "secrets.h: MQTT_PASSWORD boş. Değer, ana klasördeki .env dosyasındaki MQTT_ESP32_PASS'tır.";
constexpr char TEXT_BOOT_ERROR_AP_SSID[] = "secrets.h: AP_SSID boş ya da 32 karakterden uzun.";
constexpr char TEXT_BOOT_ERROR_AP_PASSWORD[] = "secrets.h: AP_PASSWORD 8 ile 63 karakter arasında olmalı.";
constexpr char TEXT_BOOT_ERROR_AP_CHANNEL[] = "secrets.h: AP_CHANNEL 1 ile 13 arasında olmalı.";
constexpr char TEXT_BOOT_ERROR_AP_MAX_CONNECTIONS[] =
    "secrets.h: AP_MAX_CONNECTIONS 1 ile 10 arasında olmalı.";
constexpr char TEXT_BOOT_ERROR_STATION_SSID[] = "secrets.h: STATION_SSID boş.";
constexpr char TEXT_BOOT_ERROR_STATION_BROKER_HOST[] = "secrets.h: STATION_BROKER_HOST boş.";
constexpr char TEXT_BOOT_ERROR_TASKS[] = "Görevler ya da kuyruklar oluşturulamadı (bellek yetersiz).";

// ======================================================================
// Wi-Fi
// ======================================================================
constexpr char TEXT_STATION_CONNECTED[] = "cihaz bağlandı: %s";
constexpr char TEXT_STATION_IP_ASSIGNED[] = "%s adresi verildi";
constexpr char TEXT_STATION_LEFT[] = "cihaz ayrıldı: %s";
constexpr char TEXT_STATION_MODE_GOT_IP[] = "Wi-Fi bağlandı, adres %s";
constexpr char TEXT_STATION_MODE_DISCONNECTED[] = "Wi-Fi bağlantısı koptu (sebep kodu %u).";

// ======================================================================
// Sunucu bulma
// ======================================================================
constexpr char TEXT_DISCOVERY_PORT_OPEN[] = "%s:%u açık";
constexpr char TEXT_DISCOVERY_PORT_CLOSED[] = "%s:%u kapalı";
constexpr char TEXT_DISCOVERY_NO_STATIONS[] = "ağa bağlı cihaz yok";
constexpr char TEXT_DISCOVERY_TRY_REMEMBERED[] = "kalıcı ayardaki adres deneniyor: %s";
constexpr char TEXT_DISCOVERY_HOST_UNRESOLVED[] = "Sunucu adresi çözülemedi: %s";
constexpr char TEXT_DISCOVERY_CONNECTING[] = "MQTT bağlantısı deneniyor: %s:%u";
constexpr char TEXT_DISCOVERY_START_FAILED[] = "MQTT istemcisi başlatılamadı.";
constexpr char TEXT_DISCOVERY_CONNECT_TIMEOUT[] = "%s adresine %lu saniyede MQTT bağlantısı kurulamadı.";
constexpr char TEXT_DISCOVERY_CANDIDATE_SKIPPED[] = "%s adresi %lu saniye denenmeyecek.";
constexpr char TEXT_DISCOVERY_LOST[] =
    "%s adresine %lu saniyedir yeniden bağlanılamadı; sunucu yeniden aranıyor.";
constexpr char TEXT_DISCOVERY_ADDRESS_LEFT[] = "%s ağdan ayrıldı; sunucu yeniden aranıyor.";
constexpr char TEXT_DISCOVERY_RESTART[] = "Sunucu arama baştan başladı.";

// ======================================================================
// Saat
// ======================================================================
constexpr char TEXT_CLOCK_SYNCED[] = "saat alındı: %s UTC (istek %lu ms sürdü)";
constexpr char TEXT_CLOCK_RESYNCED[] = "saat yeniden alındı: %s UTC, düzeltme %ld ms (istek %lu ms sürdü)";
constexpr char TEXT_CLOCK_REQUEST_FAILED[] =
    "Saat alınamadı: http://%s:%u/api/health isteğine yanıt yok (kod %d). Sunucunun 0.0.0.0 "
    "üzerinde dinlediğini ve güvenlik duvarında 8080 kuralını denetleyin.";
constexpr char TEXT_CLOCK_BAD_DATE[] = "Saat alınamadı: Date başlığı okunamadı: \"%s\"";
constexpr char TEXT_CLOCK_MISSING[] = "saat alınmadı; mesajlar ts 0 ile gidiyor, bağlantı yokken telemetri saklanmıyor.";

// ======================================================================
// MQTT
// ======================================================================
constexpr char TEXT_MQTT_CONNECTED[] = "MQTT bağlandı";
constexpr char TEXT_MQTT_DISCONNECTED[] = "MQTT bağlantısı koptu";
constexpr char TEXT_MQTT_AUTH_REJECTED[] =
    "MQTT şifresi ya da kullanıcı adı yanlış (broker kodu %d). secrets.h dosyasını denetleyin.";
constexpr char TEXT_MQTT_CONNECTION_REFUSED[] = "Broker bağlantıyı reddetti (kod %d).";
constexpr char TEXT_MQTT_TRANSPORT_ERROR[] = "MQTT bağlantı hatası (soket hata kodu %d).";
constexpr char TEXT_MQTT_COMMAND_FRAGMENTED[] = "Komut atlandı: %d bayt, tek parçada alınabilecek uzunluktan büyük.";
constexpr char TEXT_MQTT_COMMAND_QUEUE_FULL[] = "Komut atlandı: komut kuyruğu dolu.";
constexpr char TEXT_RECONNECT_PENDING[] =
    "Yeniden bağlanıldı: %u alarm olayı ve %u saklanmış telemetri kaydı gönderilecek.";

// ======================================================================
// Ölçüm, kalibrasyon ve alarm
// ======================================================================
constexpr char TEXT_SENSOR_STATUS_CHANGED[] = "%s okuması: %s";
constexpr char TEXT_CALIBRATION_WAITING_FOR_FAN[] =
    "Kalıcı ayarlarda kalibrasyon yok. Fan hedef güce ulaşıp %lu ms oturunca kalibrasyon başlayacak.";
constexpr char TEXT_CALIBRATION_LOADED[] =
    "kalibrasyon kalıcı ayardan yüklendi: titreşim eşiği %.4f g, akım eşiği %.1f mA (fan gücü %%%u).";
constexpr char TEXT_CALIBRATION_STARTED[] = "Kalibrasyon başladı: %lu geçerli ölçüm toplanacak.";
constexpr char TEXT_CALIBRATION_FINISHED[] =
    "Kalibrasyon bitti. Titreşim eşiği %.4f g, akım eşiği %.1f mA, sıcaklık eşiği %.1f °C (fan gücü %%%u).";
constexpr char TEXT_CALIBRATION_FAILED_KEEP_OLD[] =
    "Kalibrasyon başarısız: %lu pencerede %lu geçerli ölçüm toplanabildi. Eski kalibrasyon kullanılıyor.";
constexpr char TEXT_CALIBRATION_FAILED_RETRY[] =
    "Kalibrasyon başarısız: %lu pencerede %lu geçerli ölçüm toplanabildi. Kalibrasyon baştan başlıyor.";
constexpr char TEXT_ALARM_STARTED[] = "ALARM başladı: %s, değer %.4g, eşik %.4g";
constexpr char TEXT_ALARM_ENDED[] = "ALARM bitti: %s, değer %.4g, eşik %.4g";
constexpr char TEXT_ALARM_OUTBOX_FULL[] = "Alarm kuyruğu dolu; en eski alarm olayı atıldı.";
constexpr char TEXT_ALARM_INVALID[] = "Alarm olayı JSON'a çevrilemedi ve atıldı.";
constexpr char TEXT_CALIB_INVALID[] = "Kalibrasyon mesajı JSON'a çevrilemedi.";
constexpr char TEXT_TELEMETRY_INVALID[] = "Telemetri (seq %lu) JSON'a çevrilemedi ve atıldı.";
constexpr char TEXT_CHANNEL_NO_VALID_VALUE[] =
    "Açılıştan beri %s sensöründen geçerli değer gelmedi. Diğer ölçümler gönderiliyor.";

// ======================================================================
// Komutlar
// ======================================================================
constexpr char TEXT_COMMAND_REJECTED[] = "Komut reddedildi (%s): %s";
constexpr char TEXT_COMMAND_DUPLICATE[] = "Komut (%s) daha önce uygulandı; ikinci kez uygulanmadı.";
constexpr char TEXT_COMMAND_CALIBRATE[] = "Komut (%s): yeniden kalibrasyon. Süren alarmlar kapatılıyor.";
constexpr char TEXT_COMMAND_SET_THRESHOLD[] = "Komut (%s): sıcaklık eşiği %.1f °C";
constexpr char TEXT_COMMAND_SET_PWM[] =
    "Komut (%s): PWM %u. Akım eşiği eski hıza göre; yeni hızda yeniden kalibrasyon yapılmalı.";

// ======================================================================
// Kalıcı ayarlar
// ======================================================================
constexpr char TEXT_SETTINGS_OPEN_FAILED[] = "Kalıcı ayarlar açılamadı; varsayılan değerler kullanılacak.";
constexpr char TEXT_SETTINGS_WRITE_FAILED[] = "Kalıcı ayar yazılamadı: %s";

// ======================================================================
// Durum satırı (60 saniyede bir)
// ======================================================================
constexpr char TEXT_STATUS_NETWORK[] =
    "Durum: çalışma %lu sn | ağdaki cihaz %lu | sunucu %s | MQTT %s | saat %s (son düzeltme %ld ms)";
constexpr char TEXT_STATUS_DEVICE[] =
    "Durum: kalibrasyon %s | cihaz %s | fan hedef %%%u, şu an %%%u | sıcaklık eşiği %.1f °C";
constexpr char TEXT_STATUS_TELEMETRY[] =
    "Durum: telemetri üretilen %lu, gönderilen %lu, saklanan %lu (kuyrukta %u, kuyruk dolu atılan %lu), "
    "saat yok atılan %lu, hatalı %lu";
constexpr char TEXT_STATUS_ALARMS[] = "Durum: alarm kuyruğu %u olay (dolu atılan %lu, hatalı %lu)";
constexpr char TEXT_STATUS_QUEUES[] =
    "Durum: geç uyanış %lu (en uzun aralık %lu µs) | atılan ölçüm %lu | atılan komut %lu | "
    "yayın kuyruğu dolu %lu | yayın hatası %lu | atılan onay %lu";
constexpr char TEXT_STATUS_MEMORY[] = "Durum: boş bellek %lu bayt (en düşük %lu bayt)";
