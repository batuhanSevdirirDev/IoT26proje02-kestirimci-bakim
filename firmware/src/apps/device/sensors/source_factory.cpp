#include "../device_config.h"
#include "sources.h"

// Kullanılmayan kaynakların kodu #if ile derlemeye hiç girmez. Böylece henüz gelmemiş bir
// sensörün kütüphanesi eksikken de derleme yapılabilir.
#if VIBRATION_SOURCE == SOURCE_MOCK || CURRENT_SOURCE == SOURCE_MOCK || TEMPERATURE_SOURCE == SOURCE_MOCK
#include "mock_sources.h"
#endif
#if VIBRATION_SOURCE == SOURCE_MPU6050
#include "mpu_vibration_source.h"
#endif
#if CURRENT_SOURCE == SOURCE_ESP_ADC
#include "adc_current_source.h"
#endif
#if TEMPERATURE_SOURCE == SOURCE_MAX31865
#include "max31865_temperature_source.h"
#endif

namespace {

#if VIBRATION_SOURCE == SOURCE_MOCK
MockVibrationSource selectedVibrationSource;
#elif VIBRATION_SOURCE == SOURCE_MPU6050
MpuVibrationSource selectedVibrationSource;
#endif

#if CURRENT_SOURCE == SOURCE_MOCK
MockCurrentSource selectedCurrentSource;
#elif CURRENT_SOURCE == SOURCE_ESP_ADC
AdcCurrentSource selectedCurrentSource;
#endif

#if TEMPERATURE_SOURCE == SOURCE_MOCK
MockTemperatureSource selectedTemperatureSource;
#elif TEMPERATURE_SOURCE == SOURCE_MAX31865
Max31865TemperatureSource selectedTemperatureSource;
#endif

}  // namespace

WindowedSource& vibrationSource() {
  return selectedVibrationSource;
}

WindowedSource& currentSource() {
  return selectedCurrentSource;
}

TemperatureSource& temperatureSource() {
  return selectedTemperatureSource;
}
