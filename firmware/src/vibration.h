#pragma once

#include <stdint.h>

#include "signal_math.h"

// MPU-6050'den belirli sayıda ivme örneği okuyup titreşimi hesaplar.

struct VibrationMeasurement {
  // Başarıyla okunan örnek sayısı.
  uint32_t sampleCount;
  // Başarısız okuma sayısı.
  uint32_t errorCount;
  // Art arda MPU_CONSECUTIVE_ERROR_LIMIT hata olduğunda I2C hattının kaç kez yeniden açıldığı.
  uint32_t recoveryCount;
  // İlk okumadan son okumaya geçen süre (µs).
  uint32_t durationUs;
  // Art arda iki okuma arasındaki en uzun süre (µs).
  uint32_t longestGapUs;
  // Her eksende ivme (g).
  RunningStats x;
  RunningStats y;
  RunningStats z;
  // Her örnekte ivmenin büyüklüğü, yani karekök(x² + y² + z²) (g).
  RunningStats magnitude;
  // Titreşim (g): üç eksende ortalamadan sapmaların karekök ortalaması,
  // yani karekök(σx² + σy² + σz²). Hiç örnek yoksa NAN.
  double rmsG;
};

// sampleCount kadar ivme örneğini intervalUs arayla okur ve sonucu measurement içine yazar.
// Ölçüm sampleCount × intervalUs kadar sürer.
// Art arda MPU_CONSECUTIVE_ERROR_LIMIT okuma başarısız olursa I2C hattı yeniden açılır ve
// MPU-6050 yeniden ayarlanır.
void measureVibration(VibrationMeasurement& measurement, uint32_t sampleCount, uint32_t intervalUs);
