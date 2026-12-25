#include "mock_sources.h"

#include <math.h>

#include "../control/fan_controller.h"
#include "../device_config.h"
#include "../texts.h"
#include "scenario_clock.h"

namespace {

constexpr double MILLISECONDS_PER_SECOND = 1000.0;
// Her kaynak kendi üretecini farklı bir tohumla başlatır. Aynı tohumla başlasalardı titreşim ve
// akımın gürültüsü birbirinin aynısı olurdu.
constexpr uint64_t VIBRATION_SEED_OFFSET = 0;
constexpr uint64_t CURRENT_SEED_OFFSET = 1;
constexpr uint64_t TEMPERATURE_SEED_OFFSET = 2;

// Derleme seçeneğindeki senaryo. Senaryo saati başlamadıysa normal senaryo kullanılır.
MockScenario activeScenario() {
  if (!scenarioClockStarted()) return MockScenario::Normal;
  return static_cast<MockScenario>(MOCK_SCENARIO);
}

double toSeconds(uint32_t elapsedMs) {
  return static_cast<double>(elapsedMs) / MILLISECONDS_PER_SECOND;
}

SensorReading okReading(double value) {
  SensorReading reading;
  reading.value = static_cast<float>(value);
  reading.status = SensorStatus::Ok;
  return reading;
}

}  // namespace

MockVibrationSource::MockVibrationSource()
    : random_(static_cast<uint64_t>(MOCK_RANDOM_SEED) + VIBRATION_SEED_OFFSET) {}

bool MockVibrationSource::begin() {
  return true;
}

void MockVibrationSource::sampleTick() {}

SensorReading MockVibrationSource::finishWindow(uint32_t elapsedMs) {
  return okReading(mockVibrationRmsG(activeScenario(), toSeconds(elapsedMs), random_));
}

const char* MockVibrationSource::name() const {
  return SOURCE_NAME_MOCK;
}

MockCurrentSource::MockCurrentSource()
    : random_(static_cast<uint64_t>(MOCK_RANDOM_SEED) + CURRENT_SEED_OFFSET) {}

bool MockCurrentSource::begin() {
  return true;
}

void MockCurrentSource::sampleTick() {}

SensorReading MockCurrentSource::finishWindow(uint32_t elapsedMs) {
  return okReading(
      mockCurrentMa(activeScenario(), toSeconds(elapsedMs), fanAppliedPercent(), random_));
}

const char* MockCurrentSource::name() const {
  return SOURCE_NAME_MOCK;
}

MockTemperatureSource::MockTemperatureSource()
    : random_(static_cast<uint64_t>(MOCK_RANDOM_SEED) + TEMPERATURE_SEED_OFFSET) {}

bool MockTemperatureSource::begin() {
  return true;
}

SensorReading MockTemperatureSource::read(uint32_t elapsedMs) {
  MockScenario scenario = activeScenario();
  double seconds = toSeconds(elapsedMs);
  // Değer arıza süresinde de üretilir ki rastgele sayı dizisi senaryodan bağımsız kalsın.
  SensorReading reading = okReading(mockTemperatureC(scenario, seconds, random_));
  if (mockTemperatureFaultActive(scenario, seconds)) reading.status = SensorStatus::SensorFault;
  return reading;
}

const char* MockTemperatureSource::name() const {
  return SOURCE_NAME_MOCK;
}
