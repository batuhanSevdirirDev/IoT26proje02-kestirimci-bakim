#include "mock_models.h"

#include <math.h>

namespace {

// xorshift64* üretecinin durumu 0 olamaz; 0 ile başlatılan üreteç hep 0 üretir.
// Tohum 0 verilirse onun yerine bu sabit kullanılır.
constexpr uint64_t ZERO_SEED_REPLACEMENT = 0x9E3779B97F4A7C15ULL;
// xorshift64* yönteminin çarpanı.
constexpr uint64_t XORSHIFT_MULTIPLIER = 2685821657736338717ULL;
// 64 bitlik sayının üst 53 biti double'ın tam olarak gösterebildiği tam sayıdır.
// 2^53'e bölünce 0 ile 1 arasında bir sayı elde edilir.
constexpr int UNIFORM_SHIFT_BITS = 11;
constexpr double UNIFORM_SCALE = 1.0 / 9007199254740992.0;
constexpr double TWO_PI = 6.283185307179586;

}  // namespace

MockRandom::MockRandom(uint64_t seed) : state_(seed != 0 ? seed : ZERO_SEED_REPLACEMENT) {}

double MockRandom::nextUniform() {
  state_ ^= state_ >> 12;
  state_ ^= state_ << 25;
  state_ ^= state_ >> 27;
  uint64_t value = state_ * XORSHIFT_MULTIPLIER;
  return static_cast<double>(value >> UNIFORM_SHIFT_BITS) * UNIFORM_SCALE;
}

double MockRandom::nextGaussian() {
  // 1 - u, 0 değerini dışarıda bırakır; log(0) tanımsızdır.
  double uniform1 = 1.0 - nextUniform();
  double uniform2 = nextUniform();
  return sqrt(-2.0 * log(uniform1)) * cos(TWO_PI * uniform2);
}

double mockVibrationMultiplier(MockScenario scenario, double scenarioSeconds) {
  bool imbalanceActive = scenario == MockScenario::Imbalance &&
                         scenarioSeconds >= MOCK_IMBALANCE_START_S &&
                         scenarioSeconds < MOCK_IMBALANCE_END_S;
  return imbalanceActive ? MOCK_IMBALANCE_VIBRATION_MULTIPLIER : 1.0;
}

double mockExtraCurrentMa(MockScenario scenario, double scenarioSeconds) {
  if (scenario != MockScenario::Overload || scenarioSeconds < MOCK_OVERLOAD_START_S) return 0.0;
  return fmin((scenarioSeconds - MOCK_OVERLOAD_START_S) * MOCK_OVERLOAD_CURRENT_RISE_MA_PER_S,
              MOCK_OVERLOAD_CURRENT_MAX_RISE_MA);
}

double mockExtraTemperatureC(MockScenario scenario, double scenarioSeconds) {
  if (scenario != MockScenario::Overload || scenarioSeconds < MOCK_OVERLOAD_START_S) return 0.0;
  return fmin((scenarioSeconds - MOCK_OVERLOAD_START_S) * MOCK_OVERLOAD_TEMPERATURE_RISE_C_PER_S,
              MOCK_OVERLOAD_TEMPERATURE_MAX_RISE_C);
}

bool mockTemperatureFaultActive(MockScenario scenario, double scenarioSeconds) {
  return scenario == MockScenario::SensorFault && scenarioSeconds >= MOCK_SENSOR_FAULT_START_S &&
         scenarioSeconds < MOCK_SENSOR_FAULT_END_S;
}

double mockVibrationRmsG(MockScenario scenario, double scenarioSeconds, MockRandom& random) {
  // Simülatörde olduğu gibi önce gürültülü değer üretilir, sonra senaryonun katsayısıyla çarpılır.
  double value = (MOCK_VIBRATION_MEAN_G + random.nextGaussian() * MOCK_VIBRATION_STD_G) *
                 mockVibrationMultiplier(scenario, scenarioSeconds);
  return fmax(0.0, value);
}

double mockCurrentMa(MockScenario scenario, double scenarioSeconds, uint8_t pwmPercent,
                     MockRandom& random) {
  double value = MOCK_CURRENT_MEAN_MA * pwmPercent / MOCK_REFERENCE_PWM_PERCENT +
                 random.nextGaussian() * MOCK_CURRENT_STD_MA +
                 mockExtraCurrentMa(scenario, scenarioSeconds);
  return fmax(0.0, value);
}

double mockTemperatureC(MockScenario scenario, double scenarioSeconds, MockRandom& random) {
  double warmUp = (MOCK_STEADY_TEMPERATURE_C - MOCK_START_TEMPERATURE_C) *
                  exp(-scenarioSeconds / MOCK_TEMPERATURE_TIME_CONSTANT_S);
  return MOCK_STEADY_TEMPERATURE_C - warmUp + random.nextGaussian() * MOCK_TEMPERATURE_NOISE_C +
         mockExtraTemperatureC(scenario, scenarioSeconds);
}
