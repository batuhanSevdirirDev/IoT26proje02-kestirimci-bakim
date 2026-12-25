#pragma once

#include <Arduino.h>

// micros() targetUs anına gelene kadar bekler. O an geçmişse hiç beklemez.
// Fark işaretli sayıya çevrilerek bakılır; böylece micros() yaklaşık 71 dakikada bir
// sıfıra döndüğünde de karşılaştırma doğru kalır.
inline void waitUntilMicros(uint32_t targetUs) {
  while (static_cast<int32_t>(micros() - targetUs) < 0) {
  }
}
