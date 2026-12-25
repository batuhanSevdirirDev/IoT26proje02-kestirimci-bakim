#include "max31865.h"

#include <Arduino.h>
#include <SPI.h>

#include "config.h"
#include "pins.h"

namespace {

uint32_t spiClockHz = MAX31865_DEFAULT_CLOCK_HZ;

// Yazarken register adresinin en üst biti 1 yapılır.
constexpr uint8_t WRITE_FLAG = 0x80;

constexpr uint16_t HIGH_THRESHOLD_DEFAULT = 0xFFFF;
constexpr uint16_t LOW_THRESHOLD_DEFAULT = 0x0000;
// Eşik register'ının en alt biti kullanılmadığı için sınama değerlerinde 0'dır.
constexpr uint16_t LINK_PATTERNS[2] = {0x5AA4, 0xA55A};

// Öngerilim açıldıktan sonra giriş süzgecinin oturması için beklenen süre.
constexpr uint32_t BIAS_SETTLE_MS = 10;
constexpr uint32_t FAULT_CYCLE_TIMEOUT_MS = 10;
// 50 Hz süzgeciyle tek ölçüm yaklaşık 63 ms sürer; pay bırakıldı.
constexpr uint32_t CONVERSION_WAIT_MS = 75;

void transfer(uint8_t address, uint8_t* data, size_t length) {
  // Çip SPI kipi 1 ve 3'ü destekler.
  SPI.beginTransaction(SPISettings(spiClockHz, MSBFIRST, SPI_MODE1));
  digitalWrite(PIN_MAX31865_CS, LOW);
  SPI.transfer(address);
  for (size_t i = 0; i < length; i++) data[i] = SPI.transfer(data[i]);
  digitalWrite(PIN_MAX31865_CS, HIGH);
  SPI.endTransaction();
}

}  // namespace

uint8_t max31865Read8(uint8_t address) {
  uint8_t value = 0;
  transfer(address, &value, 1);
  return value;
}

uint16_t max31865Read16(uint8_t address) {
  uint8_t bytes[2] = {};
  transfer(address, bytes, sizeof(bytes));
  return static_cast<uint16_t>(bytes[0] << 8 | bytes[1]);
}

void max31865Write8(uint8_t address, uint8_t value) {
  transfer(address | WRITE_FLAG, &value, 1);
}

void max31865Write16(uint8_t address, uint16_t value) {
  uint8_t bytes[2] = {static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value & 0xFF)};
  transfer(address | WRITE_FLAG, bytes, sizeof(bytes));
}

void max31865SetClockHz(uint32_t clockHz) {
  spiClockHz = clockHz;
}

void max31865Begin() {
  // CS, SPI açılmadan önce HIGH yapılır; yoksa çip açılıştaki pin değişimlerini komut sanabilir.
  digitalWrite(PIN_MAX31865_CS, HIGH);
  pinMode(PIN_MAX31865_CS, OUTPUT);
  digitalWrite(PIN_MAX31865_CS, HIGH);
  SPI.begin(PIN_MAX31865_SCK, PIN_MAX31865_MISO, PIN_MAX31865_MOSI, -1);
}

Max31865LinkResult max31865CheckLink() {
  Max31865LinkResult result = {};
  result.ok = true;
  for (size_t i = 0; i < 2; i++) {
    result.written[i] = LINK_PATTERNS[i];
    max31865Write16(MAX31865_REGISTER_LOW_THRESHOLD, LINK_PATTERNS[i]);
    result.readBack[i] = max31865Read16(MAX31865_REGISTER_LOW_THRESHOLD);
    if (result.readBack[i] != LINK_PATTERNS[i]) result.ok = false;
  }
  max31865Write16(MAX31865_REGISTER_LOW_THRESHOLD, LOW_THRESHOLD_DEFAULT);
  return result;
}

Max31865Sample max31865Read() {
  Max31865Sample sample = {};

  // Modülün gücü ölçümler arasında kesilmiş olabilir; ayarlar bu yüzden her ölçümde yeniden yazılır.
  max31865Write16(MAX31865_REGISTER_HIGH_THRESHOLD, HIGH_THRESHOLD_DEFAULT);
  max31865Write16(MAX31865_REGISTER_LOW_THRESHOLD, LOW_THRESHOLD_DEFAULT);
  max31865Write8(MAX31865_REGISTER_CONFIG, MAX31865_CONFIG_BASE | MAX31865_CONFIG_BIAS_ON | MAX31865_CONFIG_FAULT_CLEAR);
  delay(BIAS_SETTLE_MS);

  // Arıza denetimi bitince çip ilgili bitleri kendisi 0 yapar.
  max31865Write8(MAX31865_REGISTER_CONFIG, MAX31865_CONFIG_BASE | MAX31865_CONFIG_BIAS_ON | MAX31865_CONFIG_FAULT_CYCLE_AUTOMATIC);
  uint32_t startMs = millis();
  do {
    delay(1);
    uint8_t config = max31865Read8(MAX31865_REGISTER_CONFIG);
    // Öngerilim biti de denetlenir: MISO hattı kopuk ve LOW ise okunan 0, "bitti" sayılmaz.
    sample.faultCheckCompleted =
        (config & MAX31865_CONFIG_FAULT_CYCLE_MASK) == 0 && (config & MAX31865_CONFIG_BIAS_ON) != 0;
  } while (!sample.faultCheckCompleted && millis() - startMs < FAULT_CYCLE_TIMEOUT_MS);

  max31865Write8(MAX31865_REGISTER_CONFIG, MAX31865_CONFIG_BASE | MAX31865_CONFIG_BIAS_ON | MAX31865_CONFIG_ONE_SHOT);
  delay(CONVERSION_WAIT_MS);
  // RTD register'ının en alt biti arıza bitidir; ham değer üstteki 15 bittir.
  sample.code = max31865Read16(MAX31865_REGISTER_RTD) >> 1;
  sample.faults = max31865Read8(MAX31865_REGISTER_FAULT);

  // Eşik register'larının en alt biti kullanılmadığı için karşılaştırmaya girmez.
  constexpr uint16_t THRESHOLD_MASK = 0xFFFE;
  uint16_t highThreshold = max31865Read16(MAX31865_REGISTER_HIGH_THRESHOLD);
  uint16_t lowThreshold = max31865Read16(MAX31865_REGISTER_LOW_THRESHOLD);
  sample.settingsIntact =
      max31865Read8(MAX31865_REGISTER_CONFIG) == (MAX31865_CONFIG_BASE | MAX31865_CONFIG_BIAS_ON) &&
      (highThreshold & THRESHOLD_MASK) == (HIGH_THRESHOLD_DEFAULT & THRESHOLD_MASK) &&
      (lowThreshold & THRESHOLD_MASK) == LOW_THRESHOLD_DEFAULT &&
      (max31865Read16(MAX31865_REGISTER_RTD) >> 1) == sample.code;
  max31865Write8(MAX31865_REGISTER_CONFIG, MAX31865_CONFIG_BASE);
  return sample;
}
