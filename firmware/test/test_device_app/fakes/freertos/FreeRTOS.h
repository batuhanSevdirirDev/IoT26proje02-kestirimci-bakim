#pragma once

// Bilgisayarda çalışan testlerde FreeRTOS tiplerinin yerine geçer. Testte görev yoktur; bütün kod
// sırayla, aynı yerden çağrılır.

#include <stdint.h>

typedef uint32_t TickType_t;
typedef int BaseType_t;

constexpr BaseType_t pdTRUE = 1;
constexpr BaseType_t pdFALSE = 0;

// Bir tick 1 ms'dir; cihazdaki ayarla aynıdır.
inline TickType_t pdMS_TO_TICKS(uint32_t milliseconds) {
  return milliseconds;
}
