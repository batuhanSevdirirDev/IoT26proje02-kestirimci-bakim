#include "fan.h"

#include <Arduino.h>
#include <esp_arduino_version.h>

#include "pins.h"

namespace {
// analogWrite 8 bit çalışır: 0 tamamen kapalı, 255 en yüksek güçtür.
constexpr int PWM_MAXIMUM = 255;
}  // namespace

bool fanBegin() {
  pinMode(PIN_FAN_INA, OUTPUT);
  pinMode(PIN_FAN_INB, OUTPUT);
  digitalWrite(PIN_FAN_INA, LOW);
  digitalWrite(PIN_FAN_INB, LOW);
  // İlk fanStop, pinleri analogWrite'a bağlar. Çekirdek 3.x'te frekans ancak bağlı pinde
  // değiştirilebildiği için frekans bundan sonra ayarlanır, sonra fan yeni frekansla yeniden durdurulur.
  fanStop();
  fanSetPwmFrequency(FAN_PWM_FREQUENCY_HZ);
  fanStop();
  return true;
}

void fanSetPwmFrequency(uint32_t frequencyHz) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  analogWriteFrequency(PIN_FAN_INA, frequencyHz);
  analogWriteFrequency(PIN_FAN_INB, frequencyHz);
#else
  // 2.x'te frekans bütün analogWrite kanallarına birden uygulanır ve sonraki analogWrite
  // çağrıları da bu frekansı kullanır.
  analogWriteFrequency(frequencyHz);
#endif
}

void fan(int percent, bool forward) {
  int duty = constrain(percent, 0, 100) * PWM_MAXIMUM / 100;
  // Yön değişirken iki giriş aynı anda PWM almasın diye kapanacak giriş her zaman 0 yazılır.
  analogWrite(PIN_FAN_INA, forward ? duty : 0);
  analogWrite(PIN_FAN_INB, forward ? 0 : duty);
}

void fanStop() {
  fan(0);
}

void fanSoftStart(int targetPercent, bool forward, uint32_t stepDelayMs,
                  void (*onStep)(int percent)) {
  for (int percent = 0; percent <= targetPercent; percent += FAN_SOFT_START_STEP_PERCENT) {
    fan(percent, forward);
    delay(stepDelayMs);
    if (onStep != nullptr) onStep(percent);
  }
  // Hedef adım büyüklüğünün katı değilse döngü hedefe varmadan biter. Son değer burada yazılır.
  fan(targetPercent, forward);
}
