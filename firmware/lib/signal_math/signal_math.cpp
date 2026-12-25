#include "signal_math.h"

#include <math.h>

void RunningStats::reset() {
  count = 0;
  sum = 0.0;
  sumOfSquares = 0.0;
  minimum = 0.0;
  maximum = 0.0;
}

void RunningStats::add(double value) {
  // İlk örnek hem en küçük hem en büyük değerdir.
  if (count == 0 || value < minimum) minimum = value;
  if (count == 0 || value > maximum) maximum = value;
  count++;
  sum += value;
  sumOfSquares += value * value;
}

double RunningStats::mean() const {
  if (count == 0) return 0.0;
  return sum / count;
}

double RunningStats::standardDeviation() const {
  if (count == 0) return 0.0;
  // Varyans, karelerin ortalamasından ortalamanın karesi çıkarılarak bulunur.
  // Yuvarlama hatası sonucu çok küçük bir eksi sayı verebilir. Eksi varyans olamayacağı için 0 alınır.
  double average = mean();
  double variance = sumOfSquares / count - average * average;
  if (variance < 0.0) variance = 0.0;
  return sqrt(variance);
}

float acsMillivoltsToMilliamps(float outputMillivolts, float zeroMillivolts, float millivoltsPerAmp) {
  // Sıfır noktasından olan fark mV cinsindendir. mV / (mV/A) amper verir, 1000 ile çarpınca mA olur.
  return (outputMillivolts - zeroMillivolts) / millivoltsPerAmp * 1000.0f;
}
