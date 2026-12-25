#include "mpu_vibration_source.h"

#include <Arduino.h>
#include <math.h>

#include "../device_config.h"
#include "../texts.h"
#include "i2c_util.h"
#include "log.h"
#include "mpu6050_raw.h"

namespace {

const char* modelName(MpuModel model) {
  switch (model) {
    case MpuModel::Mpu6050:
      return MPU_MODEL_NAME_MPU6050;
    case MpuModel::Mpu6500Family:
      return MPU_MODEL_NAME_MPU6500_FAMILY;
    default:
      return MPU_MODEL_NAME_UNKNOWN;
  }
}

SensorReading makeReading(float value, SensorStatus status) {
  SensorReading reading;
  reading.value = value;
  reading.status = status;
  return reading;
}

}  // namespace

bool MpuVibrationSource::begin() {
  resetWindow();
  i2cBegin();
  return tryConfigure();
}

bool MpuVibrationSource::tryConfigure() {
  windowsSinceAttempt_ = 0;
  uint8_t identity = 0;
  configured_ = mpuReadRegisters(MPU6050_REGISTER_WHO_AM_I, &identity, 1) && mpuConfigure();
  if (configured_) {
    everConfigured_ = true;
    consecutiveErrors_ = 0;
    logLine(TEXT_MPU_SOURCE_READY, modelName(mpuDetectedModel()));
  }
  return configured_;
}

void MpuVibrationSource::markLost() {
  configured_ = false;
  attemptPending_ = true;
}

void MpuVibrationSource::sampleTick() {
  // Uyanışlar örnek alınmasa da sayılır; böylece pencerenin ortasında başlayan çipin eksik penceresi
  // finishWindow'da geçersiz sayılır.
  ticksInWindow_++;

  if (!configured_) {
    // I2C hattı yeniden açılır ve çip yeniden ayarlanır. Bu iş örnekleme görevinde yapılır ve çip
    // cevap verirse yaklaşık 60 ms sürer; bu yüzden pencere başına en fazla bir kez denenir.
    if (attemptPending_) {
      attemptPending_ = false;
      i2cRecover();
      tryConfigure();
    }
    return;
  }

  MpuAccelSample sample;
  if (mpuReadAccel(sample)) {
    consecutiveErrors_ = 0;
    accelX_.add(mpuAccelToG(sample.x));
    accelY_.add(mpuAccelToG(sample.y));
    accelZ_.add(mpuAccelToG(sample.z));
    return;
  }
  consecutiveErrors_++;
  if (consecutiveErrors_ >= MPU_CONSECUTIVE_ERROR_LIMIT) {
    configured_ = false;
    // Bu pencerede zaten denendiyse bir sonraki pencere beklenir.
    attemptPending_ = windowsSinceAttempt_ > 0;
  }
}

SensorReading MpuVibrationSource::finishWindow(uint32_t /*elapsedMs*/) {
  windowsSinceAttempt_++;

  SensorReading reading;
  uint32_t minimumSamples =
      static_cast<uint32_t>(ticksInWindow_ * MINIMUM_VALID_SAMPLE_RATIO);
  if (!configured_) {
    reading = makeReading(0.0f, everConfigured_ ? SensorStatus::ReadError : SensorStatus::NotStarted);
    // Çalışırken kopan çip her pencerede, açılıştan beri hiç bulunamayan çip daha seyrek denenir.
    uint32_t retryWindows = everConfigured_ ? 1 : MPU_START_RETRY_WINDOWS;
    if (windowsSinceAttempt_ >= retryWindows) attemptPending_ = true;
  } else if (!mpuSettingsIntact()) {
    // Pencerenin bir kısmı yanlış ivme aralığıyla ölçülmüş olabilir; değer kullanılmaz.
    logLine(TEXT_MPU_SETTINGS_LOST);
    reading = makeReading(0.0f, SensorStatus::ReadError);
    markLost();
  } else if (ticksInWindow_ == 0 || accelX_.count < minimumSamples) {
    reading = makeReading(0.0f, SensorStatus::ReadError);
  } else {
    double sx = accelX_.standardDeviation();
    double sy = accelY_.standardDeviation();
    double sz = accelZ_.standardDeviation();
    reading = makeReading(static_cast<float>(sqrt(sx * sx + sy * sy + sz * sz)), SensorStatus::Ok);
  }
  resetWindow();
  return reading;
}

const char* MpuVibrationSource::name() const {
  return SOURCE_NAME_MPU;
}

void MpuVibrationSource::resetWindow() {
  accelX_.reset();
  accelY_.reset();
  accelZ_.reset();
  ticksInWindow_ = 0;
}
