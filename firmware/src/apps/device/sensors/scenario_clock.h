#pragma once

#include <stdint.h>

// Sahte kaynakların senaryo saati. Senaryo etkileri (örneğin 30. saniyede başlayan titreşim artışı)
// bu saate göre hesaplanır. Saat başlamadan önce sahte kaynaklar normal senaryonun değerlerini üretir.
// Saatin ne zaman başlayacağı MOCK_SCENARIO_CLOCK_START seçeneğiyle belirlenir:
// ilk MQTT bağlantısında ya da açılışta.
// Bütün işlevler birden fazla görevden çağrılabilir.

// Saati nowMs anında başlatır. Saat zaten başladıysa hiçbir şey yapmaz.
void scenarioClockStart(uint32_t nowMs);
bool scenarioClockStarted();
// Saat başladıysa başlangıçtan beri, başlamadıysa açılıştan beri geçen süre (ms).
uint32_t scenarioClockElapsedMs(uint32_t nowMs);
