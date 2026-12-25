#include "current_sensor.h"

#include <Arduino.h>
#include <math.h>

#include "config.h"
#include "pins.h"
#include "timing.h"

namespace {

float zeroMillivolts = 0.0f;
bool zeroMeasured = false;

}  // namespace

bool currentSensorBegin() {
  if (digitalPinToAnalogChannel(PIN_ACS712_OUT) < 0) return false;
  analogReadResolution(ADC_RESOLUTION_BITS);
  analogSetPinAttenuation(PIN_ACS712_OUT, ADC_11db);
  // analogReadMilliVolts ilk çağrıda ADC'nin ayar değerlerini çipten okur ve bu biraz sürer.
  // Bu okuma burada yapılır ki ilk ölçüm bloğunun ilk örneği gecikmesin. Sonuç kullanılmaz.
  analogReadMilliVolts(PIN_ACS712_OUT);
  return true;
}

void currentSensorReadBlock(CurrentRawBlock& block, size_t sampleCount, uint32_t intervalUs) {
  if (sampleCount > CURRENT_RAW_BLOCK_MAX_SAMPLES) sampleCount = CURRENT_RAW_BLOCK_MAX_SAMPLES;

  block.count = 0;
  block.durationUs = 0;
  block.longestGapUs = 0;
  block.adcRawMinimum = ADC_RAW_MAXIMUM;
  block.adcRawMaximum = 0;
  block.millivoltStats.reset();

  uint32_t startUs = micros();
  uint32_t nextSampleUs = startUs;
  uint32_t previousSampleUs = startUs;

  for (size_t i = 0; i < sampleCount; i++) {
    waitUntilMicros(nextSampleUs);
    nextSampleUs += intervalUs;

    uint32_t sampleUs = micros();
    uint16_t adcRaw = analogRead(PIN_ACS712_OUT);
    uint16_t millivolts = static_cast<uint16_t>(analogReadMilliVolts(PIN_ACS712_OUT));

    CurrentSample& sample = block.samples[i];
    sample.adcRaw = adcRaw;
    sample.millivolts = millivolts;
    sample.timeUs = sampleUs - startUs;

    if (i > 0 && sampleUs - previousSampleUs > block.longestGapUs) {
      block.longestGapUs = sampleUs - previousSampleUs;
    }
    previousSampleUs = sampleUs;

    if (adcRaw < block.adcRawMinimum) block.adcRawMinimum = adcRaw;
    if (adcRaw > block.adcRawMaximum) block.adcRawMaximum = adcRaw;
    block.millivoltStats.add(millivolts);
    block.count++;
  }

  if (block.count > 0) block.durationUs = block.samples[block.count - 1].timeUs;
}

void currentSensorMeasureMillivolts(RunningStats& stats, uint32_t sampleCount, uint32_t intervalUs) {
  stats.reset();
  uint32_t nextSampleUs = micros();
  for (uint32_t i = 0; i < sampleCount; i++) {
    waitUntilMicros(nextSampleUs);
    nextSampleUs += intervalUs;
    stats.add(analogReadMilliVolts(PIN_ACS712_OUT));
  }
}

void currentSensorSetZeroMillivolts(float measuredZeroMillivolts) {
  zeroMillivolts = measuredZeroMillivolts;
  zeroMeasured = true;
}

float currentSensorToMilliamps(float outputMillivolts) {
  if (!zeroMeasured) return NAN;
  return acsMillivoltsToMilliamps(outputMillivolts, zeroMillivolts, ACS712_MILLIVOLTS_PER_AMP);
}
