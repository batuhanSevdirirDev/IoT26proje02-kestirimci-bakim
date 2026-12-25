#pragma once

#include <math.h>

// value'yu verilen ondalık basamak sayısına yuvarlar. Örnek: roundToDecimals(0.04217, 4) = 0.0422.
// Tam ortadaki değerler sıfırdan uzağa yuvarlanır (round işlevinin kuralı).
inline double roundToDecimals(double value, int decimals) {
  double scale = pow(10.0, decimals);
  return round(value * scale) / scale;
}
