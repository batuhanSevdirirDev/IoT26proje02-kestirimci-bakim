#include "vibration.h"

#include <Arduino.h>
#include <math.h>

#include "config.h"
#include "i2c_util.h"
#include "mpu6050_raw.h"
#include "timing.h"

void measureVibration(VibrationMeasurement& measurement, uint32_t sampleCount, uint32_t intervalUs) {
  measurement.sampleCount = 0;
  measurement.errorCount = 0;
  measurement.recoveryCount = 0;
  measurement.durationUs = 0;
  measurement.longestGapUs = 0;
  measurement.x.reset();
  measurement.y.reset();
  measurement.z.reset();
  measurement.magnitude.reset();
  measurement.rmsG = NAN;

  uint32_t consecutiveErrors = 0;
  uint32_t startUs = micros();
  uint32_t nextSampleUs = startUs;
  uint32_t previousSampleUs = startUs;
  uint32_t lastSampleUs = startUs;

  for (uint32_t i = 0; i < sampleCount; i++) {
    waitUntilMicros(nextSampleUs);
    nextSampleUs += intervalUs;

    uint32_t sampleUs = micros();
    if (i > 0 && sampleUs - previousSampleUs > measurement.longestGapUs) {
      measurement.longestGapUs = sampleUs - previousSampleUs;
    }
    previousSampleUs = sampleUs;
    lastSampleUs = sampleUs;

    MpuAccelSample sample;
    if (!mpuReadAccel(sample)) {
      measurement.errorCount++;
      consecutiveErrors++;
      if (consecutiveErrors >= MPU_CONSECUTIVE_ERROR_LIMIT) {
        i2cRecover();
        mpuConfigure();
        measurement.recoveryCount++;
        consecutiveErrors = 0;
        // Yeniden açma onlarca ms sürer. Kaçırılan örnekler art arda okunmasın diye
        // bir sonraki örneğin zamanı şimdiden başlatılır.
        nextSampleUs = micros();
      }
      continue;
    }
    consecutiveErrors = 0;

    double x = mpuAccelToG(sample.x);
    double y = mpuAccelToG(sample.y);
    double z = mpuAccelToG(sample.z);
    measurement.x.add(x);
    measurement.y.add(y);
    measurement.z.add(z);
    measurement.magnitude.add(sqrt(x * x + y * y + z * z));
    measurement.sampleCount++;
  }

  measurement.durationUs = lastSampleUs - startUs;

  if (measurement.sampleCount > 0) {
    double sx = measurement.x.standardDeviation();
    double sy = measurement.y.standardDeviation();
    double sz = measurement.z.standardDeviation();
    measurement.rmsG = sqrt(sx * sx + sy * sy + sz * sz);
  }
}
