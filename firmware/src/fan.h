#pragma once

#include <stdint.h>

#include "config.h"

// L9110 fan modülünü sürer. Yön, PWM'in hangi girişe verildiğiyle seçilir:
// ileri yönde INA'ya PWM verilir ve INB LOW tutulur, geri yönde tersi yapılır.
// PWM için analogWrite kullanılır: 8 bit, frekans FAN_PWM_FREQUENCY_HZ (1050 Hz). Frekansın neden
// çekirdeğin varsayılanı olan 1000 Hz olmadığı config.h içinde FAN_PWM_FREQUENCY_HZ'nin yanında yazılı.

// Fan pinlerini çıkış yapar, PWM frekansını FAN_PWM_FREQUENCY_HZ yapar ve fanı durdurur.
// Pin ayarı başarısız olamadığı için her zaman true döner.
bool fanBegin();

// Fanın PWM frekansını değiştirir. Arduino çekirdeğinin 2.x ve 3.x sürümlerinde frekansı değiştiren
// işlevin parametreleri farklı olduğu için iki sürüm burada ayrılır. Pinler analogWrite ile
// bağlanmış olmalıdır; fanBegin bunu sağlar. Değişiklikten sonra fan() yeniden çağrılmalıdır.
void fanSetPwmFrequency(uint32_t frequencyHz);

// Fanı verilen güçte (yüzde 0-100) ve yönde çalıştırır. Güç birden değişir.
void fan(int percent, bool forward = true);

// Fanı durdurur. İki giriş de LOW olur ve motor serbest kalır.
void fanStop();

// Fanı 0'dan hedef güce FAN_SOFT_START_STEP_PERCENT adımlarla çıkarır. Her adımdan sonra
// stepDelayMs kadar bekler. Güç yavaş arttığı için kalkış akımı düşük kalır ve besleme çökmez.
// onStep verilmişse her adımın beklemesinden sonra o adımın yüzdesiyle çağrılır.
// Doğrulama testi kalkış sırasındaki akımı bu çağrıyla ölçer.
void fanSoftStart(int targetPercent, bool forward = true,
                  uint32_t stepDelayMs = FAN_SOFT_START_STEP_DELAY_MS,
                  void (*onStep)(int percent) = nullptr);
