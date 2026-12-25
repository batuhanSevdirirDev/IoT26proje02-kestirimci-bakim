#include "relays.h"

#include <Arduino.h>

#include "pins.h"

bool relaysBegin() {
  // Röleler bu testte kullanılmıyor. Pinler açılışta giriş olarak kalırsa röle sürücüsü
  // kararsız kalabilir; bu yüzden pinler çıkış yapılıp LOW tutulur.
  for (size_t i = 0; i < RELAY_COUNT; i++) {
    pinMode(RELAY_PINS[i], OUTPUT);
  }
  relaysOff();
  return true;
}

void relaysOff() {
  for (size_t i = 0; i < RELAY_COUNT; i++) {
    digitalWrite(RELAY_PINS[i], LOW);
  }
}
