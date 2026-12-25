#pragma once

// Bilgisayarda çalışan testlerde Arduino.h yerine bu dosya kullanılır. Yalnız test edilen kodun
// çağırdığı işlevler vardır; gövdeleri fake_device.cpp içindedir.

#include <stdint.h>

// Testin ilerlettiği saat. Gerçek zaman geçmez.
uint32_t millis();
// Beklemez; yalnız testin saatini ilerletir.
void delay(uint32_t milliseconds);
// Akım sensörünün çıkış gerilimi (mV), fake.currentMa değerinden hesaplanır.
uint32_t analogReadMilliVolts(uint8_t pin);

struct FakeEsp {
  uint32_t getFreeHeap() const { return 0; }
  uint32_t getMinFreeHeap() const { return 0; }
};
extern FakeEsp ESP;
