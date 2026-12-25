#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../device_config.h"
#include "../sensors/sensor_types.h"
#include "calibration_math.h"

// Kalibrasyonun aşamaları.
enum class CalibrationPhase : uint8_t {
  // Kalibrasyon yok. Açılışta kalıcı ayarlarda geçerli bir kalibrasyon yoksa bu aşamadan hemen
  // Collecting aşamasına geçilir.
  Idle,
  // Titreşim ve akım değerleri toplanıyor. Eşik denetimi yapılmaz.
  Collecting,
  // Eşikler hazır; eşik denetimi çalışır.
  Ready,
  Count
};

// Bir pencere verildikten sonra kalibrasyonun durumu.
enum class CalibrationStep : uint8_t {
  // Toplama sürüyor.
  Continue,
  // Yeterli pencere toplandı ve eşikler hesaplandı.
  Finished,
  // CALIBRATION_MAX_WINDOWS pencere içinde yeterli geçerli pencere toplanamadı.
  Failed
};

// Kalibrasyonun durum makinesi. CALIBRATION_WINDOW_COUNT geçerli pencere toplanınca eşikleri hesaplar.
// Titreşim ya da akımı geçersiz olan pencere sayılmaz. Yalnızca ana döngüden kullanılır.
class CalibrationRunner {
 public:
  // Kalıcı ayarlardan okunan kalibrasyonla Ready aşamasına geçer.
  void loadStored(const CalibrationSet& calibration);
  // Toplamayı baştan başlatır. Eski kalibrasyon varsa toplama başarısız olursa o kullanılmaya devam eder.
  void start();
  // Toplama sürerken bir pencere verir. pwmPercent, kalibrasyonun yapıldığı fan gücü olarak saklanır.
  CalibrationStep addWindow(const Measurement& measurement);

  CalibrationPhase phase() const;
  bool hasCalibration() const;
  // hasCalibration false iken çağrılmamalıdır.
  const CalibrationSet& calibration() const;
  // Toplanan geçerli pencere sayısı ve verilen toplam pencere sayısı.
  uint32_t validWindowCount() const;
  uint32_t totalWindowCount() const;
  // Son başarısız toplamada toplanabilen geçerli pencere sayısı. Toplama baştan başlasa da korunur.
  uint32_t failedValidWindowCount() const;

 private:
  double vibrationValues_[CALIBRATION_WINDOW_COUNT] = {};
  double currentValues_[CALIBRATION_WINDOW_COUNT] = {};
  uint32_t validWindows_ = 0;
  uint32_t totalWindows_ = 0;
  uint32_t failedValidWindows_ = 0;
  CalibrationSet calibration_ = {};
  bool hasCalibration_ = false;
  CalibrationPhase phase_ = CalibrationPhase::Idle;
};
