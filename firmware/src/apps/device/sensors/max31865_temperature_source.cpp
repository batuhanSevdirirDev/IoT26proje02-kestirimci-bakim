#include "max31865_temperature_source.h"

#include <math.h>

#include "../device_config.h"
#include "../texts.h"
#include "log.h"
#include "max31865.h"
#include "pt100_math.h"

namespace {

bool communicationOk(const Max31865Sample& sample) {
  return sample.faultCheckCompleted && sample.settingsIntact;
}

}  // namespace

bool Max31865TemperatureSource::begin() {
  max31865Begin();
  return tryStart();
}

SensorReading Max31865TemperatureSource::read(uint32_t /*elapsedMs*/) {
  SensorReading reading = {NAN, SensorStatus::NotStarted};
  if (!started_ && !tryStart()) return reading;

  Max31865Sample sample = max31865Read();
  // Haberleşme bozulduysa aynı saniyede bir kez daha okunur. Çipin bildirdiği PT100 arızasında
  // haberleşme sağlamdır; tekrar okumak sonucu değiştirmeyeceği için denenmez.
  if (!communicationOk(sample)) sample = max31865Read();
  if (!communicationOk(sample)) {
    reading.status = SensorStatus::ReadError;
  } else if (sample.faults != 0 || sample.code == 0 || sample.code >= MAX31865_CODE_MAXIMUM) {
    reading.status = SensorStatus::SensorFault;
  } else {
    reading.value =
        pt100OhmsToCelsius(max31865CodeToOhms(sample.code, MAX31865_RREF_OHM), PT100_NOMINAL_OHM);
    reading.status = SensorStatus::Ok;
  }
  logStatusChange(reading.status, sample.faults, sample.code);
  return reading;
}

const char* Max31865TemperatureSource::name() const {
  return SOURCE_NAME_MAX31865;
}

bool Max31865TemperatureSource::tryStart() {
  started_ = max31865CheckLink().ok;
  if (started_) logLine(TEXT_MAX31865_SOURCE_READY, static_cast<double>(MAX31865_RREF_OHM));
  return started_;
}

void Max31865TemperatureSource::logStatusChange(SensorStatus status, uint8_t faults, uint16_t code) {
  if (status == lastStatus_) return;
  lastStatus_ = status;
  if (status == SensorStatus::Ok) {
    logLine(TEXT_MAX31865_RECOVERED);
  } else if (status == SensorStatus::ReadError) {
    logLine(TEXT_MAX31865_NO_REPLY);
  } else {
    logLine(TEXT_MAX31865_FAULT, static_cast<unsigned>(faults), static_cast<unsigned>(code));
  }
}
