// IoT26proje02 cihaz yazılımının asıl uygulaması.
// Titreşim, akım ve sıcaklığı ölçer; eşik denetimini cihazın kendisinde yapar; sonucu kart üstü
// LED'de gösterir ve sunucuyla MQTT üzerinden konuşur. ESP32 kendi Wi-Fi ağını kurar ve sunucuyu
// bu ağa bağlanan cihazlar arasında arayarak bulur.
// Bu dosya yalnızca açılış sırasını içerir; işlerin kendisi app/, sensors/, control/ ve comms/
// klasörlerindedir.

// Wi-Fi ve MQTT şifreleri depoya girmeyen include/secrets.h dosyasındadır. Yalnızca bu dosya
// secrets.h'yi okur ve değerleri diğer birimlere parametre olarak verir.
#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "include/secrets.h yok; include/secrets.example.h dosyasını aynı klasöre secrets.h adıyla kopyalayın."
#endif

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <string.h>

#include "app/device_app.h"
#include "app/settings_store.h"
#include "comms/broker_discovery.h"
#include "comms/mqtt_link.h"
#include "comms/network_link.h"
#include "comms/topics.h"
#include "command_rules.h"
#include "control/status_led.h"
#include "device_config.h"
#include "device_id.h"
#include "fan.h"
#include "log.h"
#include "pins.h"
#include "relays.h"
#include "sensors/sampler_task.h"
#include "sensors/scenario_clock.h"
#include "sensors/sensor_types.h"
#include "sensors/sources.h"
#include "sensors/temperature_task.h"
#include "texts.h"

namespace {

// Açılış hatası varsa sebebi. nullptr ise cihaz normal çalışır.
const char* bootErrorReason = nullptr;
uint32_t lastBootErrorLogMs = 0;

// secrets.h değerlerini denetler. Kurala uymayan ilk değerin açıklamasını, hepsi uygunsa nullptr döndürür.
const char* validateSecrets() {
  if (!isValidDeviceId(DEVICE_ID)) return TEXT_BOOT_ERROR_DEVICE_ID;
  if (strlen(MQTT_USERNAME) == 0) return TEXT_BOOT_ERROR_MQTT_USERNAME;
  if (strlen(MQTT_PASSWORD) == 0) return TEXT_BOOT_ERROR_MQTT_PASSWORD;
#if NETWORK_MODE == NETWORK_MODE_ACCESS_POINT
  size_t ssidLength = strlen(AP_SSID);
  if (ssidLength == 0 || ssidLength > AP_SSID_MAXIMUM_LENGTH) return TEXT_BOOT_ERROR_AP_SSID;
  size_t passwordLength = strlen(AP_PASSWORD);
  if (passwordLength < AP_PASSWORD_MINIMUM_LENGTH || passwordLength > AP_PASSWORD_MAXIMUM_LENGTH) {
    return TEXT_BOOT_ERROR_AP_PASSWORD;
  }
  if (AP_CHANNEL < AP_CHANNEL_MINIMUM || AP_CHANNEL > AP_CHANNEL_MAXIMUM) return TEXT_BOOT_ERROR_AP_CHANNEL;
  if (AP_MAX_CONNECTIONS == 0 || AP_MAX_CONNECTIONS > AP_MAX_CONNECTIONS_LIMIT) {
    return TEXT_BOOT_ERROR_AP_MAX_CONNECTIONS;
  }
#else
  if (strlen(STATION_SSID) == 0) return TEXT_BOOT_ERROR_STATION_SSID;
  if (strlen(STATION_BROKER_HOST) == 0) return TEXT_BOOT_ERROR_STATION_BROKER_HOST;
#endif
  return nullptr;
}

void enterBootError(const char* reason) {
  bootErrorReason = reason;
  statusLedSetDevicePattern(LedPattern::BootError);
  logLine(TEXT_BOOT_ERROR, reason);
  lastBootErrorLogMs = millis();
}

void logStartup() {
  logLine(TEXT_TITLE);
  logLine(TEXT_CORE_VERSION, ESP_ARDUINO_VERSION_MAJOR, ESP_ARDUINO_VERSION_MINOR,
          ESP_ARDUINO_VERSION_PATCH);
  logLine(TEXT_DEVICE_ID, DEVICE_ID);
  logLine(TEXT_SOURCES, vibrationSource().name(), currentSource().name(), temperatureSource().name());
  // Senaryo yalnız sahte kaynakları etkiler; bütün kaynaklar gerçekse satır yazılmaz.
#if VIBRATION_SOURCE == SOURCE_MOCK || CURRENT_SOURCE == SOURCE_MOCK || TEMPERATURE_SOURCE == SOURCE_MOCK
  logLine(TEXT_SCENARIO, MOCK_SCENARIO_NAMES[MOCK_SCENARIO],
          MOCK_SCENARIO_CLOCK_START == CLOCK_START_BOOT ? TEXT_SCENARIO_CLOCK_BOOT
                                                        : TEXT_SCENARIO_CLOCK_FIRST_CONNECT);
#endif
  logLine(TEXT_RELAYS_OFF, static_cast<unsigned>(RELAY_COUNT));
}

BootSettings loadBootSettings() {
  BootSettings settings;
  settings.hasStoredCalibration = settingsLoadCalibration(settings.storedCalibration);

  // Kayıtlı değer izin verilen aralığın dışındaysa (örneğin flash bozulmuşsa) varsayılan kullanılır.
  float threshold = settingsLoadTemperatureThreshold(DEFAULT_TEMPERATURE_THRESHOLD_C);
  if (threshold < COMMAND_TEMPERATURE_THRESHOLD_MINIMUM_C || threshold > COMMAND_TEMPERATURE_THRESHOLD_MAXIMUM_C) {
    threshold = DEFAULT_TEMPERATURE_THRESHOLD_C;
  }
  settings.temperatureThresholdC = threshold;

  uint8_t pwm = settingsLoadPwm(DEFAULT_PWM_PERCENT);
  if (pwm > COMMAND_PWM_MAXIMUM_PERCENT) pwm = DEFAULT_PWM_PERCENT;
  settings.pwmPercent = pwm;

  logLine(TEXT_SETTINGS_LOADED, static_cast<double>(settings.temperatureThresholdC),
          static_cast<unsigned>(settings.pwmPercent));
  return settings;
}

// Sensör kaynaklarını başlatır. Başlatılamayan kaynak NotStarted döndürür; cihaz yine çalışır.
void beginSources() {
  if (!vibrationSource().begin()) {
    logLine(TEXT_SOURCE_BEGIN_FAILED, CHANNEL_DISPLAY_NAMES[0], vibrationSource().name());
  }
  if (!currentSource().begin()) {
    logLine(TEXT_SOURCE_BEGIN_FAILED, CHANNEL_DISPLAY_NAMES[1], currentSource().name());
  }
  if (!temperatureSource().begin()) {
    logLine(TEXT_SOURCE_BEGIN_FAILED, CHANNEL_DISPLAY_NAMES[2], temperatureSource().name());
  }
}

// Wi-Fi'ı başlatır. Başarısız olursa false döner; cihaz ağ olmadan ölçüme ve yerel alarma devam eder.
bool beginNetwork() {
#if NETWORK_MODE == NETWORK_MODE_ACCESS_POINT
  AccessPointSettings accessPoint = {AP_SSID, AP_PASSWORD, AP_CHANNEL, AP_MAX_CONNECTIONS};
  if (!networkLinkBeginAccessPoint(accessPoint)) {
    logLine(TEXT_NETWORK_FAILED);
    return false;
  }
  logLine(TEXT_NETWORK_ACCESS_POINT_STARTED, AP_SSID, static_cast<unsigned>(AP_CHANNEL),
          static_cast<unsigned>(AP_LOCAL_IP[0]), static_cast<unsigned>(AP_LOCAL_IP[1]),
          static_cast<unsigned>(AP_LOCAL_IP[2]), static_cast<unsigned>(AP_LOCAL_IP[3]),
          static_cast<unsigned>(AP_MAX_CONNECTIONS));
#else
  StationSettings station = {STATION_SSID, STATION_PASSWORD};
  if (!networkLinkBeginStation(station)) {
    logLine(TEXT_NETWORK_FAILED);
    return false;
  }
  logLine(TEXT_NETWORK_STATION_STARTED, STATION_SSID);
#endif
  return true;
}

}  // namespace

void setup() {
  // Röleler ve fan, seri ekrandan bile önce kapatılır. Açılışta pinler belirsiz kalırsa röleler
  // çekebilir ya da fan dönebilir.
  relaysBegin();
  fanBegin();

  // Seri ekrana giden satırlar arka planda gönderilsin diye gönderme belleği Serial.begin'den önce
  // büyütülür.
  Serial.setTxBufferSize(SERIAL_TX_BUFFER_SIZE);
  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_START_DELAY_MS);
  statusLedBegin();
  logStartup();

  const char* secretsError = validateSecrets();
  if (secretsError != nullptr) {
    enterBootError(secretsError);
    return;
  }

  topicsBegin(DEVICE_ID);
  settingsBegin();
  BootSettings bootSettings = loadBootSettings();

  // Kaynaklar fandan önce başlatılır: gerçek akım sensörünün sıfır noktası fan dururken ölçülmelidir.
  beginSources();

#if MOCK_SCENARIO_CLOCK_START == CLOCK_START_BOOT
  scenarioClockStart(millis());
  logLine(TEXT_SCENARIO_CLOCK_STARTED);
#endif

  QueueHandle_t measurementQueue = xQueueCreate(MEASUREMENT_QUEUE_LENGTH, sizeof(Measurement));
  if (measurementQueue == nullptr || !temperatureTaskStart() || !samplerTaskStart(measurementQueue)) {
    enterBootError(TEXT_BOOT_ERROR_TASKS);
    return;
  }

  bool networkReady = beginNetwork();
  bool mqttReady = mqttLinkBegin(DEVICE_ID, MQTT_USERNAME, MQTT_PASSWORD);
  if (!mqttReady) logLine(TEXT_MQTT_INIT_FAILED);

  if (networkReady && mqttReady) {
    BrokerDiscoverySettings discovery;
    discovery.accessPointMode = NETWORK_MODE == NETWORK_MODE_ACCESS_POINT;
    discovery.rememberedAddress = settingsLoadBrokerAddress();
    discovery.stationBrokerHost = STATION_BROKER_HOST;
    if (!brokerDiscoveryStart(discovery)) logLine(TEXT_DISCOVERY_TASK_FAILED);
  }

  deviceAppBegin(bootSettings, measurementQueue);
}

void loop() {
  if (bootErrorReason != nullptr) {
    // Açılış hatasında cihaz başka iş yapmaz: LED çok hızlı yanıp söner ve sebep aralıkla yazılır.
    uint32_t nowMs = millis();
    statusLedUpdate(nowMs);
    if (nowMs - lastBootErrorLogMs >= BOOT_ERROR_LOG_INTERVAL_MS) {
      lastBootErrorLogMs = nowMs;
      logLine(TEXT_BOOT_ERROR, bootErrorReason);
    }
    // Döngü işlemciyi boşuna meşgul etmesin diye kısa beklenir.
    vTaskDelay(pdMS_TO_TICKS(LOOP_IDLE_WAIT_MS));
    return;
  }
  deviceAppLoopOnce();
}
