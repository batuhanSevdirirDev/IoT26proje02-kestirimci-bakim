#include "i2c_util.h"

#include <Arduino.h>
#include <Wire.h>

#include "config.h"
#include "pins.h"

namespace {

constexpr uint8_t I2C_FIRST_ADDRESS = 1;
constexpr uint8_t I2C_LAST_ADDRESS = 126;
// Hat kapatıldıktan sonra yeniden açılmadan önce beklenen süre.
constexpr uint32_t I2C_RECOVER_DELAY_MS = 10;
// Aşağı çekme direnci açıldıktan sonra pin geriliminin oturması için beklenen süre.
// Hattın kapasitesi ile 45 kΩ birkaç µs'de oturur; 5 ms bol bir paydır.
constexpr uint32_t I2C_LINE_SETTLE_MS = 5;

constexpr char DEVICE_NAME_MPU6050[] = "MPU-6050";
constexpr char DEVICE_NAME_ADS1115[] = "ADS1115";

}  // namespace

bool i2cBegin() {
  // Pinler int'e çevrilir. uint8_t verilirse derleyici bu çağrıyı Wire.begin'in, I2C'yi
  // yardımcı cihaz olarak açan ve ilk parametresi uint8_t adres olan sürümüyle karıştırabilir.
  return Wire.begin(static_cast<int>(PIN_I2C_SDA), static_cast<int>(PIN_I2C_SCL), I2C_CLOCK_HZ);
}

size_t i2cScan(uint8_t* foundAddresses, size_t maxCount) {
  size_t foundCount = 0;
  for (uint8_t address = I2C_FIRST_ADDRESS; address <= I2C_LAST_ADDRESS; address++) {
    Wire.beginTransmission(address);
    // endTransmission 0 döndürürse cihaz adresini duyup cevap vermiştir.
    if (Wire.endTransmission() == 0 && foundCount < maxCount) {
      foundAddresses[foundCount++] = address;
    }
  }
  return foundCount;
}

const char* i2cKnownDeviceName(uint8_t address) {
  // MPU-6050'nin adresi AD0 ucu GND'deyse 0x68, 3,3 V'taysa 0x69 olur.
  if (address == 0x68 || address == 0x69) return DEVICE_NAME_MPU6050;
  // ADS1115'in adresi ADDR ucunun bağlandığı yere göre 0x48 ile 0x4B arasındadır.
  if (address >= 0x48 && address <= 0x4B) return DEVICE_NAME_ADS1115;
  return nullptr;
}

I2cLineLevels i2cReadLineLevelsWithPullDown() {
  Wire.end();
  pinMode(PIN_I2C_SDA, INPUT_PULLDOWN);
  pinMode(PIN_I2C_SCL, INPUT_PULLDOWN);
  delay(I2C_LINE_SETTLE_MS);

  I2cLineLevels levels;
  levels.sdaHigh = digitalRead(PIN_I2C_SDA) == HIGH;
  levels.sclHigh = digitalRead(PIN_I2C_SCL) == HIGH;

  // Aşağı çekme direnci kapatılır ki I2C yeniden açılınca hatta kalmasın.
  pinMode(PIN_I2C_SDA, INPUT);
  pinMode(PIN_I2C_SCL, INPUT);
  i2cBegin();
  return levels;
}

size_t i2cScanWithSwappedPins(uint8_t* foundAddresses, size_t maxCount) {
  Wire.end();
  delay(I2C_RECOVER_DELAY_MS);
  // SDA görevi GPIO22'ye, SCL görevi GPIO21'e verilir.
  Wire.begin(static_cast<int>(PIN_I2C_SCL), static_cast<int>(PIN_I2C_SDA), I2C_CLOCK_HZ);
  size_t foundCount = i2cScan(foundAddresses, maxCount);
  Wire.end();
  delay(I2C_RECOVER_DELAY_MS);
  i2cBegin();
  return foundCount;
}

void i2cRecover() {
  Wire.end();
  delay(I2C_RECOVER_DELAY_MS);
  i2cBegin();
}
