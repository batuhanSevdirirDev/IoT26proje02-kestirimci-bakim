#include "mpu6050_raw.h"

#include <Arduino.h>
#include <Wire.h>

namespace {

constexpr size_t ACCEL_BYTE_COUNT = 6;
constexpr size_t FULL_BYTE_COUNT = 14;

// MPU-6050 sıcaklık formülünün sabitleri (RM-MPU-6000A).
constexpr float MPU6050_TEMPERATURE_LSB_PER_C = 340.0f;
constexpr float MPU6050_TEMPERATURE_OFFSET_C = 36.53f;
// MPU-6500 ailesi sıcaklık formülünün sabitleri. Formül RM-MPU-9250A'dan; sayılar belgeden
// doğrulanamadı (mpuTemperatureToCelsius açıklamasına bakın).
constexpr float MPU6500_TEMPERATURE_LSB_PER_C = 333.87f;
constexpr float MPU6500_ROOM_TEMPERATURE_OFFSET_LSB = 0.0f;
constexpr float MPU6500_TEMPERATURE_REFERENCE_C = 21.0f;

MpuModel detectedModel = MpuModel::NotDetected;

// İki baytı tek bir işaretli 16 bit sayıya çevirir. Çip önce yüksek baytı gönderir.
int16_t combineBytes(uint8_t highByte, uint8_t lowByte) {
  return static_cast<int16_t>((static_cast<uint16_t>(highByte) << 8) | lowByte);
}

}  // namespace

bool mpuWriteRegister(uint8_t registerAddress, uint8_t value) {
  Wire.beginTransmission(MPU6050_I2C_ADDRESS);
  Wire.write(registerAddress);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool mpuReadRegisters(uint8_t firstRegister, uint8_t* buffer, size_t count) {
  // Önce okunacak register'ın adresi yazılır. endTransmission(false) hattı bırakmaz;
  // böylece okuma, araya başka bir cihaz girmeden hemen ardından başlar.
  Wire.beginTransmission(MPU6050_I2C_ADDRESS);
  Wire.write(firstRegister);
  if (Wire.endTransmission(false) != 0) return false;

  size_t received = Wire.requestFrom(static_cast<int>(MPU6050_I2C_ADDRESS), static_cast<int>(count));
  if (received != count) return false;
  for (size_t i = 0; i < count; i++) {
    buffer[i] = static_cast<uint8_t>(Wire.read());
  }
  return true;
}

MpuModel mpuModelFromIdentity(uint8_t identity) {
  if (identity == MPU6050_WHO_AM_I_MPU6050) return MpuModel::Mpu6050;
  if (identity == MPU6050_WHO_AM_I_MPU6500 || identity == MPU6050_WHO_AM_I_MPU9250) {
    return MpuModel::Mpu6500Family;
  }
  return MpuModel::Unknown;
}

bool mpuConfigure() {
  uint8_t identity = 0;
  bool identityRead = mpuReadRegisters(MPU6050_REGISTER_WHO_AM_I, &identity, 1);
  // Kimlik okunamazsa önceki kayıt korunur. Bağlantı kısa bir süre koptuğunda çip ailesi
  // değişmez; bilinmiyorsa MPU-6050 gibi davranılır.
  if (identityRead) detectedModel = mpuModelFromIdentity(identity);

  bool allWritten = mpuWriteRegister(MPU6050_REGISTER_PWR_MGMT_1, MPU6050_PWR_MGMT_1_AWAKE);
  delay(MPU6050_WAKE_DELAY_MS);
  allWritten = mpuWriteRegister(MPU6050_REGISTER_ACCEL_CONFIG, MPU6050_ACCEL_CONFIG_4G) && allWritten;
  allWritten = mpuWriteRegister(MPU6050_REGISTER_CONFIG, MPU6050_CONFIG_DLPF_184HZ) && allWritten;
  if (detectedModel == MpuModel::Mpu6500Family) {
    allWritten = mpuWriteRegister(MPU6500_REGISTER_ACCEL_CONFIG_2,
                                  MPU6500_ACCEL_CONFIG_2_DLPF_184HZ) &&
                 allWritten;
  }
  return identityRead && allWritten;
}

bool mpuSettingsIntact() {
  uint8_t accelConfig = 0;
  return mpuReadRegisters(MPU6050_REGISTER_ACCEL_CONFIG, &accelConfig, 1) &&
         accelConfig == MPU6050_ACCEL_CONFIG_4G;
}

MpuModel mpuDetectedModel() {
  return detectedModel;
}

bool mpuReadAccel(MpuAccelSample& sample) {
  uint8_t bytes[ACCEL_BYTE_COUNT];
  if (!mpuReadRegisters(MPU6050_REGISTER_DATA_START, bytes, ACCEL_BYTE_COUNT)) return false;
  sample.x = combineBytes(bytes[0], bytes[1]);
  sample.y = combineBytes(bytes[2], bytes[3]);
  sample.z = combineBytes(bytes[4], bytes[5]);
  return true;
}

bool mpuReadFull(MpuFullSample& sample) {
  uint8_t bytes[FULL_BYTE_COUNT];
  if (!mpuReadRegisters(MPU6050_REGISTER_DATA_START, bytes, FULL_BYTE_COUNT)) return false;
  sample.accelX = combineBytes(bytes[0], bytes[1]);
  sample.accelY = combineBytes(bytes[2], bytes[3]);
  sample.accelZ = combineBytes(bytes[4], bytes[5]);
  sample.temperature = combineBytes(bytes[6], bytes[7]);
  sample.gyroX = combineBytes(bytes[8], bytes[9]);
  sample.gyroY = combineBytes(bytes[10], bytes[11]);
  sample.gyroZ = combineBytes(bytes[12], bytes[13]);
  return true;
}

float mpuAccelToG(int16_t raw) {
  return raw / MPU6050_ACCEL_LSB_PER_G;
}

float mpuGyroToDegreesPerSecond(int16_t raw) {
  return raw / MPU6050_GYRO_LSB_PER_DEGREES_PER_SECOND;
}

float mpuTemperatureToCelsius(int16_t raw) {
  if (detectedModel == MpuModel::Mpu6500Family) {
    return (raw - MPU6500_ROOM_TEMPERATURE_OFFSET_LSB) / MPU6500_TEMPERATURE_LSB_PER_C +
           MPU6500_TEMPERATURE_REFERENCE_C;
  }
  return raw / MPU6050_TEMPERATURE_LSB_PER_C + MPU6050_TEMPERATURE_OFFSET_C;
}
