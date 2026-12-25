#pragma once

#include <stdint.h>

// Sahte sensör değerlerinin formülleri. Formüller ve sabitler sunucu tarafındaki simülatörle
// (Iot26.Simulator içindeki DeviceSimulator.cs ve Scenarios.cs) aynıdır. Böylece simülatörle
// sunucuda alınan sonuçlar (örneğin titreşim senaryosunda tek bir alarmın açılıp kapanması)
// cihazla da aynen beklenebilir.
// Bütün süreler senaryo saatine göre saniye cinsindendir.

// Senaryolar. Sıra, device_config.h içindeki MOCK_SCENARIO_* sayılarıyla aynıdır.
enum class MockScenario : uint8_t {
  // Senaryo etkisi yok.
  Normal,
  // 30. ile 60. saniye arasında titreşim 4 ile çarpılır.
  Imbalance,
  // 30. saniyeden sonra akım saniyede 2 mA (en fazla 200 mA), sıcaklık saniyede 0,3 °C
  // (en fazla 45 °C) artar.
  Overload,
  // 30. ile 45. saniye arasında sıcaklık sensörü arıza bildirir. Simülatörde bu senaryo yoktur.
  SensorFault,
  Count
};

// ---- Normal çalışmadaki değerler ----
constexpr double MOCK_VIBRATION_MEAN_G = 0.035;
constexpr double MOCK_VIBRATION_STD_G = 0.004;
// Akım PWM ile orantılıdır: PWM 60 iken ortalama 180 mA.
constexpr double MOCK_CURRENT_MEAN_MA = 180.0;
constexpr double MOCK_CURRENT_STD_MA = 3.0;
constexpr double MOCK_REFERENCE_PWM_PERCENT = 60.0;
// Sıcaklık 28 °C'den başlar ve 35 °C'ye doğru yükselir. Zaman sabiti 120 saniye: 2 dakikada
// farkın yaklaşık üçte ikisi kapanır.
constexpr double MOCK_START_TEMPERATURE_C = 28.0;
constexpr double MOCK_STEADY_TEMPERATURE_C = 35.0;
constexpr double MOCK_TEMPERATURE_TIME_CONSTANT_S = 120.0;
constexpr double MOCK_TEMPERATURE_NOISE_C = 0.1;

// ---- Senaryoların sabitleri ----
constexpr double MOCK_IMBALANCE_START_S = 30.0;
constexpr double MOCK_IMBALANCE_END_S = 60.0;
constexpr double MOCK_IMBALANCE_VIBRATION_MULTIPLIER = 4.0;
constexpr double MOCK_OVERLOAD_START_S = 30.0;
constexpr double MOCK_OVERLOAD_CURRENT_RISE_MA_PER_S = 2.0;
constexpr double MOCK_OVERLOAD_CURRENT_MAX_RISE_MA = 200.0;
constexpr double MOCK_OVERLOAD_TEMPERATURE_RISE_C_PER_S = 0.3;
constexpr double MOCK_OVERLOAD_TEMPERATURE_MAX_RISE_C = 45.0;
constexpr double MOCK_SENSOR_FAULT_START_S = 30.0;
constexpr double MOCK_SENSOR_FAULT_END_S = 45.0;

// Belirli bir tohumla başlatılınca her seferinde aynı sayı dizisini üreten rastgele sayı üreteci
// (xorshift64* yöntemi). Her sahte kaynak kendi üretecini kullanır. Kaynaklar farklı görevlerden
// okunduğu için ortak bir üreteç hem kilit isterdi hem de değerlerin sırası okuma sırasına bağlı kalırdı.
class MockRandom {
 public:
  explicit MockRandom(uint64_t seed);
  // 0 ile 1 arasında düzgün dağılımlı sayı. 0 dahil, 1 hariç.
  double nextUniform();
  // Ortalaması 0, standart sapması 1 olan normal dağılımlı sayı (Box-Muller yöntemi).
  double nextGaussian();

 private:
  uint64_t state_;
};

// Titreşimin çarpılacağı katsayı. Dengesizlik süresince 4, diğer zamanlarda 1.
double mockVibrationMultiplier(MockScenario scenario, double scenarioSeconds);
// Aşırı yük senaryosunda akıma eklenen değer (mA).
double mockExtraCurrentMa(MockScenario scenario, double scenarioSeconds);
// Aşırı yük senaryosunda sıcaklığa eklenen değer (°C).
double mockExtraTemperatureC(MockScenario scenario, double scenarioSeconds);
// Sensör arızası senaryosunda sıcaklık sensörünün arıza bildirdiği süre içindeyse true döner.
bool mockTemperatureFaultActive(MockScenario scenario, double scenarioSeconds);

// Bir saniyelik pencerenin titreşim değeri (g). Sıfırdan küçük çıkarsa 0 yapılır.
double mockVibrationRmsG(MockScenario scenario, double scenarioSeconds, MockRandom& random);
// Bir saniyelik pencerenin ortalama akımı (mA). Fanın o anki gücüyle orantılıdır.
// Sıfırdan küçük çıkarsa 0 yapılır.
double mockCurrentMa(MockScenario scenario, double scenarioSeconds, uint8_t pwmPercent,
                     MockRandom& random);
// Sıcaklık (°C).
double mockTemperatureC(MockScenario scenario, double scenarioSeconds, MockRandom& random);
