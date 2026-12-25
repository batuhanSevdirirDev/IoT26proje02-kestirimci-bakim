#pragma once

#include <stdint.h>

// PT100'ü saniyede bir okuyan görev. MAX31865'in bir okuması yaklaşık 86 ms bekler; okuma ölçüm
// döngüsünün içinde yapılsaydı ivme ve akımın 2 ms'lik örnekleme aralığı bozulurdu. Ölçüm döngüsü
// 1. çekirdekte çalıştığı için bu görev 0. çekirdekte çalışır.

struct TemperatureSnapshot {
  // Son okuma. valid false ise celsius kullanılmaz.
  bool valid;
  float celsius;
  // MAX31865'in arıza register'ı. Çip cevap vermediyse valid false, faults 0 olabilir.
  uint8_t faults;
  // Her okumada bir artar; değişmediyse yeni okuma yapılmamıştır.
  uint32_t readCount;
  uint32_t invalidCount;
  // Art arda iki geçerli okuma arasındaki en büyük fark ve görülen en yüksek sıcaklık.
  float largestStep;
  float highest;
};

// Çipi ve PT100'ü bir kez denetler, sonra okuma görevini başlatır. Çip cevap vermezse, ilk ölçüm
// geçersizse ya da görev oluşturulamazsa false döner. max31865Begin önce çağrılmış olmalıdır.
bool temperatureMonitorStart();

// Son okumanın ve sayaçların kopyası.
TemperatureSnapshot temperatureMonitorSnapshot();
