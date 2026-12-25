#include "validation_test.h"

#include <Arduino.h>
#include <esp_arduino_version.h>
#include <math.h>
#include <stdio.h>

#include "check_report.h"
#include "config.h"
#include "current_sensor.h"
#include "fan.h"
#include "log.h"
#include "pins.h"
#include "signal_math.h"
#include "texts.h"

namespace {

constexpr uint32_t STEP_COUNT = 8;
constexpr size_t RAW_LINE_BUFFER_SIZE = 160;
constexpr size_t SOFT_START_LINE_BUFFER_SIZE = 256;

// ---- Test boyunca tutulan değerler ----

uint32_t currentStepNumber = 0;

// Bütün ham bloklarda görülen en küçük ve en büyük ADC sayısı. Testin sonunda ADC'nin
// 0'a ya da 4095'e dayanıp dayanmadığı bunlarla denetlenir.
uint16_t lowestAdcRawSeen = ADC_RAW_MAXIMUM;
uint16_t highestAdcRawSeen = 0;

// Fanın akım çektiğine karar vermek için aşılması gereken akım. 2. adımda hesaplanır.
float detectionThresholdMilliamps = MINIMUM_DETECTION_MILLIAMPS;

// Ham örnek bloğu yaklaşık 1,6 KB'tır. Görev yığınını doldurmasın diye burada tutulur.
CurrentRawBlock rawBlock;

// Yumuşak kalkış sırasında ölçülen akımlar bu satırda toplanır ve kalkış bitince yazdırılır.
char softStartLine[SOFT_START_LINE_BUFFER_SIZE];
size_t softStartLineLength = 0;
float softStartPeakMilliamps = 0.0f;

// ---- Yardımcı işlevler ----

void startStep(const char* title, const char* visualCheck) {
  currentStepNumber++;
  logLine(TEXT_SEPARATOR_MINOR);
  logLine(TEXT_STEP_HEADER, static_cast<unsigned long>(currentStepNumber),
          static_cast<unsigned long>(STEP_COUNT), title);
  logLine(TEXT_STEP_VISUAL, visualCheck);
}

// Ham örnek bloğunu okur ve yazdırır: önce örneklerin kendisi, sonra okumanın zamanlaması,
// sonra bloğun özeti.
void readAndPrintRawBlock() {
  currentSensorReadBlock(rawBlock, RAW_BLOCK_SAMPLE_COUNT, RAW_BLOCK_INTERVAL_US);

  logLine(TEXT_RAW_HEADER, static_cast<unsigned long>(rawBlock.count),
          static_cast<unsigned long>(RAW_BLOCK_INTERVAL_US));

  // Her satırın başında o satırdaki ilk örneğin sıra numarası yazar.
  char line[RAW_LINE_BUFFER_SIZE];
  for (size_t first = 0; first < rawBlock.count; first += RAW_SAMPLES_PER_LINE) {
    int length = snprintf(line, sizeof(line), TEXT_RAW_ROW_START, static_cast<unsigned long>(first));
    for (size_t i = first; i < first + RAW_SAMPLES_PER_LINE && i < rawBlock.count; i++) {
      // snprintf hata verirse ya da satır dolarsa satırın geri kalanı yazılmaz.
      if (length < 0 || static_cast<size_t>(length) >= sizeof(line)) break;
      length += snprintf(line + length, sizeof(line) - length, TEXT_RAW_ROW_SAMPLE,
                         static_cast<unsigned>(rawBlock.samples[i].adcRaw),
                         static_cast<unsigned>(rawBlock.samples[i].millivolts));
    }
    logLine("%s", line);
  }

  logLine(TEXT_RAW_TIMING, static_cast<unsigned long>(rawBlock.durationUs),
          static_cast<unsigned long>(rawBlock.longestGapUs));

  const RunningStats& stats = rawBlock.millivoltStats;
  logLine(TEXT_RAW_SUMMARY, static_cast<unsigned>(rawBlock.adcRawMinimum),
          static_cast<unsigned>(rawBlock.adcRawMaximum), stats.minimum, stats.maximum, stats.mean(),
          stats.standardDeviation());

  // Fan PWM ile sürülürken akım PWM'in her periyodunda açılıp kapanır. Bloktaki en büyük ve
  // en küçük gerilimin farkı bu açılıp kapanmanın büyüklüğünü gösterir.
  double spreadMillivolts = stats.maximum - stats.minimum;
  logLine(TEXT_RAW_SPREAD, spreadMillivolts, spreadMillivolts / ACS712_MILLIVOLTS_PER_AMP * 1000.0);

  if (rawBlock.adcRawMinimum < lowestAdcRawSeen) lowestAdcRawSeen = rawBlock.adcRawMinimum;
  if (rawBlock.adcRawMaximum > highestAdcRawSeen) highestAdcRawSeen = rawBlock.adcRawMaximum;
}

// Ortalama gerilimi ölçer, akımı hesaplar, ikisini yazdırır ve akımı (mA) döndürür.
float measureAndPrintAverage() {
  RunningStats stats;
  currentSensorMeasureMillivolts(stats, AVERAGE_SAMPLE_COUNT, AVERAGE_SAMPLE_INTERVAL_US);
  float milliamps = currentSensorToMilliamps(stats.mean());
  logLine(TEXT_AVERAGE, static_cast<unsigned long>(AVERAGE_SAMPLE_COUNT),
          static_cast<unsigned long>(AVERAGE_SAMPLE_INTERVAL_US), stats.mean(), stats.minimum,
          stats.maximum, milliamps);
  return milliamps;
}

// Fan yeni duruma geçtikten sonra yapılan ölçüm: bekler, ham bloğu yazdırır, ortalamayı ölçer.
// waitText, beklemenin sebebini yazan metindir.
float waitAndMeasureStep(uint32_t waitMs, const char* waitText) {
  logLine(waitText, static_cast<unsigned long>(waitMs));
  delay(waitMs);
  readAndPrintRawBlock();
  return measureAndPrintAverage();
}

// fanSoftStart her adımdan sonra bu işlevi çağırır. Akım kısa bir ortalamayla ölçülür ve
// softStartLine satırına eklenir.
void recordSoftStartStep(int percent) {
  RunningStats stats;
  currentSensorMeasureMillivolts(stats, SOFT_START_SAMPLE_COUNT, SOFT_START_SAMPLE_INTERVAL_US);
  float milliamps = currentSensorToMilliamps(stats.mean());
  if (fabsf(milliamps) > fabsf(softStartPeakMilliamps)) softStartPeakMilliamps = milliamps;

  if (softStartLineLength >= sizeof(softStartLine)) return;
  int written = snprintf(softStartLine + softStartLineLength,
                         sizeof(softStartLine) - softStartLineLength, TEXT_SOFT_START_POINT,
                         percent, milliamps);
  if (written > 0) softStartLineLength += static_cast<size_t>(written);
}

void runSoftStartAndPrint(int targetPercent, bool forward) {
  int written = snprintf(softStartLine, sizeof(softStartLine), "%s", TEXT_SOFT_START_PREFIX);
  softStartLineLength = written > 0 ? static_cast<size_t>(written) : 0;
  softStartPeakMilliamps = 0.0f;

  fanSoftStart(targetPercent, forward, FAN_SOFT_START_STEP_DELAY_MS, recordSoftStartStep);

  logLine("%s", softStartLine);
  logLine(TEXT_SOFT_START_PEAK, softStartPeakMilliamps);
}

// Fan çalışırken akımın eşiği aşıp aşmadığını denetler. Aşmıyorsa sonuç resultWhenMissing olur.
// Akım eşiği aşıyorsa true döner.
bool checkCurrentFlowing(const char* label, float milliamps, CheckResult resultWhenMissing,
                         const char* hint) {
  if (fabsf(milliamps) > detectionThresholdMilliamps) {
    addCheck(CheckResult::Passed, CHECK_FLOWING_PASSED, label, milliamps,
             detectionThresholdMilliamps);
    return true;
  }
  addCheck(resultWhenMissing, CHECK_FLOWING_MISSING, label, milliamps, detectionThresholdMilliamps,
           hint);
  return false;
}

// Fan durduktan sonra akımın eşiğin altına inip inmediğini denetler.
void checkCurrentStopped(const char* label, float milliamps) {
  if (fabsf(milliamps) <= detectionThresholdMilliamps) {
    addCheck(CheckResult::Passed, CHECK_STOPPED_PASSED, label, milliamps,
             detectionThresholdMilliamps);
  } else {
    addCheck(CheckResult::Failed, CHECK_STOPPED_FAILED, label, milliamps,
             detectionThresholdMilliamps);
  }
}

// ---- Adımlar ----

// 1. adım: fan kapalıyken sıfır noktasını ölçer ve kaydeder.
void stepMeasureZero() {
  startStep(STEP_TITLE_ZERO, STEP_VISUAL_ZERO);
  fanStop();
  logLine(TEXT_WAIT_STOP, static_cast<unsigned long>(FAN_STOP_WAIT_MS));
  delay(FAN_STOP_WAIT_MS);

  readAndPrintRawBlock();
  float quietDeviation = rawBlock.millivoltStats.standardDeviation();
  if (quietDeviation <= QUIET_MAXIMUM_DEVIATION_MILLIVOLTS) {
    addCheck(CheckResult::Passed, CHECK_QUIET_PASSED, quietDeviation,
             QUIET_MAXIMUM_DEVIATION_MILLIVOLTS);
  } else {
    addCheck(CheckResult::Warning, CHECK_QUIET_WARNING, quietDeviation,
             QUIET_MAXIMUM_DEVIATION_MILLIVOLTS);
  }

  RunningStats stats;
  currentSensorMeasureMillivolts(stats, AVERAGE_SAMPLE_COUNT, AVERAGE_SAMPLE_INTERVAL_US);
  float zeroMillivolts = stats.mean();
  currentSensorSetZeroMillivolts(zeroMillivolts);
  logLine(TEXT_ZERO_AVERAGE, static_cast<unsigned long>(AVERAGE_SAMPLE_COUNT),
          static_cast<unsigned long>(AVERAGE_SAMPLE_INTERVAL_US), zeroMillivolts, stats.minimum,
          stats.maximum);

  if (zeroMillivolts >= ACS712_ZERO_MINIMUM_MILLIVOLTS &&
      zeroMillivolts <= ACS712_ZERO_MAXIMUM_MILLIVOLTS) {
    addCheck(CheckResult::Passed, CHECK_ZERO_PASSED, zeroMillivolts, ACS712_ZERO_MINIMUM_MILLIVOLTS,
             ACS712_ZERO_MAXIMUM_MILLIVOLTS);
  } else {
    addCheck(CheckResult::Failed, CHECK_ZERO_FAILED, zeroMillivolts, ACS712_ZERO_MINIMUM_MILLIVOLTS,
             ACS712_ZERO_MAXIMUM_MILLIVOLTS);
  }
}

// 2. adım: fan kapalıyken arka arkaya ölçüm yapar. Ölçümlerin sıfırdan en büyük sapması
// gürültüyü gösterir. Akım var sayılma eşiği bu sapmaya göre belirlenir.
void stepMeasureNoise() {
  startStep(STEP_TITLE_NOISE, STEP_VISUAL_NOISE);

  RunningStats noiseMilliamps;
  for (uint32_t i = 1; i <= NOISE_MEASUREMENT_COUNT; i++) {
    RunningStats stats;
    currentSensorMeasureMillivolts(stats, AVERAGE_SAMPLE_COUNT, AVERAGE_SAMPLE_INTERVAL_US);
    float milliamps = currentSensorToMilliamps(stats.mean());
    noiseMilliamps.add(milliamps);
    logLine(TEXT_NOISE_ROW, static_cast<unsigned long>(i), stats.mean(), milliamps);
    delay(NOISE_MEASUREMENT_INTERVAL_MS);
  }
  logLine(TEXT_NOISE_SUMMARY, noiseMilliamps.minimum, noiseMilliamps.maximum,
          noiseMilliamps.standardDeviation());

  float largestNoise =
      static_cast<float>(fmax(fabs(noiseMilliamps.minimum), fabs(noiseMilliamps.maximum)));
  detectionThresholdMilliamps = NOISE_MARGIN_FACTOR * largestNoise;
  if (detectionThresholdMilliamps < MINIMUM_DETECTION_MILLIAMPS) {
    detectionThresholdMilliamps = MINIMUM_DETECTION_MILLIAMPS;
  }
  logLine(TEXT_THRESHOLD, detectionThresholdMilliamps, largestNoise, NOISE_MARGIN_FACTOR,
          MINIMUM_DETECTION_MILLIAMPS);

  if (largestNoise <= MINIMUM_DETECTION_MILLIAMPS) {
    addCheck(CheckResult::Passed, CHECK_NOISE_PASSED,
             static_cast<unsigned long>(NOISE_MEASUREMENT_COUNT), largestNoise,
             MINIMUM_DETECTION_MILLIAMPS);
  } else {
    addCheck(CheckResult::Warning, CHECK_NOISE_WARNING,
             static_cast<unsigned long>(NOISE_MEASUREMENT_COUNT), largestNoise,
             MINIMUM_DETECTION_MILLIAMPS);
  }
}

void printSummary() {
  printCheckSummary();

  logLine(TEXT_VISUAL_TITLE);
  logLine(TEXT_VISUAL_DIRECTION);
  logLine(TEXT_VISUAL_REVERSE);
  logLine(TEXT_VISUAL_STOP);

  logLine(TEXT_TEST_END);
  logLine(TEXT_MONITOR_START, static_cast<unsigned long>(MONITOR_INTERVAL_MS));
}

}  // namespace

void runValidationTest() {
  checkReportReset();
  currentStepNumber = 0;
  lowestAdcRawSeen = ADC_RAW_MAXIMUM;
  highestAdcRawSeen = 0;
  detectionThresholdMilliamps = MINIMUM_DETECTION_MILLIAMPS;

  logLine(TEXT_SEPARATOR_MAJOR);
  logLine(TEXT_TITLE);
  logLine(TEXT_CORE_VERSION, ESP_ARDUINO_VERSION_MAJOR, ESP_ARDUINO_VERSION_MINOR,
          ESP_ARDUINO_VERSION_PATCH);
  logLine(TEXT_PINS, static_cast<unsigned>(PIN_FAN_INA), static_cast<unsigned>(PIN_FAN_INB),
          static_cast<unsigned>(PIN_ACS712_OUT));
  logLine(TEXT_TEST_PLAN);

  stepMeasureZero();
  stepMeasureNoise();

  // 3. adım: ileri %40. Fan duruştan kalktığı için yumuşak kalkış kullanılır.
  startStep(STEP_TITLE_FORWARD_40, STEP_VISUAL_FORWARD_40);
  runSoftStartAndPrint(40, true);
  float forward40 = waitAndMeasureStep(FAN_SETTLE_MS, TEXT_WAIT_SETTLE);
  // Küçük motorlar %40'ta kalkamayabilir; bu yüzden akım yoksa sonuç yalnız uyarıdır.
  checkCurrentFlowing(LABEL_FORWARD_40, forward40, CheckResult::Warning, HINT_LOW_POWER);

  // 4. adım: ileri %70. Fan zaten döndüğü için güç birden artırılır.
  startStep(STEP_TITLE_FORWARD_70, STEP_VISUAL_FORWARD_70);
  fan(70, true);
  float forward70 = waitAndMeasureStep(FAN_SETTLE_MS, TEXT_WAIT_SETTLE);
  bool forward70Flowing =
      checkCurrentFlowing(LABEL_FORWARD_70, forward70, CheckResult::Failed, HINT_FORWARD);
  // Akımın işaretine yalnız akım gerçekten ölçüldüyse bakılır; eşiğin altındaki değer gürültüdür.
  if (forward70Flowing) {
    if (forward70 > 0.0f) {
      addCheck(CheckResult::Passed, CHECK_SIGN_PASSED);
    } else {
      addCheck(CheckResult::Warning, CHECK_SIGN_WARNING);
    }
  }

  // 5. adım: ileri %100.
  startStep(STEP_TITLE_FORWARD_100, STEP_VISUAL_FORWARD_100);
  fan(100, true);
  float forward100 = waitAndMeasureStep(FAN_SETTLE_MS, TEXT_WAIT_SETTLE);
  checkCurrentFlowing(LABEL_FORWARD_100, forward100, CheckResult::Failed, HINT_FORWARD);

  // Hız arttıkça akımın büyüklüğü azalmamalı. İki ölçüm arasındaki fark eşikten küçükse
  // gürültü sayılır ve azalma olarak değerlendirilmez.
  bool currentIncreasesWithSpeed =
      fabsf(forward70) + detectionThresholdMilliamps >= fabsf(forward40) &&
      fabsf(forward100) + detectionThresholdMilliamps >= fabsf(forward70);
  if (currentIncreasesWithSpeed) {
    addCheck(CheckResult::Passed, CHECK_ORDER_PASSED, forward40, forward70, forward100);
  } else {
    addCheck(CheckResult::Warning, CHECK_ORDER_WARNING, forward40, forward70, forward100);
  }

  // 6. adım: dur. Ters yöne geçmeden önce motorun durması beklenir; dönen motora ters
  // yönde güç vermek büyük akım çeker.
  startStep(STEP_TITLE_STOP, STEP_VISUAL_STOP);
  fanStop();
  float stopped = waitAndMeasureStep(FAN_STOP_WAIT_MS, TEXT_WAIT_STOP);
  checkCurrentStopped(LABEL_STOP, stopped);

  // 7. adım: geri %70, yumuşak kalkışla.
  startStep(STEP_TITLE_REVERSE_70, STEP_VISUAL_REVERSE_70);
  runSoftStartAndPrint(70, false);
  float reverse70 = waitAndMeasureStep(FAN_SETTLE_MS, TEXT_WAIT_SETTLE);
  bool reverse70Flowing =
      checkCurrentFlowing(LABEL_REVERSE_70, reverse70, CheckResult::Failed, HINT_REVERSE);

  // Sensör L9110'un besleme hattındaysa akım her iki yönde aynı yöne akar ve işaret değişmez.
  // Sensör motor ile L9110 çıkışı arasındaysa yön değişince işaret de değişir.
  if (forward70Flowing && reverse70Flowing) {
    bool sameSign = (forward70 > 0.0f) == (reverse70 > 0.0f);
    logLine(sameSign ? TEXT_INFO_SIGN_SAME : TEXT_INFO_SIGN_CHANGED);
  }

  // 8. adım: dur.
  startStep(STEP_TITLE_FINAL_STOP, STEP_VISUAL_FINAL_STOP);
  fanStop();
  float finalStopped = waitAndMeasureStep(FAN_STOP_WAIT_MS, TEXT_WAIT_STOP);
  checkCurrentStopped(LABEL_FINAL_STOP, finalStopped);

  // ADC 4095 okuduysa giriş gerilimi ölçme aralığını aşmıştır. 0 okuduysa OUT ucunda gerilim yoktur.
  if (highestAdcRawSeen >= ADC_RAW_MAXIMUM) {
    addCheck(CheckResult::Failed, CHECK_ADC_CEILING_FAILED, static_cast<unsigned>(ADC_RAW_MAXIMUM));
  } else if (lowestAdcRawSeen == 0) {
    addCheck(CheckResult::Failed, CHECK_ADC_FLOOR_FAILED);
  } else {
    addCheck(CheckResult::Passed, CHECK_ADC_RANGE_PASSED, static_cast<unsigned>(lowestAdcRawSeen),
             static_cast<unsigned>(highestAdcRawSeen));
  }

  printSummary();
}

void printMonitorLine() {
  RunningStats stats;
  currentSensorMeasureMillivolts(stats, AVERAGE_SAMPLE_COUNT, AVERAGE_SAMPLE_INTERVAL_US);
  logLine(TEXT_MONITOR_LINE, stats.mean(), stats.minimum, stats.maximum,
          currentSensorToMilliamps(stats.mean()));
}
