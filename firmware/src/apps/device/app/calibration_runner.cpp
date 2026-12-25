#include "calibration_runner.h"

namespace {

// Kalibrasyon mesajındaki ondalık sayıları simülatörle aynıdır: titreşimin üç değeri 4 ondalık;
// akımın ortalaması ve eşiği 1, standart sapması 2 ondalık.
constexpr CalibrationRounding VIBRATION_ROUNDING = {VIBRATION_DECIMALS, VIBRATION_DECIMALS,
                                                    VIBRATION_DECIMALS};
constexpr CalibrationRounding CURRENT_ROUNDING = {CURRENT_DECIMALS, CALIBRATION_CURRENT_STD_DECIMALS,
                                                  CURRENT_DECIMALS};

}  // namespace

void CalibrationRunner::loadStored(const CalibrationSet& calibration) {
  calibration_ = calibration;
  hasCalibration_ = true;
  phase_ = CalibrationPhase::Ready;
}

void CalibrationRunner::start() {
  validWindows_ = 0;
  totalWindows_ = 0;
  phase_ = CalibrationPhase::Collecting;
}

CalibrationStep CalibrationRunner::addWindow(const Measurement& measurement) {
  if (phase_ != CalibrationPhase::Collecting) return CalibrationStep::Continue;

  totalWindows_++;
  bool valid = measurement.vibrationRmsG.status == SensorStatus::Ok &&
               measurement.currentMa.status == SensorStatus::Ok;
  if (valid) {
    vibrationValues_[validWindows_] = measurement.vibrationRmsG.value;
    currentValues_[validWindows_] = measurement.currentMa.value;
    validWindows_++;
  }

  if (validWindows_ >= CALIBRATION_WINDOW_COUNT) {
    calibration_.vibration =
        calibrateChannel(vibrationValues_, validWindows_, THRESHOLD_SIGMA_MULTIPLIER,
                         {0.0, CALIBRATION_MINIMUM_MARGIN_VIBRATION_RATIO}, VIBRATION_ROUNDING);
    calibration_.current =
        calibrateChannel(currentValues_, validWindows_, THRESHOLD_SIGMA_MULTIPLIER,
                         {CALIBRATION_MINIMUM_MARGIN_CURRENT_MA, 0.0}, CURRENT_ROUNDING);
    calibration_.pwmPercent = measurement.pwmPercent;
    hasCalibration_ = true;
    phase_ = CalibrationPhase::Ready;
    return CalibrationStep::Finished;
  }

  if (totalWindows_ >= CALIBRATION_MAX_WINDOWS) {
    failedValidWindows_ = validWindows_;
    // Eski kalibrasyon varsa o kullanılmaya devam eder. Hiç kalibrasyon yoksa eşik denetimi
    // yapılamaz; toplama baştan başlar ve kalibrasyon tekrar denenir.
    if (hasCalibration_) {
      phase_ = CalibrationPhase::Ready;
    } else {
      start();
    }
    return CalibrationStep::Failed;
  }
  return CalibrationStep::Continue;
}

CalibrationPhase CalibrationRunner::phase() const {
  return phase_;
}

bool CalibrationRunner::hasCalibration() const {
  return hasCalibration_;
}

const CalibrationSet& CalibrationRunner::calibration() const {
  return calibration_;
}

uint32_t CalibrationRunner::validWindowCount() const {
  return validWindows_;
}

uint32_t CalibrationRunner::totalWindowCount() const {
  return totalWindows_;
}

uint32_t CalibrationRunner::failedValidWindowCount() const {
  return failedValidWindows_;
}
