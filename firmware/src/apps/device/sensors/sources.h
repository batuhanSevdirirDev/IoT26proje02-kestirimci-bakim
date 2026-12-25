#pragma once

#include <stdint.h>

#include "sensor_types.h"

// Sensör kaynaklarının ortak arayüzleri. Her ölçüm türünün bir sahte ve bir ya da daha fazla gerçek
// uygulaması olur. Hangisinin kullanılacağı derleme seçeneğiyle belirlenir (source_factory.cpp).
// Üst katmanlar verinin sahte mi gerçek mi olduğunu bilmez.
// elapsedMs, sahte kaynakların senaryo saatidir (scenario_clock.h). Gerçek kaynaklar bu parametreyi
// kullanmaz.

// Titreşim ve akım: 2 ms'lik uyanışlarda örnek toplar, pencere kapanınca sonuç verir.
class WindowedSource {
 public:
  virtual ~WindowedSource() = default;
  // Kaynağı başlatır. Başlatılamazsa false döner; kaynak bundan sonra NotStarted döndürür.
  virtual bool begin() = 0;
  // Örnekleme görevi her 2 ms'de bir çağırır. Sahte kaynakta boştur.
  virtual void sampleTick() = 0;
  // Pencereyi kapatır, sonucu verir ve bir sonraki pencere için sayaçları sıfırlar.
  virtual SensorReading finishWindow(uint32_t elapsedMs) = 0;
  // Seri ekranda kaynağın adı: "sahte", "MPU-6050", "ESP32 ADC" gibi.
  virtual const char* name() const = 0;
};

// Sıcaklık: saniyede bir okunur.
class TemperatureSource {
 public:
  virtual ~TemperatureSource() = default;
  virtual bool begin() = 0;
  virtual SensorReading read(uint32_t elapsedMs) = 0;
  virtual const char* name() const = 0;
};

// Derleme seçeneklerine göre seçilen kaynaklar. Her tür için tek bir nesne vardır.
WindowedSource& vibrationSource();
WindowedSource& currentSource();
TemperatureSource& temperatureSource();
