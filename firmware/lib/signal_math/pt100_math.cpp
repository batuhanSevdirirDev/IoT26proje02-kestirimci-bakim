#include "pt100_math.h"

#include <math.h>

namespace {
// IEC 60751 katsayıları: R(T) = R0 × (1 + A×T + B×T²)
constexpr double COEFFICIENT_A = 3.9083e-3;
constexpr double COEFFICIENT_B = -5.775e-7;
constexpr double CODE_FULL_SCALE = 32768.0;
}  // namespace

float max31865CodeToOhms(uint16_t code, float referenceOhm) {
  return static_cast<float>(code / CODE_FULL_SCALE * referenceOhm);
}

float pt100OhmsToCelsius(float ohms, float nominalOhm) {
  double ratio = static_cast<double>(ohms) / nominalOhm;
  double discriminant = COEFFICIENT_A * COEFFICIENT_A - 4.0 * COEFFICIENT_B * (1.0 - ratio);
  // Denklemin çözümü yoksa (çok yüksek direnç) NAN döner.
  if (discriminant < 0.0) return NAN;
  return static_cast<float>((-COEFFICIENT_A + sqrt(discriminant)) / (2.0 * COEFFICIENT_B));
}
