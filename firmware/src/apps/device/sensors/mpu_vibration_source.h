#pragma once

#include <stdint.h>

#include "signal_math.h"
#include "sources.h"

// Gerçek titreşim kaynağı: MPU-6050 ya da aynı adreste çalışan MPU-6500 ailesi.
// Örnekleme görevi her 2 ms'de sampleTick'i çağırır; her çağrıda bir ivme örneği okunur.
// Pencere kapanınca titreşim, testlerde kullanılan formülle hesaplanır:
//   titreşim = karekök(σx² + σy² + σz²)
// Her eksenin ortalaması çıkarıldığı için yerçekimi ve kartın yönü sonuca girmez.
// Formül src/vibration.cpp içindeki measureVibration ile aynıdır. measureVibration burada
// kullanılmaz, çünkü 1 saniye boyunca işlemciyi meşgul ederek bekler.
class MpuVibrationSource : public WindowedSource {
 public:
  // I2C hattını açar ve MPU'yu ayarlar (mpuConfigure). Çip ayarlanamazsa false döner; kaynak
  // NotStarted verir ve MPU_START_RETRY_WINDOWS pencerede bir yeniden dener.
  bool begin() override;
  void sampleTick() override;
  // Penceredeki başarılı örnek sayısı, uyanış sayısının MINIMUM_VALID_SAMPLE_RATIO oranından
  // azsa ReadError döner.
  SensorReading finishWindow(uint32_t elapsedMs) override;
  const char* name() const override;

 private:
  void resetWindow();

  // Çipi bulup ayarlarını yazar. Çip cevap vermezse ayar denenmez; böylece en fazla bir okumanın
  // zaman aşımı beklenir.
  bool tryConfigure();
  // Çip kopunca ya da ayarını kaybedince çağrılır; ayar yeniden yazılana kadar örnek alınmaz.
  void markLost();

  // Ayarlar yazıldı ve geçerli. false iken örnek alınmaz.
  bool configured_ = false;
  // Açılıştan beri en az bir kez ayarlandı.
  bool everConfigured_ = false;
  // Bir sonraki sampleTick'te yeniden ayarlama denenir.
  bool attemptPending_ = false;
  // Son denemeden beri kapanan pencere sayısı.
  uint32_t windowsSinceAttempt_ = 0;
  RunningStats accelX_;
  RunningStats accelY_;
  RunningStats accelZ_;
  // Penceredeki uyanış sayısı.
  uint32_t ticksInWindow_ = 0;
  // Art arda başarısız okuma sayısı.
  uint32_t consecutiveErrors_ = 0;
  // Bu pencerede I2C hattı yeniden açıldı mı.
};
