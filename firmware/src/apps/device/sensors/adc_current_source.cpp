#include "adc_current_source.h"

#include <Arduino.h>

#include "../control/fan_controller.h"
#include "../device_config.h"
#include "../texts.h"
#include "current_sensor.h"
#include "log.h"
#include "pins.h"

namespace {

// Açılışta geçersiz çıkan sıfır noktasının yeniden ölçülmesi için fanın kesintisiz durması gereken
// uyanış sayısı: motorun durma süresi ve ölçümün yapıldığı pencerenin tamamı.
constexpr uint32_t STOPPED_TICKS_FOR_ZERO = FAN_STOP_WAIT_MS / SAMPLE_TICK_MS + TICKS_PER_WINDOW;

SensorReading makeReading(float value, SensorStatus status) {
  SensorReading reading;
  reading.value = value;
  reading.status = status;
  return reading;
}

}  // namespace

bool AdcCurrentSource::begin() {
  resetWindow();
  if (!currentSensorBegin()) return false;

  // setup, fanı ilk iş olarak durdurur. Motorun tamamen durması için açılıştan bu yana en az
  // FAN_STOP_WAIT_MS geçmesi beklenir; sıfır noktası ancak ondan sonra ölçülür.
  uint32_t sinceBootMs = millis();
  if (sinceBootMs < FAN_STOP_WAIT_MS) delay(FAN_STOP_WAIT_MS - sinceBootMs);

  RunningStats zeroStats;
  currentSensorMeasureMillivolts(zeroStats, CURRENT_ZERO_SAMPLE_COUNT, AVERAGE_SAMPLE_INTERVAL_US);
  zeroMillivolts_ = static_cast<float>(zeroStats.mean());
  currentSensorSetZeroMillivolts(zeroMillivolts_);

  zeroValid_ = zeroMillivolts_ >= ACS712_ZERO_MINIMUM_MILLIVOLTS &&
               zeroMillivolts_ <= ACS712_ZERO_MAXIMUM_MILLIVOLTS;
  if (zeroValid_) {
    logLine(TEXT_CURRENT_ZERO_MEASURED, static_cast<double>(zeroMillivolts_),
            static_cast<unsigned long>(CURRENT_ZERO_SAMPLE_COUNT),
            static_cast<double>(ACS712_ZERO_MINIMUM_MILLIVOLTS),
            static_cast<double>(ACS712_ZERO_MAXIMUM_MILLIVOLTS));
  } else {
    logLine(TEXT_CURRENT_ZERO_OUT_OF_RANGE, static_cast<double>(zeroMillivolts_),
            static_cast<double>(ACS712_ZERO_MINIMUM_MILLIVOLTS),
            static_cast<double>(ACS712_ZERO_MAXIMUM_MILLIVOLTS));
  }
  started_ = true;
  return true;
}

void AdcCurrentSource::sampleTick() {
  if (!started_) return;
  if (fanAppliedPercent() != 0) {
    stoppedTicks_ = 0;
  } else if (stoppedTicks_ < STOPPED_TICKS_FOR_ZERO) {
    stoppedTicks_++;
  }
  for (uint32_t i = 0; i < CURRENT_SAMPLES_PER_TICK; i++) {
    millivolts_.add(analogReadMilliVolts(PIN_ACS712_OUT));
  }
}

SensorReading AdcCurrentSource::finishWindow(uint32_t /*elapsedMs*/) {
  if (!started_) return makeReading(0.0f, SensorStatus::NotStarted);

  // Penceredeki değerler önce yerel değişkenlere alınır, sonra sayaçlar sıfırlanır.
  uint32_t sampleCount = millivolts_.count;
  double meanMillivolts = millivolts_.mean();
  double highestMillivolts = millivolts_.maximum;
  resetWindow();

  // Pencerede beklenen örnek sayısı: 500 uyanış × 2 örnek = 1000. Ortalamanın PWM'in bütün
  // fazlarını eşit kapsaması (bkz. config.h, FAN_PWM_FREQUENCY_HZ) pencerenin tam olmasına bağlıdır.
  // Örneklerin MINIMUM_VALID_SAMPLE_RATIO oranından azı alınabildiyse değer kullanılmaz.
  uint32_t minimumSamples = static_cast<uint32_t>(TICKS_PER_WINDOW * CURRENT_SAMPLES_PER_TICK *
                                                  MINIMUM_VALID_SAMPLE_RATIO);
  if (sampleCount == 0 || sampleCount < minimumSamples) {
    return makeReading(0.0f, SensorStatus::ReadError);
  }

  if (!zeroValid_ && !retryZero(meanMillivolts)) return makeReading(0.0f, SensorStatus::OutOfRange);

  if (highestMillivolts >= CURRENT_ADC_SATURATION_MILLIVOLTS) {
    if (!saturationWarningLogged_) {
      logLine(TEXT_CURRENT_ADC_SATURATED, highestMillivolts);
      saturationWarningLogged_ = true;
    }
    return makeReading(0.0f, SensorStatus::OutOfRange);
  }

  double milliamps = CURRENT_SENSOR_POLARITY *
                     acsMillivoltsToMilliamps(static_cast<float>(meanMillivolts), zeroMillivolts_,
                                              ACS712_MILLIVOLTS_PER_AMP);
  if (milliamps >= -CURRENT_NEGATIVE_TOLERANCE_MA && milliamps < CURRENT_ZERO_DEADBAND_MA) {
    return makeReading(0.0f, SensorStatus::Ok);
  }

  if (milliamps < 0.0) {
    if (!negativeWarningLogged_) {
      logLine(TEXT_CURRENT_NEGATIVE, milliamps);
      negativeWarningLogged_ = true;
    }
    return makeReading(0.0f, SensorStatus::OutOfRange);
  }

  if (milliamps > CURRENT_MAXIMUM_PLAUSIBLE_MA) {
    if (!implausibleWarningLogged_) {
      logLine(TEXT_CURRENT_IMPLAUSIBLE, milliamps);
      implausibleWarningLogged_ = true;
    }
    return makeReading(0.0f, SensorStatus::OutOfRange);
  }
  return makeReading(static_cast<float>(milliamps), SensorStatus::Ok);
}

bool AdcCurrentSource::retryZero(double meanMillivolts) {
  if (stoppedTicks_ < STOPPED_TICKS_FOR_ZERO) return false;
  if (meanMillivolts < ACS712_ZERO_MINIMUM_MILLIVOLTS ||
      meanMillivolts > ACS712_ZERO_MAXIMUM_MILLIVOLTS) {
    return false;
  }
  zeroMillivolts_ = static_cast<float>(meanMillivolts);
  currentSensorSetZeroMillivolts(zeroMillivolts_);
  zeroValid_ = true;
  logLine(TEXT_CURRENT_ZERO_RECOVERED, meanMillivolts);
  return true;
}

const char* AdcCurrentSource::name() const {
  return SOURCE_NAME_ESP_ADC;
}

void AdcCurrentSource::resetWindow() {
  millivolts_.reset();
}
