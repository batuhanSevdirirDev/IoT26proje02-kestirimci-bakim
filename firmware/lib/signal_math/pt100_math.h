#pragma once

#include <stdint.h>

// PT100 hesapları. Arduino'ya bağlı değildir; bilgisayarda birim testiyle sınanır.

// MAX31865'in 15 bitlik ham değerini dirence çevirir: direnç = ham / 32768 × RREF.
float max31865CodeToOhms(uint16_t code, float referenceOhm);

// PT100 direncini sıcaklığa (°C) çevirir. IEC 60751'in 0 °C üstü için verdiği ikinci derece
// denklemi kullanır. -50 °C'ye kadar 0 °C altında da hata 0,05 °C'den küçüktür.
float pt100OhmsToCelsius(float ohms, float nominalOhm);
