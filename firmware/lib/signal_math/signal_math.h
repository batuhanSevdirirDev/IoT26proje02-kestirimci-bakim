#pragma once

#include <stdint.h>

// Arduino'ya bağlı olmayan hesaplar. Bu dosyalar ileride bilgisayarda birim testiyle de
// derlenebilsin diye Arduino.h içermez.

// Bir ölçüm dizisinin en küçük değerini, en büyük değerini, ortalamasını ve standart sapmasını
// hesaplar. Örnekleri saklamaz; her yeni örnekle toplamları günceller.
struct RunningStats {
  uint32_t count = 0;
  double sum = 0.0;
  double sumOfSquares = 0.0;
  double minimum = 0.0;
  double maximum = 0.0;

  void reset();
  void add(double value);
  // Hiç örnek yoksa 0 döner.
  double mean() const;
  // Hiç örnek yoksa 0 döner.
  double standardDeviation() const;
};

// ACS712'nin çıkış gerilimini akıma çevirir. Sonuç miliamperdir.
// zeroMillivolts, akım yokken ölçülen çıkış gerilimidir.
// millivoltsPerAmp, sensörün 1 A başına gerilim değişimidir (30 A sürümünde 66).
float acsMillivoltsToMilliamps(float outputMillivolts, float zeroMillivolts, float millivoltsPerAmp);
