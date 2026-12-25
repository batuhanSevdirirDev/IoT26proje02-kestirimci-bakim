#pragma once

#include "mock_models.h"
#include "sources.h"

// Sahte kaynaklar. Değerler lib/device_logic/mock_models içindeki formüllerle üretilir.
// Sahte kaynaklar 500 örnek üretip RMS hesaplamaz; pencere kapanınca değeri formülden doğrudan
// verir. Simülatör de saniyede tek değer ürettiği için değerlerin dağılımı simülatörle aynı olur.
// Senaryo saati başlamadan önce normal senaryonun değerleri üretilir.

class MockVibrationSource : public WindowedSource {
 public:
  MockVibrationSource();
  bool begin() override;
  void sampleTick() override;
  SensorReading finishWindow(uint32_t elapsedMs) override;
  const char* name() const override;

 private:
  MockRandom random_;
};

class MockCurrentSource : public WindowedSource {
 public:
  MockCurrentSource();
  bool begin() override;
  void sampleTick() override;
  // Akım, fanın o anki gücüyle (fanAppliedPercent) orantılıdır.
  SensorReading finishWindow(uint32_t elapsedMs) override;
  const char* name() const override;

 private:
  MockRandom random_;
};

class MockTemperatureSource : public TemperatureSource {
 public:
  MockTemperatureSource();
  bool begin() override;
  // Sensör arızası senaryosunda 30. ile 45. saniye arasında SensorFault döner.
  SensorReading read(uint32_t elapsedMs) override;
  const char* name() const override;

 private:
  MockRandom random_;
};
