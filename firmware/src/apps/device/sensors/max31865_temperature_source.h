#pragma once

#include "sources.h"

// Gerçek sıcaklık kaynağı: MAX31865 modülü (SPI) ve PT100.
// Sıcaklık görevi saniyede bir read'i çağırır. Bir okuma yaklaşık 90 ms bekler.
// Sonuçlar:
//   - Çip cevap vermezse ya da yazılan ayarlar geri okunduğunda tutmazsa okuma bir kez yinelenir;
//     yine olmazsa ReadError.
//   - Çip arıza bildirirse ya da ham değer uç değerlerden birindeyse SensorFault.
//   - Diğer durumlarda sıcaklık ve Ok. Aralık denetimini sıcaklık görevi yapar.
class Max31865TemperatureSource : public TemperatureSource {
 public:
  // SPI hattını açar ve çipe değer yazıp geri okur. Çip cevap vermezse false döner; o durumda read
  // her çağrıda çipi yeniden dener ve cevap alana kadar NotStarted verir.
  bool begin() override;
  SensorReading read(uint32_t elapsedMs) override;
  const char* name() const override;

 private:
  bool tryStart();
  // Durum değiştiyse seri ekrana bir satır yazar. Aynı arıza sürerken her saniye satır yazılmaz.
  void logStatusChange(SensorStatus status, uint8_t faults, uint16_t code);

  bool started_ = false;
  SensorStatus lastStatus_ = SensorStatus::Ok;
};
