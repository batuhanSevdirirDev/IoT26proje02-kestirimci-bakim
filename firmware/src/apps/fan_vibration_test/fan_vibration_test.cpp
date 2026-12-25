#include "fan_vibration_test.h"

#include <Arduino.h>
#include <esp_arduino_version.h>
#include <math.h>
#include <stdio.h>

#include "check_report.h"
#include "config.h"
#include "fan.h"
#include "log.h"
#include "mpu6050_raw.h"
#include "pins.h"
#include "signal_math.h"
#include "texts.h"
#include "timing.h"
#include "vibration.h"

namespace {

// Fanın çalıştırıldığı kademeler (yüzde). Fan kapalı ölçümler bunların önünde ve arkasında yapılır.
constexpr int RUNNING_LEVELS_PERCENT[] = {40, 70, 100};
constexpr size_t RUNNING_LEVEL_COUNT =
    sizeof(RUNNING_LEVELS_PERCENT) / sizeof(RUNNING_LEVELS_PERCENT[0]);

// MPU adımı + fan kapalı + çalışan kademeler + fan yeniden kapalı.
constexpr uint32_t STEP_COUNT = 1 + 1 + RUNNING_LEVEL_COUNT + 1;
constexpr size_t STEP_TITLE_BUFFER_SIZE = 48;
constexpr size_t RAW_LINE_BUFFER_SIZE = 160;
// Şartnamedeki alarm eşiği: kalibrasyon ortalaması + 3 standart sapma.
constexpr double THRESHOLD_SIGMA_COUNT = 3.0;

// Bir kademenin ölçüm sonucu.
struct LevelResult {
  // Fanın gücü (yüzde). 0 ise fan kapalıdır.
  int fanPercent;
  // Kademedeki 1 saniyelik ölçümlerin titreşim değerleri (g).
  RunningStats windowVibrationG;
  // Kademedeki bütün okumalarda görülen I2C hatası sayısı.
  uint32_t errorCount;
};

uint32_t currentStepNumber = 0;

LevelResult offBefore;
LevelResult runningLevels[RUNNING_LEVEL_COUNT];
LevelResult offAfter;

// Ölçümler sırayla yapıldığı için tek bir değişken yeterlidir.
VibrationMeasurement measurement;

// Ham örnekler önce bu dizilere okunur, sonra yazdırılır. Okuma sırasında seri ekrana yazmak
// örnekler arasındaki süreyi bozar.
MpuAccelSample rawSamples[FAN_VIBRATION_RAW_SAMPLE_COUNT];
bool rawSampleRead[FAN_VIBRATION_RAW_SAMPLE_COUNT];

// ---- Yardımcı işlevler ----

void startStep(const char* title) {
  currentStepNumber++;
  logLine(TEXT_SEPARATOR_MINOR);
  logLine(TEXT_STEP_HEADER, static_cast<unsigned long>(currentStepNumber),
          static_cast<unsigned long>(STEP_COUNT), title);
}

const char* modelName(MpuModel model) {
  switch (model) {
    case MpuModel::Mpu6050:
      return MODEL_MPU6050;
    case MpuModel::Mpu6500Family:
      return MODEL_MPU6500_FAMILY;
    default:
      return MODEL_UNKNOWN;
  }
}

// FAN_VIBRATION_RAW_SAMPLE_COUNT ivme örneğini 2 ms arayla okur, sonra yazdırır.
// Her satırda FAN_VIBRATION_RAW_SAMPLES_PER_LINE örnek vardır; satır başındaki sayı o satırın
// ilk örneğinin sıra numarasıdır.
void readAndPrintRawSamples() {
  uint32_t startUs = micros();
  uint32_t nextSampleUs = startUs;
  for (uint32_t i = 0; i < FAN_VIBRATION_RAW_SAMPLE_COUNT; i++) {
    waitUntilMicros(nextSampleUs);
    nextSampleUs += VIBRATION_SAMPLE_INTERVAL_US;
    rawSampleRead[i] = mpuReadAccel(rawSamples[i]);
  }
  uint32_t durationUs = micros() - startUs;

  logLine(TEXT_RAW_HEADER, static_cast<unsigned long>(FAN_VIBRATION_RAW_SAMPLE_COUNT),
          static_cast<unsigned long>(VIBRATION_SAMPLE_INTERVAL_US));

  char line[RAW_LINE_BUFFER_SIZE];
  for (uint32_t first = 0; first < FAN_VIBRATION_RAW_SAMPLE_COUNT;
       first += FAN_VIBRATION_RAW_SAMPLES_PER_LINE) {
    int length = snprintf(line, sizeof(line), TEXT_RAW_ROW_START, static_cast<unsigned long>(first));
    for (uint32_t i = first;
         i < first + FAN_VIBRATION_RAW_SAMPLES_PER_LINE && i < FAN_VIBRATION_RAW_SAMPLE_COUNT; i++) {
      // snprintf hata verirse ya da satır dolarsa satırın geri kalanı yazılmaz.
      if (length < 0 || static_cast<size_t>(length) >= sizeof(line)) break;
      if (rawSampleRead[i]) {
        length += snprintf(line + length, sizeof(line) - length, TEXT_RAW_ROW_SAMPLE,
                           rawSamples[i].x, rawSamples[i].y, rawSamples[i].z);
      } else {
        length += snprintf(line + length, sizeof(line) - length, "%s", TEXT_RAW_ROW_FAILED);
      }
    }
    logLine("%s", line);
  }

  // Son örneğin okunması da süreye girdiği için beklenen süre N × aralıktır.
  logLine(TEXT_RAW_DURATION, static_cast<unsigned long>(durationUs),
          static_cast<unsigned long>(FAN_VIBRATION_RAW_SAMPLE_COUNT * VIBRATION_SAMPLE_INTERVAL_US));
}

// Fan istenen kademeye getirildikten sonra çağrılır. Bekler, ham örnekleri yazdırır ve
// FAN_VIBRATION_WINDOW_COUNT tane 1 saniyelik titreşim ölçümü yapar.
void measureLevel(LevelResult& result, int fanPercent, uint32_t settleMs) {
  result.fanPercent = fanPercent;
  result.windowVibrationG.reset();
  result.errorCount = 0;

  logLine(TEXT_WAIT_SETTLE, static_cast<unsigned long>(settleMs));
  delay(settleMs);

  readAndPrintRawSamples();
  for (uint32_t i = 0; i < FAN_VIBRATION_RAW_SAMPLE_COUNT; i++) {
    if (!rawSampleRead[i]) result.errorCount++;
  }

  logLine(TEXT_WINDOW_HEADER, static_cast<unsigned long>(FAN_VIBRATION_WINDOW_COUNT));
  for (uint32_t window = 1; window <= FAN_VIBRATION_WINDOW_COUNT; window++) {
    measureVibration(measurement, VIBRATION_SAMPLE_COUNT, VIBRATION_SAMPLE_INTERVAL_US);
    result.errorCount += measurement.errorCount;
    if (measurement.sampleCount > 0) result.windowVibrationG.add(measurement.rmsG);
    logLine(TEXT_WINDOW_ROW, static_cast<unsigned long>(window), measurement.rmsG,
            measurement.x.mean(), measurement.y.mean(), measurement.z.mean(),
            measurement.magnitude.maximum, static_cast<unsigned long>(measurement.errorCount));
  }

  const RunningStats& stats = result.windowVibrationG;
  if (stats.count == 0) {
    logLine(TEXT_LEVEL_NO_DATA);
    return;
  }
  logLine(TEXT_LEVEL_SUMMARY, stats.mean(), stats.minimum, stats.maximum,
          stats.standardDeviation());
  // Fan kapalıyken alarm eşiği anlamlı değildir; yalnız fan çalışırken yazılır.
  if (fanPercent > 0) {
    logLine(TEXT_LEVEL_THRESHOLD,
            stats.mean() + THRESHOLD_SIGMA_COUNT * stats.standardDeviation());
  }
}

// Her kademeyi testin başındaki fan kapalı ölçümüyle karşılaştırır ve denetimleri yapar.
void compareLevels() {
  logLine(TEXT_COMPARE_TITLE);

  uint32_t totalErrors = offBefore.errorCount + offAfter.errorCount;
  for (const LevelResult& level : runningLevels) totalErrors += level.errorCount;
  if (totalErrors == 0) {
    addCheck(CheckResult::Passed, CHECK_I2C_ERRORS_NONE);
  } else {
    addCheck(CheckResult::Warning, CHECK_I2C_ERRORS_SOME, static_cast<unsigned long>(totalErrors));
  }

  // Fan kapalıyken titreşim ölçülemediyse oran hesaplanamaz.
  if (offBefore.windowVibrationG.count == 0 || offBefore.windowVibrationG.mean() <= 0.0) {
    addCheck(CheckResult::Warning, CHECK_COMPARE_MISSING);
    return;
  }
  double baselineG = offBefore.windowVibrationG.mean();
  logLine(TEXT_COMPARE_OFF, baselineG);

  double fullSpeedRatio = 0.0;
  for (const LevelResult& level : runningLevels) {
    double ratio = level.windowVibrationG.mean() / baselineG;
    logLine(TEXT_COMPARE_ROW, level.fanPercent, level.windowVibrationG.mean(), ratio);
    if (level.fanPercent == 100) fullSpeedRatio = ratio;
  }
  double finalOffRatio = offAfter.windowVibrationG.mean() / baselineG;
  logLine(TEXT_COMPARE_OFF_AFTER, offAfter.windowVibrationG.mean(), finalOffRatio);

  if (fullSpeedRatio >= FAN_VIBRATION_DETECTION_RATIO) {
    addCheck(CheckResult::Passed, CHECK_DETECTION_PASSED, fullSpeedRatio,
             FAN_VIBRATION_DETECTION_RATIO);
  } else {
    addCheck(CheckResult::Warning, CHECK_DETECTION_WARNING, fullSpeedRatio,
             FAN_VIBRATION_DETECTION_RATIO);
  }

  if (finalOffRatio <= FAN_VIBRATION_FINAL_OFF_MAXIMUM_RATIO) {
    addCheck(CheckResult::Passed, CHECK_FINAL_OFF_PASSED, finalOffRatio,
             FAN_VIBRATION_FINAL_OFF_MAXIMUM_RATIO);
  } else {
    addCheck(CheckResult::Warning, CHECK_FINAL_OFF_WARNING, finalOffRatio,
             FAN_VIBRATION_FINAL_OFF_MAXIMUM_RATIO);
  }
}

}  // namespace

bool runFanVibrationTest() {
  checkReportReset();
  currentStepNumber = 0;
  fanStop();

  logLine(TEXT_SEPARATOR_MAJOR);
  logLine(TEXT_TITLE);
  logLine(TEXT_CORE_VERSION, ESP_ARDUINO_VERSION_MAJOR, ESP_ARDUINO_VERSION_MINOR,
          ESP_ARDUINO_VERSION_PATCH);
  logLine(TEXT_PINS, static_cast<unsigned>(PIN_FAN_INA), static_cast<unsigned>(PIN_FAN_INB),
          static_cast<unsigned>(PIN_I2C_SDA), static_cast<unsigned>(PIN_I2C_SCL));
  logLine(TEXT_TEST_PLAN, static_cast<unsigned long>(FAN_VIBRATION_WINDOW_COUNT));

  // 1. adım: MPU. Ayarlanamazsa fan hiç çalıştırılmaz.
  startStep(STEP_TITLE_MPU);
  if (!mpuConfigure()) {
    addCheck(CheckResult::Failed, CHECK_MPU_FAILED);
    printCheckSummary();
    logLine(TEXT_TEST_STOPPED);
    return false;
  }
  addCheck(CheckResult::Passed, CHECK_MPU_READY, modelName(mpuDetectedModel()));

  // 2. adım: fan kapalı. Motor önceki çalıştırmadan dönüyor olabileceği için durması beklenir.
  startStep(STEP_TITLE_OFF_BEFORE);
  fanStop();
  measureLevel(offBefore, 0, FAN_STOP_WAIT_MS);

  // 3-5. adımlar: fan kademeleri. İlk kademede fan duruştan kalktığı için yumuşak kalkış
  // kullanılır; sonrakilerde fan zaten döndüğü için güç birden artırılır.
  for (size_t i = 0; i < RUNNING_LEVEL_COUNT; i++) {
    int percent = RUNNING_LEVELS_PERCENT[i];
    char title[STEP_TITLE_BUFFER_SIZE];
    snprintf(title, sizeof(title), TEXT_STEP_TITLE_RUNNING, percent);
    startStep(title);
    if (i == 0) {
      fanSoftStart(percent, true);
      logLine(TEXT_SOFT_START);
    } else {
      fan(percent, true);
    }
    measureLevel(runningLevels[i], percent, FAN_VIBRATION_SETTLE_MS);
  }

  // 6. adım: fan yeniden kapalı.
  startStep(STEP_TITLE_OFF_AFTER);
  fanStop();
  measureLevel(offAfter, 0, FAN_STOP_WAIT_MS);

  compareLevels();
  printCheckSummary();
  logLine(TEXT_TEST_END);
  logLine(TEXT_MONITOR_START);
  return true;
}

void printFanVibrationMonitorLine() {
  measureVibration(measurement, VIBRATION_SAMPLE_COUNT, VIBRATION_SAMPLE_INTERVAL_US);
  logLine(TEXT_MONITOR_LINE, measurement.rmsG, static_cast<unsigned long>(measurement.errorCount));
}
