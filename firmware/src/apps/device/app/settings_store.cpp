#include "settings_store.h"

#include <Preferences.h>
#include <esp_rom_crc.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <math.h>
#include <stddef.h>
#include <string.h>

#include "../texts.h"
#include "log.h"

namespace {

constexpr char NAMESPACE_NAME[] = "iot26";
constexpr char KEY_CALIBRATION[] = "cal_v1";
constexpr char KEY_TEMPERATURE_THRESHOLD[] = "temp_thr";
constexpr char KEY_PWM[] = "pwm";
constexpr char KEY_BROKER_ADDRESS[] = "broker_ip";

// Kaydın başındaki sabit sayı: "I26C" harflerinin kodları. Başka bir programın aynı anahtara
// yazdığı veri kalibrasyon sanılmasın diye denetlenir.
constexpr uint32_t CALIBRATION_MAGIC = 0x43363249;
// Kayıt yapısı değişirse sürüm artırılır; eski sürümdeki kayıt yok sayılır.
constexpr uint16_t CALIBRATION_VERSION = 1;

// NVS'ye yazılan ikili kayıt. CRC, crc alanından önceki bütün baytların üzerinden hesaplanır.
struct CalibrationRecord {
  uint32_t magic;
  uint16_t version;
  CalibrationSet calibration;
  uint32_t crc;
};

Preferences preferences;
bool opened = false;
SemaphoreHandle_t lock = nullptr;

// Kilit nesnesi kapsamdan çıkınca kilidi bırakır.
class ScopedLock {
 public:
  ScopedLock() {
    if (lock != nullptr) xSemaphoreTake(lock, portMAX_DELAY);
  }
  ~ScopedLock() {
    if (lock != nullptr) xSemaphoreGive(lock);
  }
};

uint32_t recordCrc(const CalibrationRecord& record) {
  // Yapının dolgu baytları da CRC'ye girer; bu yüzden kayıt yazılmadan önce bütün baytlar sıfırlanır.
  size_t length = offsetof(CalibrationRecord, crc);
  return esp_rom_crc32_le(0, reinterpret_cast<const uint8_t*>(&record), length);
}

bool sameCalibration(const CalibrationSet& left, const CalibrationSet& right) {
  return memcmp(&left, &right, sizeof(CalibrationSet)) == 0;
}

}  // namespace

bool settingsBegin() {
  lock = xSemaphoreCreateMutex();
  ScopedLock guard;
  opened = preferences.begin(NAMESPACE_NAME, false);
  if (!opened) logLine(TEXT_SETTINGS_OPEN_FAILED);
  return opened;
}

bool settingsLoadCalibration(CalibrationSet& calibration) {
  ScopedLock guard;
  if (!opened || preferences.getBytesLength(KEY_CALIBRATION) != sizeof(CalibrationRecord)) return false;

  CalibrationRecord record;
  memset(&record, 0, sizeof(record));
  if (preferences.getBytes(KEY_CALIBRATION, &record, sizeof(record)) != sizeof(record)) return false;
  if (record.magic != CALIBRATION_MAGIC || record.version != CALIBRATION_VERSION) return false;
  if (record.crc != recordCrc(record)) return false;

  calibration = record.calibration;
  return true;
}

void settingsSaveCalibration(const CalibrationSet& calibration) {
  ScopedLock guard;
  if (!opened) return;

  CalibrationRecord record;
  memset(&record, 0, sizeof(record));
  record.magic = CALIBRATION_MAGIC;
  record.version = CALIBRATION_VERSION;
  // Alanlar tek tek kopyalanır; böylece memset ile sıfırlanan dolgu baytları sıfır kalır.
  record.calibration.vibration = calibration.vibration;
  record.calibration.current = calibration.current;
  record.calibration.pwmPercent = calibration.pwmPercent;
  record.crc = recordCrc(record);

  // Kayıtlı değer aynıysa yazılmaz.
  CalibrationRecord existing;
  memset(&existing, 0, sizeof(existing));
  if (preferences.getBytesLength(KEY_CALIBRATION) == sizeof(CalibrationRecord) &&
      preferences.getBytes(KEY_CALIBRATION, &existing, sizeof(existing)) == sizeof(existing) &&
      existing.crc == record.crc && sameCalibration(existing.calibration, record.calibration)) {
    return;
  }
  if (preferences.putBytes(KEY_CALIBRATION, &record, sizeof(record)) != sizeof(record)) {
    logLine(TEXT_SETTINGS_WRITE_FAILED, KEY_CALIBRATION);
  }
}

float settingsLoadTemperatureThreshold(float defaultValue) {
  ScopedLock guard;
  if (!opened || !preferences.isKey(KEY_TEMPERATURE_THRESHOLD)) return defaultValue;
  float value = preferences.getFloat(KEY_TEMPERATURE_THRESHOLD, defaultValue);
  return isfinite(value) ? value : defaultValue;
}

void settingsSaveTemperatureThreshold(float thresholdC) {
  ScopedLock guard;
  if (!opened) return;
  if (preferences.isKey(KEY_TEMPERATURE_THRESHOLD) &&
      preferences.getFloat(KEY_TEMPERATURE_THRESHOLD, NAN) == thresholdC) {
    return;
  }
  if (preferences.putFloat(KEY_TEMPERATURE_THRESHOLD, thresholdC) == 0) {
    logLine(TEXT_SETTINGS_WRITE_FAILED, KEY_TEMPERATURE_THRESHOLD);
  }
}

uint8_t settingsLoadPwm(uint8_t defaultValue) {
  ScopedLock guard;
  if (!opened || !preferences.isKey(KEY_PWM)) return defaultValue;
  return preferences.getUChar(KEY_PWM, defaultValue);
}

void settingsSavePwm(uint8_t pwmPercent) {
  ScopedLock guard;
  if (!opened) return;
  if (preferences.isKey(KEY_PWM) && preferences.getUChar(KEY_PWM, 0) == pwmPercent) return;
  if (preferences.putUChar(KEY_PWM, pwmPercent) == 0) logLine(TEXT_SETTINGS_WRITE_FAILED, KEY_PWM);
}

uint32_t settingsLoadBrokerAddress() {
  ScopedLock guard;
  if (!opened || !preferences.isKey(KEY_BROKER_ADDRESS)) return 0;
  return preferences.getULong(KEY_BROKER_ADDRESS, 0);
}

void settingsSaveBrokerAddress(uint32_t address) {
  ScopedLock guard;
  if (!opened) return;
  if (preferences.isKey(KEY_BROKER_ADDRESS) && preferences.getULong(KEY_BROKER_ADDRESS, 0) == address) {
    return;
  }
  if (preferences.putULong(KEY_BROKER_ADDRESS, address) == 0) {
    logLine(TEXT_SETTINGS_WRITE_FAILED, KEY_BROKER_ADDRESS);
  }
}
