#include "endurance_test.h"

#include <Arduino.h>
#include <math.h>
#include <stdio.h>

#include "calibration_math.h"
#include "check_report.h"
#include "config.h"
#include "current_sensor.h"
#include "fan.h"
#include "i2c_util.h"
#include "log.h"
#include "mpu6050_raw.h"
#include "pins.h"
#include "signal_math.h"
#include "temperature_monitor.h"
#include "texts.h"
#include "threshold_detector.h"
#include "timing.h"

namespace {

constexpr uint32_t STEP_COUNT = 10;
// Bir pencere 500 adımdır; her adım 2 ms sürer.
constexpr uint32_t TICKS_PER_WINDOW = VIBRATION_SAMPLE_COUNT;
constexpr uint32_t MINIMUM_VALID_VIBRATION_SAMPLES =
    static_cast<uint32_t>(TICKS_PER_WINDOW * ENDURANCE_MINIMUM_VALID_SAMPLE_RATIO);
constexpr uint32_t SECONDS_PER_MINUTE = 60;
// Kalibrasyon ve denetim için tutulan sabit değerler.
constexpr uint32_t NO_LATENCY = UINT32_MAX;

constexpr CalibrationRounding VIBRATION_ROUNDING = {
    ENDURANCE_VIBRATION_DECIMALS, ENDURANCE_VIBRATION_DECIMALS, ENDURANCE_VIBRATION_DECIMALS};
constexpr CalibrationRounding CURRENT_ROUNDING = {
    ENDURANCE_CURRENT_DECIMALS, ENDURANCE_CURRENT_STD_DECIMALS, ENDURANCE_CURRENT_DECIMALS};

// ---- Kanallar ----

enum class Channel : uint8_t { Current, Vibration, Count };
constexpr size_t CHANNEL_COUNT = static_cast<size_t>(Channel::Count);
// Channel ile aynı sırada olmalıdır.
constexpr const char* CHANNEL_NAMES[] = {CHANNEL_CURRENT, CHANNEL_VIBRATION};
static_assert(sizeof(CHANNEL_NAMES) / sizeof(CHANNEL_NAMES[0]) == CHANNEL_COUNT,
              "Her kanalın bir adı olmalı");

size_t channelIndex(Channel channel) {
  return static_cast<size_t>(channel);
}

// ---- Bir pencerenin sonucu ----

struct WindowResult {
  // Akım (mA). İşareti ENDURANCE_CURRENT_POLARITY ile düzeltilmiştir.
  double currentMa;
  // Penceredeki ivme örneklerinin en az %90'ı okunabildiyse true.
  bool vibrationValid;
  // Titreşim (g). vibrationValid false ise kullanılmaz.
  double vibrationG;
  uint32_t i2cErrors;
  uint32_t durationUs;
};

// Bir pencerede kanalların eşik ve alarm durumu.
struct WindowEvents {
  DetectorEvent event[CHANNEL_COUNT];
};

// ---- Dakikalık özet ----

struct MinuteSummary {
  RunningStats currentMa;
  RunningStats vibrationG;
  RunningStats temperatureC;
  uint32_t aboveCount[CHANNEL_COUNT];
  uint32_t invalidWindows;
  uint32_t windows;
  uint32_t minuteNumber;
};

// ---- Test boyunca tutulan değerler ----

uint32_t currentStepNumber = 0;
// Başlangıç fazından beri ölçülen pencere sayısı. VERI satırlarındaki "saniye" budur.
uint32_t elapsedSeconds = 0;

bool calibrated = false;
ChannelCalibration calibration[CHANNEL_COUNT];
ThresholdDetector detectors[CHANNEL_COUNT];

uint32_t totalWindows = 0;
uint32_t invalidWindows = 0;
uint32_t slowWindows = 0;
uint32_t totalI2cErrors = 0;

MinuteSummary minuteSummary;
// Süren ya da son biten fazın ilk ve son dakikasının özeti.
MinuteSummary phaseFirstMinute;
MinuteSummary phaseLastMinute;

// Fazdaki art arda sıcaklık okumalarının farkları. Gürültü, yavaş ısınmadan etkilenmesin diye
// değerlerin kendisinden değil bu farklardan hesaplanır.
RunningStats temperatureSteps;
TemperatureSnapshot previousTemperature = {};

// Fazların son dakikasındaki ortalama sıcaklık (°C) ve fan kapalı/açık gürültü.
double restTemperature = NAN;
double normalTemperature = NAN;
double fullPowerTemperature = NAN;
double cooldownTemperature = NAN;
double restNoise = NAN;
double normalNoise = NAN;

// Kalibrasyonda toplanan değerler.
double calibrationValues[CHANNEL_COUNT][ENDURANCE_CALIBRATION_WINDOW_COUNT];

// ---- Yardımcı işlevler ----

// Hiç geçerli okuma yoksa NAN döner.
double temperatureMean(const MinuteSummary& summary) {
  return summary.temperatureC.count > 0 ? summary.temperatureC.mean() : NAN;
}

// Bir okumanın gürültüsü (standart sapma). İki okumanın farkında iki okumanın gürültüsü bulunduğu
// için farkların standart sapması karekök(2)'ye bölünür.
double temperatureNoise() {
  return temperatureSteps.count > 0 ? temperatureSteps.standardDeviation() / sqrt(2.0) : NAN;
}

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

// 1 saniyelik pencere: 500 adım, her adımda bir ivme ve ENDURANCE_CURRENT_SAMPLES_PER_TICK akım
// örneği. Asıl uygulamanın örnekleme görevi de aynı düzende örnekler.
// Art arda MPU_CONSECUTIVE_ERROR_LIMIT ivme okuması başarısız olursa I2C hattı yeniden açılır.
void measureWindow(WindowResult& result) {
  RunningStats accelX, accelY, accelZ, millivolts;
  uint32_t errors = 0;
  uint32_t consecutiveErrors = 0;

  uint32_t startUs = micros();
  uint32_t nextTickUs = startUs;
  for (uint32_t tick = 0; tick < TICKS_PER_WINDOW; tick++) {
    waitUntilMicros(nextTickUs);
    nextTickUs += VIBRATION_SAMPLE_INTERVAL_US;

    MpuAccelSample sample;
    if (mpuReadAccel(sample)) {
      consecutiveErrors = 0;
      accelX.add(mpuAccelToG(sample.x));
      accelY.add(mpuAccelToG(sample.y));
      accelZ.add(mpuAccelToG(sample.z));
    } else {
      errors++;
      consecutiveErrors++;
      if (consecutiveErrors >= MPU_CONSECUTIVE_ERROR_LIMIT) {
        i2cRecover();
        mpuConfigure();
        consecutiveErrors = 0;
        // Yeniden açma onlarca ms sürer; kaçırılan adımlar art arda okunmasın.
        nextTickUs = micros();
      }
    }

    for (uint32_t i = 0; i < ENDURANCE_CURRENT_SAMPLES_PER_TICK; i++) {
      millivolts.add(analogReadMilliVolts(PIN_ACS712_OUT));
    }
  }

  result.durationUs = micros() - startUs;
  result.i2cErrors = errors;
  result.currentMa = ENDURANCE_CURRENT_POLARITY * currentSensorToMilliamps(millivolts.mean());
  result.vibrationValid = accelX.count >= MINIMUM_VALID_VIBRATION_SAMPLES;
  result.vibrationG = 0.0;
  if (result.vibrationValid) {
    double sx = accelX.standardDeviation();
    double sy = accelY.standardDeviation();
    double sz = accelZ.standardDeviation();
    result.vibrationG = sqrt(sx * sx + sy * sy + sz * sz);
  }
}

void resetMinuteSummary(uint32_t minuteNumber) {
  minuteSummary.currentMa.reset();
  minuteSummary.vibrationG.reset();
  minuteSummary.temperatureC.reset();
  for (size_t channel = 0; channel < CHANNEL_COUNT; channel++) minuteSummary.aboveCount[channel] = 0;
  minuteSummary.invalidWindows = 0;
  minuteSummary.windows = 0;
  minuteSummary.minuteNumber = minuteNumber;
}

// Dakikalık özeti yazdırır. Fazın sonunda dakika dolmamışsa yarım dakikanın özeti de yazdırılır.
void printMinuteSummary(const char* phase) {
  if (minuteSummary.windows == 0) return;
  if (minuteSummary.minuteNumber == 1) phaseFirstMinute = minuteSummary;
  phaseLastMinute = minuteSummary;
  const RunningStats& current = minuteSummary.currentMa;
  const RunningStats& vibration = minuteSummary.vibrationG;
  if (calibrated) {
    logLine(TEXT_MINUTE_SUMMARY, phase, static_cast<unsigned long>(minuteSummary.minuteNumber),
            current.mean(), current.minimum, current.maximum, vibration.mean(), vibration.minimum,
            vibration.maximum,
            static_cast<unsigned long>(minuteSummary.aboveCount[channelIndex(Channel::Current)]),
            static_cast<unsigned long>(minuteSummary.aboveCount[channelIndex(Channel::Vibration)]),
            static_cast<unsigned long>(minuteSummary.invalidWindows));
  } else {
    logLine(TEXT_MINUTE_SUMMARY_NO_THRESHOLD, phase,
            static_cast<unsigned long>(minuteSummary.minuteNumber), current.mean(), current.minimum,
            current.maximum, vibration.mean(), vibration.minimum, vibration.maximum,
            static_cast<unsigned long>(minuteSummary.invalidWindows));
  }
  const RunningStats& temperature = minuteSummary.temperatureC;
  logLine(TEXT_MINUTE_TEMPERATURE, phase, static_cast<unsigned long>(minuteSummary.minuteNumber),
          temperatureMean(minuteSummary), temperature.minimum, temperature.maximum,
          static_cast<unsigned long>(temperature.count));
}

// Son sıcaklık okumasını özete ve gürültü hesabına ekler. Son pencereden beri yeni okuma
// yapılmadıysa aynı değer ikinci kez eklenmez.
void recordTemperature(const TemperatureSnapshot& temperature) {
  if (temperature.readCount == previousTemperature.readCount) return;
  if (temperature.valid) {
    minuteSummary.temperatureC.add(temperature.celsius);
    if (previousTemperature.valid) {
      temperatureSteps.add(temperature.celsius - previousTemperature.celsius);
    }
  }
  previousTemperature = temperature;
}

void startPhaseSummary() {
  temperatureSteps.reset();
  resetMinuteSummary(1);
}

void finishPhaseSummary(const char* phase) {
  printMinuteSummary(phase);
}

// Bir pencereyi ölçer, sayaçlara ekler, kalibrasyon varsa alarm kuralını uygular ve VERI satırını
// yazar. Alarm başlayan ya da biten kanallar events içinde döner.
WindowEvents measureAndRecord(const char* phase, int pwmPercent, WindowResult& result) {
  measureWindow(result);
  elapsedSeconds++;
  totalWindows++;
  totalI2cErrors += result.i2cErrors;
  if (!result.vibrationValid) invalidWindows++;
  if (result.durationUs > ENDURANCE_SLOW_WINDOW_US) slowWindows++;

  WindowEvents events = {};
  bool above[CHANNEL_COUNT] = {};
  if (calibrated) {
    size_t current = channelIndex(Channel::Current);
    size_t vibration = channelIndex(Channel::Vibration);

    above[current] = result.currentMa > calibration[current].threshold;
    events.event[current] = detectors[current].update(result.currentMa, calibration[current].threshold);

    // Geçersiz titreşim penceresi alarm kuralına verilmez; ürün de geçersiz değeri denetlemez.
    if (result.vibrationValid) {
      above[vibration] = result.vibrationG > calibration[vibration].threshold;
      events.event[vibration] =
          detectors[vibration].update(result.vibrationG, calibration[vibration].threshold);
    }

    for (size_t channel = 0; channel < CHANNEL_COUNT; channel++) {
      double value = channel == current ? result.currentMa : result.vibrationG;
      if (events.event[channel] == DetectorEvent::Start) {
        logLine(TEXT_ALARM_START, CHANNEL_NAMES[channel], static_cast<unsigned long>(elapsedSeconds),
                value, calibration[channel].threshold);
      } else if (events.event[channel] == DetectorEvent::End) {
        logLine(TEXT_ALARM_END, CHANNEL_NAMES[channel], static_cast<unsigned long>(elapsedSeconds),
                value, calibration[channel].threshold);
      }
    }
  }

  int currentAbove = above[channelIndex(Channel::Current)] ? 1 : 0;
  int vibrationAbove = above[channelIndex(Channel::Vibration)] ? 1 : 0;
  int currentAlarm = detectors[channelIndex(Channel::Current)].isAlarmActive() ? 1 : 0;
  int vibrationAlarm = detectors[channelIndex(Channel::Vibration)].isAlarmActive() ? 1 : 0;
  TemperatureSnapshot temperature = temperatureMonitorSnapshot();
  char temperatureText[TEMPERATURE_TEXT_BUFFER_SIZE];
  if (temperature.valid) {
    snprintf(temperatureText, sizeof(temperatureText), TEXT_TEMPERATURE_VALUE, temperature.celsius);
  } else {
    snprintf(temperatureText, sizeof(temperatureText), "%s", TEXT_TEMPERATURE_INVALID);
  }
  if (result.vibrationValid) {
    logLine(TEXT_DATA_LINE, static_cast<unsigned long>(elapsedSeconds), phase, pwmPercent,
            result.currentMa, result.vibrationG, currentAbove, vibrationAbove, currentAlarm,
            vibrationAlarm, static_cast<unsigned long>(result.i2cErrors), temperatureText,
            static_cast<unsigned>(temperature.faults));
  } else {
    logLine(TEXT_DATA_LINE_NO_VIBRATION, static_cast<unsigned long>(elapsedSeconds), phase,
            pwmPercent, result.currentMa, currentAbove, vibrationAbove, currentAlarm, vibrationAlarm,
            static_cast<unsigned long>(result.i2cErrors), temperatureText,
            static_cast<unsigned>(temperature.faults));
  }

  recordTemperature(temperature);
  minuteSummary.currentMa.add(result.currentMa);
  if (result.vibrationValid) {
    minuteSummary.vibrationG.add(result.vibrationG);
  } else {
    minuteSummary.invalidWindows++;
  }
  for (size_t channel = 0; channel < CHANNEL_COUNT; channel++) {
    if (above[channel]) minuteSummary.aboveCount[channel]++;
  }
  minuteSummary.windows++;
  if (minuteSummary.windows >= ENDURANCE_SUMMARY_INTERVAL_SECONDS) {
    printMinuteSummary(phase);
    resetMinuteSummary(minuteSummary.minuteNumber + 1);
  }

  // Görev zamanlayıcısının boşta görevi kısa bir an çalışabilsin. Test dakikalarca kesintisiz
  // ölçüm yaptığı için her pencereden sonra 1 ms beklenir.
  delay(1);
  return events;
}

// ---- Adımlar ----

bool stepMpu() {
  startStep(STEP_TITLE_MPU);
  if (!mpuConfigure()) {
    addCheck(CheckResult::Failed, CHECK_MPU_FAILED);
    return false;
  }
  addCheck(CheckResult::Passed, CHECK_MPU_READY, modelName(mpuDetectedModel()));
  return true;
}

// PT100 okunamıyorsa test baştan durur; bir saatlik kayıt sıcaklıksız kalmasın.
bool stepPt100() {
  startStep(STEP_TITLE_PT100);
  bool started = temperatureMonitorStart();
  TemperatureSnapshot temperature = temperatureMonitorSnapshot();
  if (!started) {
    addCheck(CheckResult::Failed, CHECK_PT100_FAILED, static_cast<unsigned>(temperature.faults));
    return false;
  }
  addCheck(CheckResult::Passed, CHECK_PT100_READY, temperature.celsius);
  return true;
}

bool stepZero() {
  startStep(STEP_TITLE_ZERO);
  fanStop();
  logLine(TEXT_WAIT_STOP, static_cast<unsigned long>(FAN_STOP_WAIT_MS));
  delay(FAN_STOP_WAIT_MS);

  RunningStats stats;
  currentSensorMeasureMillivolts(stats, AVERAGE_SAMPLE_COUNT, AVERAGE_SAMPLE_INTERVAL_US);
  double zeroMillivolts = stats.mean();
  currentSensorSetZeroMillivolts(zeroMillivolts);

  if (zeroMillivolts < ACS712_ZERO_MINIMUM_MILLIVOLTS ||
      zeroMillivolts > ACS712_ZERO_MAXIMUM_MILLIVOLTS) {
    addCheck(CheckResult::Failed, CHECK_ZERO_FAILED, zeroMillivolts, ACS712_ZERO_MINIMUM_MILLIVOLTS,
             ACS712_ZERO_MAXIMUM_MILLIVOLTS);
    return false;
  }
  addCheck(CheckResult::Passed, CHECK_ZERO_PASSED, zeroMillivolts, ACS712_ZERO_MINIMUM_MILLIVOLTS,
           ACS712_ZERO_MAXIMUM_MILLIVOLTS);
  return true;
}

// Fanın gücü değişmeden seconds saniye ölçer. Faz bitince phaseFirstMinute, phaseLastMinute ve
// temperatureSteps bu fazın değerlerini tutar.
void holdPhase(const char* phase, int pwmPercent, uint32_t seconds) {
  startPhaseSummary();
  WindowResult result;
  for (uint32_t second = 0; second < seconds; second++) measureAndRecord(phase, pwmPercent, result);
  finishPhaseSummary(phase);
}

// Fan kapalıyken başlangıç sıcaklığı. stepZero fanı durdurmuştur.
void stepRest() {
  startStep(STEP_TITLE_REST);
  holdPhase(PHASE_REST, 0, ENDURANCE_REST_SECONDS);
  restTemperature = temperatureMean(phaseLastMinute);
  restNoise = temperatureNoise();
}

// Fan sürekli anomali gücünde: ısınma ve akımın zamanla değişimi. Alarm kuralı çalışmaya devam
// eder; bu fazda alarm çıkması beklenir ve denetlenmez.
void stepFullPower() {
  startStep(STEP_TITLE_FULL_POWER);
  fan(ENDURANCE_ANOMALY_PWM_PERCENT, true);
  holdPhase(PHASE_FULL_POWER, ENDURANCE_ANOMALY_PWM_PERCENT, ENDURANCE_FULL_POWER_SECONDS);
  fullPowerTemperature = temperatureMean(phaseLastMinute);
  double firstCurrent = phaseFirstMinute.currentMa.mean();
  double lastCurrent = phaseLastMinute.currentMa.mean();
  logLine(TEXT_FULL_POWER_CURRENT, ENDURANCE_ANOMALY_PWM_PERCENT, firstCurrent, lastCurrent,
          lastCurrent - firstCurrent);
}

void stepCooldown() {
  startStep(STEP_TITLE_COOLDOWN);
  fanStop();
  holdPhase(PHASE_COOLDOWN, 0, ENDURANCE_COOLDOWN_SECONDS);
  cooldownTemperature = temperatureMean(phaseLastMinute);
}

// Isınma miktarı yalnız yazılır; fanın ne kadar ısınması gerektiği bilinmediği için denetlenmez.
void evaluateTemperature() {
  logLine(TEXT_TEMPERATURE_TITLE);
  logLine(TEXT_TEMPERATURE_REST, restTemperature);
  logLine(TEXT_TEMPERATURE_FAN, ENDURANCE_NORMAL_PWM_PERCENT, normalTemperature,
          normalTemperature - restTemperature);
  logLine(TEXT_TEMPERATURE_FAN, ENDURANCE_ANOMALY_PWM_PERCENT, fullPowerTemperature,
          fullPowerTemperature - restTemperature);
  logLine(TEXT_TEMPERATURE_COOLDOWN, cooldownTemperature, cooldownTemperature - restTemperature);
  logLine(TEXT_TEMPERATURE_NOISE, restNoise, ENDURANCE_NORMAL_PWM_PERCENT, normalNoise);
  logLine(TEXT_TEMPERATURE_NOTE);

  TemperatureSnapshot temperature = temperatureMonitorSnapshot();
  if (temperature.invalidCount == 0) {
    addCheck(CheckResult::Passed, CHECK_TEMPERATURE_READS_PASSED,
             static_cast<unsigned long>(temperature.readCount));
  } else {
    addCheck(CheckResult::Failed, CHECK_TEMPERATURE_READS_FAILED,
             static_cast<unsigned long>(temperature.readCount),
             static_cast<unsigned long>(temperature.invalidCount));
  }
  bool stepOk = temperature.largestStep <= ENDURANCE_TEMPERATURE_MAXIMUM_STEP_C;
  addCheck(stepOk ? CheckResult::Passed : CheckResult::Failed,
           stepOk ? CHECK_TEMPERATURE_STEP_PASSED : CHECK_TEMPERATURE_STEP_FAILED,
           temperature.largestStep, ENDURANCE_TEMPERATURE_MAXIMUM_STEP_C);
  bool belowLimit = temperature.highest < ENDURANCE_TEMPERATURE_THRESHOLD_C;
  addCheck(belowLimit ? CheckResult::Passed : CheckResult::Failed,
           belowLimit ? CHECK_TEMPERATURE_LIMIT_PASSED : CHECK_TEMPERATURE_LIMIT_FAILED,
           temperature.highest, ENDURANCE_TEMPERATURE_THRESHOLD_C);
}

void stepWarmup() {
  startStep(STEP_TITLE_WARMUP);
  fanSoftStart(ENDURANCE_NORMAL_PWM_PERCENT, true);
  startPhaseSummary();
  WindowResult result;
  for (uint32_t second = 0; second < ENDURANCE_WARMUP_SECONDS; second++) {
    measureAndRecord(PHASE_WARMUP, ENDURANCE_NORMAL_PWM_PERCENT, result);
  }
  finishPhaseSummary(PHASE_WARMUP);
}

// Fan normal güçte çalışırken ENDURANCE_CALIBRATION_WINDOW_COUNT geçerli pencere toplar ve
// eşikleri ürünle aynı hesapla bulur.
bool stepCalibration() {
  startStep(STEP_TITLE_CALIBRATION);
  startPhaseSummary();

  uint32_t validWindows = 0;
  uint32_t triedWindows = 0;
  WindowResult result;
  while (validWindows < ENDURANCE_CALIBRATION_WINDOW_COUNT &&
         triedWindows < ENDURANCE_CALIBRATION_MAX_WINDOWS) {
    measureAndRecord(PHASE_CALIBRATION, ENDURANCE_NORMAL_PWM_PERCENT, result);
    triedWindows++;
    if (!result.vibrationValid) continue;
    calibrationValues[channelIndex(Channel::Current)][validWindows] = result.currentMa;
    calibrationValues[channelIndex(Channel::Vibration)][validWindows] = result.vibrationG;
    validWindows++;
  }
  finishPhaseSummary(PHASE_CALIBRATION);

  if (validWindows < ENDURANCE_CALIBRATION_WINDOW_COUNT) {
    addCheck(CheckResult::Failed, CHECK_CALIBRATION_FAILED, static_cast<unsigned long>(triedWindows),
             static_cast<unsigned long>(validWindows),
             static_cast<unsigned long>(ENDURANCE_CALIBRATION_WINDOW_COUNT));
    return false;
  }

  size_t current = channelIndex(Channel::Current);
  size_t vibration = channelIndex(Channel::Vibration);
  calibration[current] = calibrateChannel(calibrationValues[current], validWindows,
                                          ENDURANCE_THRESHOLD_SIGMA_MULTIPLIER,
                                          {ENDURANCE_MARGIN_CURRENT_MA, 0.0}, CURRENT_ROUNDING);
  calibration[vibration] = calibrateChannel(calibrationValues[vibration], validWindows,
                                            ENDURANCE_THRESHOLD_SIGMA_MULTIPLIER,
                                            {0.0, ENDURANCE_MARGIN_VIBRATION_RATIO}, VIBRATION_ROUNDING);

  const double margins[CHANNEL_COUNT] = {
      ENDURANCE_MARGIN_CURRENT_MA,
      ENDURANCE_MARGIN_VIBRATION_RATIO * calibration[vibration].mean};
  for (size_t channel = 0; channel < CHANNEL_COUNT; channel++) {
    const ChannelCalibration& result = calibration[channel];
    double threeSigma = ENDURANCE_THRESHOLD_SIGMA_MULTIPLIER * result.standardDeviation;
    const char* source =
        threeSigma >= margins[channel] ? TEXT_THRESHOLD_FROM_SIGMA : TEXT_THRESHOLD_FROM_MARGIN;
    logLine(TEXT_CALIBRATION_RESULT, CHANNEL_NAMES[channel], result.mean, result.standardDeviation,
            threeSigma, margins[channel], result.threshold, source);
  }

  for (ThresholdDetector& detector : detectors) detector.reset();
  calibrated = true;
  addCheck(CheckResult::Passed, CHECK_CALIBRATION_PASSED, static_cast<unsigned long>(validWindows),
           static_cast<unsigned long>(triedWindows));
  return true;
}

// Normal çalışma: fan normal güçte. Bu sürede alarm çıkmamalıdır.
void stepNormal() {
  startStep(STEP_TITLE_NORMAL);
  startPhaseSummary();

  uint32_t alarmStarts[CHANNEL_COUNT] = {};
  uint32_t aboveWindows[CHANNEL_COUNT] = {};
  RunningStats firstMinute[CHANNEL_COUNT];
  RunningStats lastMinute[CHANNEL_COUNT];
  double highest[CHANNEL_COUNT] = {-INFINITY, -INFINITY};

  WindowResult result;
  for (uint32_t second = 0; second < ENDURANCE_NORMAL_HOLD_SECONDS; second++) {
    WindowEvents events = measureAndRecord(PHASE_NORMAL, ENDURANCE_NORMAL_PWM_PERCENT, result);

    bool inFirstMinute = second < SECONDS_PER_MINUTE;
    bool inLastMinute = second + SECONDS_PER_MINUTE >= ENDURANCE_NORMAL_HOLD_SECONDS;
    for (size_t channel = 0; channel < CHANNEL_COUNT; channel++) {
      bool isCurrent = channel == channelIndex(Channel::Current);
      if (!isCurrent && !result.vibrationValid) continue;
      double value = isCurrent ? result.currentMa : result.vibrationG;
      if (events.event[channel] == DetectorEvent::Start) alarmStarts[channel]++;
      if (value > calibration[channel].threshold) aboveWindows[channel]++;
      if (value > highest[channel]) highest[channel] = value;
      if (inFirstMinute) firstMinute[channel].add(value);
      if (inLastMinute) lastMinute[channel].add(value);
    }
  }
  finishPhaseSummary(PHASE_NORMAL);
  normalTemperature = temperatureMean(phaseLastMinute);
  normalNoise = temperatureNoise();

  size_t current = channelIndex(Channel::Current);
  size_t vibration = channelIndex(Channel::Vibration);
  logLine(TEXT_RESULTS_TITLE);
  logLine(TEXT_NORMAL_EXTREMES, highest[current], calibration[current].threshold,
          calibration[current].threshold - highest[current], highest[vibration],
          calibration[vibration].threshold, calibration[vibration].threshold - highest[vibration]);
  double currentDrift = lastMinute[current].mean() - firstMinute[current].mean();
  double vibrationDrift = lastMinute[vibration].mean() - firstMinute[vibration].mean();
  logLine(TEXT_NORMAL_DRIFT, currentDrift, vibrationDrift);

  for (size_t channel = 0; channel < CHANNEL_COUNT; channel++) {
    if (alarmStarts[channel] == 0) {
      addCheck(CheckResult::Passed, CHECK_FALSE_ALARM_NONE,
               static_cast<unsigned long>(ENDURANCE_NORMAL_HOLD_SECONDS), CHANNEL_NAMES[channel],
               static_cast<unsigned long>(aboveWindows[channel]));
    } else {
      addCheck(CheckResult::Failed, CHECK_FALSE_ALARM_SOME,
               static_cast<unsigned long>(ENDURANCE_NORMAL_HOLD_SECONDS), CHANNEL_NAMES[channel],
               static_cast<unsigned long>(alarmStarts[channel]),
               static_cast<unsigned long>(aboveWindows[channel]));
    }
  }

  // Kayma, en küçük payın yarısından küçükse daha uzun çalışmada da eşiğe ulaşması beklenmez.
  if (fabs(currentDrift) < ENDURANCE_MARGIN_CURRENT_MA / 2.0) {
    addCheck(CheckResult::Passed, CHECK_DRIFT_PASSED, currentDrift, ENDURANCE_MARGIN_CURRENT_MA);
  } else {
    addCheck(CheckResult::Warning, CHECK_DRIFT_WARNING, currentDrift, ENDURANCE_MARGIN_CURRENT_MA);
  }
}

// Gecikme metnini hazırlar: alarm kaç saniyede başladı, fan normale dönünce kaç saniyede bitti.
void formatLatency(char* buffer, size_t size, uint32_t startLatency, uint32_t endLatency) {
  if (startLatency == NO_LATENCY) {
    snprintf(buffer, size, "%s", TEXT_LATENCY_NONE);
  } else if (endLatency == NO_LATENCY) {
    snprintf(buffer, size, TEXT_LATENCY_STARTED_NOT_ENDED, static_cast<unsigned long>(startLatency));
  } else {
    snprintf(buffer, size, TEXT_LATENCY_START_AND_END, static_cast<unsigned long>(startLatency),
             static_cast<unsigned long>(endLatency));
  }
}

// Anomali denemeleri: fan anomali gücüne çıkar, sonra normale döner. Her kanalda alarmın kaç
// saniyede başladığı ve kaç saniyede bittiği kaydedilir.
void stepAnomalies() {
  startStep(STEP_TITLE_ANOMALY);
  startPhaseSummary();

  uint32_t detectedCycles[CHANNEL_COUNT] = {};
  uint32_t clearedCycles[CHANNEL_COUNT] = {};
  uint32_t slowestStart[CHANNEL_COUNT] = {};
  uint32_t slowestEnd[CHANNEL_COUNT] = {};

  WindowResult result;
  for (uint32_t cycle = 1; cycle <= ENDURANCE_ANOMALY_CYCLE_COUNT; cycle++) {
    uint32_t startLatency[CHANNEL_COUNT] = {NO_LATENCY, NO_LATENCY};
    uint32_t endLatency[CHANNEL_COUNT] = {NO_LATENCY, NO_LATENCY};

    // Önceki denemenin alarmı bitmediyse alarm zaten açıktır; bu deneme başlangıçta algılanmış sayılır.
    for (size_t channel = 0; channel < CHANNEL_COUNT; channel++) {
      if (detectors[channel].isAlarmActive()) startLatency[channel] = 0;
    }

    fan(ENDURANCE_ANOMALY_PWM_PERCENT, true);
    logLine(TEXT_CYCLE_HEADER, static_cast<unsigned long>(cycle),
            static_cast<unsigned long>(ENDURANCE_ANOMALY_CYCLE_COUNT), ENDURANCE_ANOMALY_PWM_PERCENT,
            static_cast<unsigned long>(elapsedSeconds));
    for (uint32_t second = 1; second <= ENDURANCE_ANOMALY_SECONDS; second++) {
      WindowEvents events = measureAndRecord(PHASE_ANOMALY, ENDURANCE_ANOMALY_PWM_PERCENT, result);
      for (size_t channel = 0; channel < CHANNEL_COUNT; channel++) {
        if (events.event[channel] == DetectorEvent::Start && startLatency[channel] == NO_LATENCY) {
          startLatency[channel] = second;
        }
      }
    }

    fan(ENDURANCE_NORMAL_PWM_PERCENT, true);
    logLine(TEXT_CYCLE_RECOVERY, static_cast<unsigned long>(cycle),
            static_cast<unsigned long>(ENDURANCE_ANOMALY_CYCLE_COUNT), ENDURANCE_NORMAL_PWM_PERCENT,
            static_cast<unsigned long>(elapsedSeconds));
    for (uint32_t second = 1; second <= ENDURANCE_RECOVERY_SECONDS; second++) {
      WindowEvents events = measureAndRecord(PHASE_RECOVERY, ENDURANCE_NORMAL_PWM_PERCENT, result);
      for (size_t channel = 0; channel < CHANNEL_COUNT; channel++) {
        if (events.event[channel] == DetectorEvent::End && endLatency[channel] == NO_LATENCY) {
          endLatency[channel] = second;
        }
      }
    }

    char latencyText[CHANNEL_COUNT][LATENCY_TEXT_BUFFER_SIZE];
    for (size_t channel = 0; channel < CHANNEL_COUNT; channel++) {
      formatLatency(latencyText[channel], LATENCY_TEXT_BUFFER_SIZE, startLatency[channel],
                    endLatency[channel]);
      if (startLatency[channel] == NO_LATENCY) continue;
      detectedCycles[channel]++;
      if (startLatency[channel] > slowestStart[channel]) slowestStart[channel] = startLatency[channel];
      if (endLatency[channel] != NO_LATENCY) {
        clearedCycles[channel]++;
        if (endLatency[channel] > slowestEnd[channel]) slowestEnd[channel] = endLatency[channel];
      }
    }
    logLine(TEXT_CYCLE_RESULT, static_cast<unsigned long>(cycle),
            latencyText[channelIndex(Channel::Current)], latencyText[channelIndex(Channel::Vibration)]);
  }
  finishPhaseSummary(PHASE_RECOVERY);

  for (size_t channel = 0; channel < CHANNEL_COUNT; channel++) {
    if (detectedCycles[channel] == ENDURANCE_ANOMALY_CYCLE_COUNT) {
      addCheck(CheckResult::Passed, CHECK_DETECTION_ALL, CHANNEL_NAMES[channel],
               static_cast<unsigned long>(ENDURANCE_ANOMALY_CYCLE_COUNT),
               static_cast<unsigned long>(slowestStart[channel]));
    } else {
      addCheck(CheckResult::Failed, CHECK_DETECTION_MISSED, CHANNEL_NAMES[channel],
               static_cast<unsigned long>(ENDURANCE_ANOMALY_CYCLE_COUNT),
               static_cast<unsigned long>(detectedCycles[channel]));
    }
    if (detectedCycles[channel] == 0) continue;
    if (clearedCycles[channel] == detectedCycles[channel]) {
      addCheck(CheckResult::Passed, CHECK_CLEAR_ALL, CHANNEL_NAMES[channel],
               static_cast<unsigned long>(slowestEnd[channel]));
    } else {
      addCheck(CheckResult::Failed, CHECK_CLEAR_MISSED, CHANNEL_NAMES[channel],
               static_cast<unsigned long>(detectedCycles[channel]),
               static_cast<unsigned long>(detectedCycles[channel] - clearedCycles[channel]));
    }
  }
}

void addWindowCheck() {
  if (invalidWindows == 0 && slowWindows == 0) {
    addCheck(CheckResult::Passed, CHECK_WINDOWS_CLEAN, static_cast<unsigned long>(totalWindows),
             static_cast<unsigned long>(totalI2cErrors), static_cast<unsigned long>(slowWindows));
  } else {
    addCheck(CheckResult::Warning, CHECK_WINDOWS_PROBLEM, static_cast<unsigned long>(totalWindows),
             static_cast<unsigned long>(invalidWindows), static_cast<unsigned long>(slowWindows),
             static_cast<unsigned long>(totalI2cErrors));
  }
}

void stopTest() {
  fanStop();
  printCheckSummary();
  logLine(TEXT_TEST_STOPPED);
}

}  // namespace

void runEnduranceTest() {
  checkReportReset();
  currentStepNumber = 0;
  elapsedSeconds = 0;
  calibrated = false;
  totalWindows = 0;
  invalidWindows = 0;
  slowWindows = 0;
  totalI2cErrors = 0;
  for (ThresholdDetector& detector : detectors) detector.reset();
  fanStop();

  uint32_t totalSeconds = ENDURANCE_REST_SECONDS + ENDURANCE_FULL_POWER_SECONDS +
                          ENDURANCE_COOLDOWN_SECONDS + ENDURANCE_WARMUP_SECONDS + ENDURANCE_CALIBRATION_WINDOW_COUNT +
                          ENDURANCE_NORMAL_HOLD_SECONDS +
                          ENDURANCE_ANOMALY_CYCLE_COUNT *
                              (ENDURANCE_ANOMALY_SECONDS + ENDURANCE_RECOVERY_SECONDS);
  // Yukarı yuvarlanır.
  uint32_t totalMinutes = (totalSeconds + SECONDS_PER_MINUTE - 1) / SECONDS_PER_MINUTE;

  logLine(TEXT_SEPARATOR_MAJOR);
  logLine(TEXT_TITLE);
  logLine(TEXT_PLAN_1, static_cast<unsigned long>(ENDURANCE_WARMUP_SECONDS),
          ENDURANCE_NORMAL_PWM_PERCENT, static_cast<unsigned long>(ENDURANCE_CALIBRATION_WINDOW_COUNT),
          static_cast<unsigned long>(ENDURANCE_NORMAL_HOLD_SECONDS), ENDURANCE_NORMAL_PWM_PERCENT,
          static_cast<unsigned long>(ENDURANCE_ANOMALY_CYCLE_COUNT),
          static_cast<unsigned long>(ENDURANCE_ANOMALY_SECONDS), ENDURANCE_ANOMALY_PWM_PERCENT,
          static_cast<unsigned long>(ENDURANCE_RECOVERY_SECONDS), ENDURANCE_NORMAL_PWM_PERCENT);
  logLine(TEXT_PLAN_TEMPERATURE, static_cast<unsigned long>(ENDURANCE_REST_SECONDS),
          ENDURANCE_ANOMALY_PWM_PERCENT, static_cast<unsigned long>(ENDURANCE_FULL_POWER_SECONDS),
          static_cast<unsigned long>(ENDURANCE_COOLDOWN_SECONDS));
  logLine(TEXT_PLAN_2, ENDURANCE_THRESHOLD_SIGMA_MULTIPLIER, ENDURANCE_MARGIN_VIBRATION_RATIO * 100.0,
          ENDURANCE_THRESHOLD_SIGMA_MULTIPLIER, ENDURANCE_MARGIN_CURRENT_MA,
          static_cast<unsigned long>(REQUIRED_CONSECUTIVE_SAMPLES),
          static_cast<unsigned long>(REQUIRED_CONSECUTIVE_SAMPLES));
  logLine(TEXT_PWM_FREQUENCY, static_cast<unsigned long>(FAN_PWM_FREQUENCY_HZ));
  logLine(TEXT_PLAN_3, static_cast<unsigned long>(totalMinutes));
  logLine(TEXT_DATA_FORMAT);
  logLine(TEXT_DATA_FORMAT_TEMPERATURE);

  if (!stepMpu() || !stepPt100() || !stepZero()) {
    stopTest();
    return;
  }
  stepRest();
  stepWarmup();
  if (!stepCalibration()) {
    stopTest();
    return;
  }
  stepNormal();
  stepAnomalies();
  stepFullPower();
  stepCooldown();
  evaluateTemperature();

  addWindowCheck();
  printCheckSummary();
  logLine(TEXT_TEST_END);
}
