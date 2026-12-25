#include "pwm_sampling_test.h"

#include <Arduino.h>
#include <driver/ledc.h>
#include <esp_arduino_version.h>
#include <esp_random.h>
#include <math.h>

#include "config.h"
#include "current_sensor.h"
#include "fan.h"
#include "log.h"
#include "pins.h"
#include "signal_math.h"
#include "texts.h"
#include "timing.h"

namespace {

constexpr size_t LEVEL_COUNT =
    sizeof(PWM_EXPERIMENT_LEVELS_PERCENT) / sizeof(PWM_EXPERIMENT_LEVELS_PERCENT[0]);
// Ürünle aynı işaret düzeltmesi: ACS712'nin IP+ ve IP- uçları ters bağlı.
constexpr int CURRENT_POLARITY = -1;

// fan() ile aynı hesap: yüzde × 255 / 100. analogWrite 8 bit çalışır; pin, sayacın 256 adımlık
// periyodunun ilk "PWM değeri" kadar adımında HIGH kalır. Bu yüzden doluluk = PWM değeri / 256.
constexpr int PWM_MAXIMUM_VALUE = 255;
constexpr double PWM_COUNTS_PER_PERIOD = 256.0;
// Faz taramasının kapsadığı süre: 10 nokta × 100 µs = 1000 µs, yani 1000 Hz'te tam bir PWM periyodu.
constexpr uint32_t PHASE_PERIOD_US = PWM_EXPERIMENT_PHASE_STEP_US * PWM_EXPERIMENT_PHASE_COUNT;
constexpr uint32_t MICROSECONDS_PER_SECOND = 1000000;

// Bir faz taramasının sonucu.
struct PhaseScan {
  double valuesMa[PWM_EXPERIMENT_PHASE_COUNT];
  RunningStats stats;
  // Açık kısım bulunduysa true.
  bool onFound;
  // Açık kısmın ortası (adımın başından µs) ve açık kısımdaki nokta sayısı.
  uint32_t onCenterUs;
  uint32_t onPointCount;
  // Taramanın başladığı an (micros). İki tarama arasındaki süreyi hesaplamak için.
  uint32_t startedUs;
};

// Bir kademenin sonuçları.
struct LevelResult {
  int fanPercent;
  int pwmValue;
  double dutyFraction;
  PhaseScan scanBefore;
  PhaseScan scanAfter;
  RunningStats synchronousMa;
  RunningStats ditheredMa;
  RunningStats freeRunningMa;
  RunningStats onPhaseAverageMa;
  RunningStats onPhaseCurrentMa;
  RunningStats offsetFrequencyMa;
  RunningStats freeRunningAtOffsetFrequencyMa;
};

LevelResult results[LEVEL_COUNT];

// Kademenin zaman çizelgesinin başlangıcı. A, D ve faz taraması her adımı bu andan itibaren
// 2000 µs'nin tam katlarında başlatır. Böylece ölçümler arasında yazdırma ya da başka yöntemler
// ne kadar sürerse sürsün, PWM'e göre faz bir ölçümden ötekine korunur.
uint32_t timebaseStartUs = 0;

// ---- Yardımcı işlevler ----

double toMilliamps(double millivolts) {
  return CURRENT_POLARITY * currentSensorToMilliamps(static_cast<float>(millivolts));
}

void readSamples(RunningStats& millivolts, uint32_t count) {
  for (uint32_t i = 0; i < count; i++) millivolts.add(analogReadMilliVolts(PIN_ACS712_OUT));
}

// Zaman çizelgesinde şimdiden sonraki ilk adımın başlangıcını verir.
uint32_t nextTimebaseTickUs() {
  uint32_t elapsedUs = micros() - timebaseStartUs;
  uint32_t ticksElapsed = elapsedUs / PWM_EXPERIMENT_TICK_US + 1;
  return timebaseStartUs + ticksElapsed * PWM_EXPERIMENT_TICK_US;
}

// PWM zamanlayıcısının bildirdiği gerçek frekans. Çekirdek 2.x'te analogWrite, kanal numarasından
// grubu (kanal / 8) ve zamanlayıcıyı ((kanal / 2) % 4) seçer. 3.x'te bu bilgi alınmaz, 0 döner.
uint32_t reportedPwmFrequencyHz() {
#if ESP_ARDUINO_VERSION_MAJOR < 3
  int8_t channel = analogGetChannel(PIN_FAN_INA);
  if (channel < 0) return 0;
  return ledc_get_freq(static_cast<ledc_mode_t>(channel / 8),
                       static_cast<ledc_timer_t>((channel / 2) % 4));
#else
  return 0;
#endif
}

// ---- Örnekleme yöntemleri ----

// Yöntem A, D, E ve faz taraması: zaman çizelgesinin her adımında, adımın başından offsetUs sonra
// samplesPerTick örnek alınır. offsetUs 0 ve samplesPerTick 2 ise ürünün örnekleme düzeninin aynısıdır.
double measureSynchronousMa(uint32_t ticks, uint32_t offsetUs, uint32_t samplesPerTick) {
  RunningStats millivolts;
  uint32_t tickStartUs = nextTimebaseTickUs();
  for (uint32_t tick = 0; tick < ticks; tick++) {
    waitUntilMicros(tickStartUs + offsetUs);
    readSamples(millivolts, samplesPerTick);
    tickStartUs += PWM_EXPERIMENT_TICK_US;
  }
  return toMilliamps(millivolts.mean());
}

// Yöntem B: A ile aynı, ama her adımda örneklerden önce 0 ile PWM_EXPERIMENT_DITHER_RANGE_US - 1
// arasında rastgele bir süre beklenir. esp_random, ESP32'nin donanım rastgele sayı üretecidir.
double measureDitheredMa(uint32_t ticks, uint32_t samplesPerTick) {
  RunningStats millivolts;
  uint32_t tickStartUs = nextTimebaseTickUs();
  for (uint32_t tick = 0; tick < ticks; tick++) {
    uint32_t offsetUs = esp_random() % PWM_EXPERIMENT_DITHER_RANGE_US;
    waitUntilMicros(tickStartUs + offsetUs);
    readSamples(millivolts, samplesPerTick);
    tickStartUs += PWM_EXPERIMENT_TICK_US;
  }
  return toMilliamps(millivolts.mean());
}

// Yöntem C: durationUs boyunca beklemeden art arda örnek alınır. Kaç örnek alındığı sampleCount'a yazılır.
double measureFreeRunningMa(uint32_t durationUs, uint32_t& sampleCount) {
  RunningStats millivolts;
  uint32_t startUs = micros();
  while (micros() - startUs < durationUs) millivolts.add(analogReadMilliVolts(PIN_ACS712_OUT));
  sampleCount = millivolts.count;
  return toMilliamps(millivolts.mean());
}

// ---- Faz taraması ----

// Açık kısmı bulur. Değeri, en yüksek ile en düşük değerin ortasından büyük olan noktalar "açık"
// sayılır. Tarama tam bir PWM periyodunu kapsadığı için noktalar bir daire gibi düşünülür: son
// noktadan sonra ilk nokta gelir. En uzun ardışık açık nokta dizisinin ortası açık kısmın ortasıdır.
void findOnPhase(PhaseScan& scan) {
  scan.onFound = false;
  scan.onCenterUs = 0;
  scan.onPointCount = 0;
  double spread = scan.stats.maximum - scan.stats.minimum;
  if (spread < PWM_EXPERIMENT_MINIMUM_PHASE_SPREAD_MA) return;

  double middle = (scan.stats.maximum + scan.stats.minimum) / 2.0;
  bool high[PWM_EXPERIMENT_PHASE_COUNT];
  for (uint32_t i = 0; i < PWM_EXPERIMENT_PHASE_COUNT; i++) high[i] = scan.valuesMa[i] > middle;

  uint32_t bestStart = 0;
  uint32_t bestLength = 0;
  for (uint32_t start = 0; start < PWM_EXPERIMENT_PHASE_COUNT; start++) {
    uint32_t previous = (start + PWM_EXPERIMENT_PHASE_COUNT - 1) % PWM_EXPERIMENT_PHASE_COUNT;
    // Yalnız bir dizinin ilk noktasından başlanır: kendisi açık, bir öncekisi kapalı.
    if (!high[start] || high[previous]) continue;
    uint32_t length = 0;
    while (length < PWM_EXPERIMENT_PHASE_COUNT &&
           high[(start + length) % PWM_EXPERIMENT_PHASE_COUNT]) {
      length++;
    }
    if (length > bestLength) {
      bestLength = length;
      bestStart = start;
    }
  }
  if (bestLength == 0) return;

  // Ortanın konumu nokta cinsinden: başlangıç + (uzunluk - 1) / 2. µs'ye çevrilip periyoda katlanır.
  double centerPoints = bestStart + (bestLength - 1) / 2.0;
  uint32_t centerUs =
      static_cast<uint32_t>(lround(centerPoints * PWM_EXPERIMENT_PHASE_STEP_US)) % PHASE_PERIOD_US;
  scan.onFound = true;
  scan.onCenterUs = centerUs;
  scan.onPointCount = bestLength;
}

void runPhaseScan(PhaseScan& scan, const char* header) {
  logLine(header, static_cast<unsigned long>(PWM_EXPERIMENT_PHASE_TICKS));
  scan.stats.reset();
  scan.startedUs = micros();
  for (uint32_t phase = 0; phase < PWM_EXPERIMENT_PHASE_COUNT; phase++) {
    uint32_t offsetUs = phase * PWM_EXPERIMENT_PHASE_STEP_US;
    scan.valuesMa[phase] = measureSynchronousMa(PWM_EXPERIMENT_PHASE_TICKS, offsetUs, 1);
    scan.stats.add(scan.valuesMa[phase]);
  }
  findOnPhase(scan);

  // Değerler, açık kısım bulunduktan sonra işaretlenerek yazdırılır.
  double middle = (scan.stats.maximum + scan.stats.minimum) / 2.0;
  for (uint32_t phase = 0; phase < PWM_EXPERIMENT_PHASE_COUNT; phase++) {
    bool markHigh = scan.onFound && scan.valuesMa[phase] > middle;
    logLine(TEXT_PHASE_ROW, static_cast<unsigned long>(phase * PWM_EXPERIMENT_PHASE_STEP_US),
            scan.valuesMa[phase], markHigh ? TEXT_PHASE_MARK_HIGH : TEXT_PHASE_MARK_LOW);
  }
  logLine(TEXT_PHASE_SUMMARY, scan.stats.minimum, scan.stats.maximum,
          scan.stats.maximum - scan.stats.minimum, scan.stats.mean());
}

// Yöntem D: açık kısım bulunduysa örnek her adımda açık kısmın ortasında alınır ve ortalama,
// açık kısım akımı × doluluk olarak hesaplanır. Bulunamadıysa (fan kapalı ya da %100) örnek adımın
// başında alınır ve doğrudan ortalama kullanılır. onCurrentMa'ya açık kısım akımı yazılır.
double measureOnPhaseMa(const LevelResult& level, double& onCurrentMa) {
  uint32_t offsetUs = level.scanBefore.onFound ? level.scanBefore.onCenterUs : 0;
  onCurrentMa = measureSynchronousMa(PWM_EXPERIMENT_TICKS, offsetUs, 1);
  if (!level.scanBefore.onFound) return onCurrentMa;
  return onCurrentMa * level.dutyFraction;
}

// ---- Kademe ----

void setFanLevel(int percent, int previousPercent) {
  if (percent == 0) {
    fanStop();
  } else if (previousPercent == 0) {
    // Fan duruştan kalkıyorsa yumuşak kalkış: kalkış akımı düşük kalır, besleme çökmez.
    fanSoftStart(percent, true);
  } else {
    fan(percent, true);
  }
}

void logMethodSummary(const char* name, const RunningStats& stats) {
  logLine(TEXT_METHOD_SUMMARY, name, stats.mean(), stats.standardDeviation());
}

// 1. blok, varsayılan frekansta: faz taraması, A-B-C-D tekrarları, ikinci faz taraması.
void measureDefaultFrequencyBlock(LevelResult& result) {
  // fanBegin, fanı ürünün frekansıyla (FAN_PWM_FREQUENCY_HZ) başlatır. Bu blok çekirdeğin
  // varsayılanı olan 1000 Hz'i sınadığı için frekans burada açıkça ayarlanır.
  fanSetPwmFrequency(PWM_EXPERIMENT_DEFAULT_FREQUENCY_HZ);
  if (result.fanPercent > 0) fan(result.fanPercent, true);
  logLine(TEXT_BLOCK_DEFAULT, static_cast<unsigned long>(PWM_EXPERIMENT_DEFAULT_FREQUENCY_HZ),
          static_cast<unsigned long>(reportedPwmFrequencyHz()));
  delay(PWM_EXPERIMENT_FREQUENCY_SETTLE_MS);

  // Zaman çizelgesi burada bir kez kurulur. Bu bloğun sonuna kadar PWM yeniden ayarlanmaz;
  // analogWrite her çağrıda zamanlayıcıyı yeniden ayarladığı için faz o an değişebilir.
  timebaseStartUs = micros();

  // D yöntemi açık kısmın yerini bu taramadan alır; bu yüzden tarama tekrarlardan önce yapılır.
  runPhaseScan(result.scanBefore, TEXT_PHASE_HEADER_BEFORE);
  if (result.scanBefore.onFound) {
    double expectedOnUs = result.dutyFraction * PHASE_PERIOD_US;
    logLine(TEXT_ON_CENTER, static_cast<unsigned long>(result.scanBefore.onPointCount),
            static_cast<unsigned long>(result.scanBefore.onPointCount * PWM_EXPERIMENT_PHASE_STEP_US),
            expectedOnUs, static_cast<unsigned long>(result.scanBefore.onCenterUs),
            static_cast<unsigned long>(result.scanBefore.onCenterUs));
  } else {
    logLine(TEXT_ON_NONE, result.scanBefore.stats.maximum - result.scanBefore.stats.minimum,
            static_cast<double>(PWM_EXPERIMENT_MINIMUM_PHASE_SPREAD_MA));
  }

  for (uint32_t repetition = 1; repetition <= PWM_EXPERIMENT_REPETITIONS; repetition++) {
    double synchronous =
        measureSynchronousMa(PWM_EXPERIMENT_TICKS, 0, PWM_EXPERIMENT_SAMPLES_PER_TICK);
    double dithered = measureDitheredMa(PWM_EXPERIMENT_TICKS, PWM_EXPERIMENT_SAMPLES_PER_TICK);
    uint32_t freeCount = 0;
    double freeRunning = measureFreeRunningMa(PWM_EXPERIMENT_FREE_RUN_US, freeCount);
    double onCurrent = 0.0;
    double onPhaseAverage = measureOnPhaseMa(result, onCurrent);

    result.synchronousMa.add(synchronous);
    result.ditheredMa.add(dithered);
    result.freeRunningMa.add(freeRunning);
    result.onPhaseAverageMa.add(onPhaseAverage);
    result.onPhaseCurrentMa.add(onCurrent);
    logLine(TEXT_REPETITION, static_cast<unsigned long>(repetition), synchronous, dithered,
            freeRunning, onPhaseAverage, onCurrent, static_cast<unsigned long>(freeCount));
  }

  logMethodSummary(METHOD_NAME_A, result.synchronousMa);
  logMethodSummary(METHOD_NAME_B, result.ditheredMa);
  logMethodSummary(METHOD_NAME_C, result.freeRunningMa);
  logMethodSummary(METHOD_NAME_D, result.onPhaseAverageMa);
  double reference = result.freeRunningMa.mean();
  logLine(TEXT_DIFFERENCES, result.synchronousMa.mean() - reference,
          result.ditheredMa.mean() - reference, result.onPhaseAverageMa.mean() - reference);

  // D'nin dayandığı varsayım: PWM ile örnekleme saati arasında faz kaymıyor. Aynı zaman
  // çizelgesinde yapılan ikinci tarama bunu sınar.
  runPhaseScan(result.scanAfter, TEXT_PHASE_HEADER_AFTER);
  if (result.scanBefore.onFound && result.scanAfter.onFound) {
    long shiftUs = static_cast<long>(result.scanAfter.onCenterUs) -
                   static_cast<long>(result.scanBefore.onCenterUs);
    // Fark periyoda katlanır: -500 ile +500 µs arasında gösterilir.
    if (shiftUs > static_cast<long>(PHASE_PERIOD_US / 2)) shiftUs -= PHASE_PERIOD_US;
    if (shiftUs < -static_cast<long>(PHASE_PERIOD_US / 2)) shiftUs += PHASE_PERIOD_US;
    uint32_t secondsBetween =
        (result.scanAfter.startedUs - result.scanBefore.startedUs) / MICROSECONDS_PER_SECOND;
    logLine(TEXT_PHASE_DRIFT, static_cast<unsigned long>(result.scanBefore.onCenterUs),
            static_cast<unsigned long>(result.scanAfter.onCenterUs), shiftUs,
            static_cast<unsigned long>(secondsBetween));
  } else if (result.scanBefore.onFound || result.scanAfter.onFound) {
    logLine(TEXT_PHASE_DRIFT_UNKNOWN);
  }
}

// 2. blok, uyumsuz frekansta: E tekrarları ve aynı frekansta C referansı.
void measureOffsetFrequencyBlock(LevelResult& result) {
  fanSetPwmFrequency(PWM_EXPERIMENT_E_FREQUENCY_HZ);
  // Frekans değişince fanın gücü aynı kalsın diye PWM değeri yeniden yazılır.
  if (result.fanPercent > 0) fan(result.fanPercent, true);
  logLine(TEXT_BLOCK_E, static_cast<unsigned long>(PWM_EXPERIMENT_E_FREQUENCY_HZ),
          static_cast<unsigned long>(reportedPwmFrequencyHz()),
          static_cast<unsigned long>(PWM_EXPERIMENT_FREQUENCY_SETTLE_MS));
  delay(PWM_EXPERIMENT_FREQUENCY_SETTLE_MS);
  timebaseStartUs = micros();

  for (uint32_t repetition = 1; repetition <= PWM_EXPERIMENT_REPETITIONS; repetition++) {
    double offsetFrequency =
        measureSynchronousMa(PWM_EXPERIMENT_TICKS, 0, PWM_EXPERIMENT_SAMPLES_PER_TICK);
    uint32_t freeCount = 0;
    double freeRunning = measureFreeRunningMa(PWM_EXPERIMENT_FREE_RUN_US, freeCount);
    result.offsetFrequencyMa.add(offsetFrequency);
    result.freeRunningAtOffsetFrequencyMa.add(freeRunning);
    logLine(TEXT_REPETITION_E, static_cast<unsigned long>(repetition), offsetFrequency,
            static_cast<unsigned long>(PWM_EXPERIMENT_E_FREQUENCY_HZ), freeRunning);
  }

  logMethodSummary(METHOD_NAME_E, result.offsetFrequencyMa);
  logMethodSummary(METHOD_NAME_C_E, result.freeRunningAtOffsetFrequencyMa);
  logLine(TEXT_DIFFERENCE_E,
          result.offsetFrequencyMa.mean() - result.freeRunningAtOffsetFrequencyMa.mean(),
          result.freeRunningAtOffsetFrequencyMa.mean() - result.freeRunningMa.mean());
}

void measureLevel(LevelResult& result) {
  logLine(TEXT_SEPARATOR_MINOR);
  logLine(TEXT_LEVEL_HEADER, result.fanPercent, result.pwmValue, result.dutyFraction);
  logLine(TEXT_WAIT_SETTLE, static_cast<unsigned long>(PWM_EXPERIMENT_SETTLE_MS));
  delay(PWM_EXPERIMENT_SETTLE_MS);

  measureDefaultFrequencyBlock(result);
  measureOffsetFrequencyBlock(result);
}

// ---- Sonuç ----

// Bir yöntemin, aynı bloktaki referansla uyuşup uyuşmadığını yazdırır.
void logMethodVerdict(const char* label, int fanPercent, const RunningStats& method,
                      const RunningStats& reference) {
  double difference = method.mean() - reference.mean();
  const char* format = fabs(difference) <= PWM_EXPERIMENT_AGREE_DIFFERENCE_MA
                           ? TEXT_VERDICT_METHOD_AGREES
                           : TEXT_VERDICT_METHOD_DIFFERS;
  logLine(format, label, fanPercent, difference,
          static_cast<double>(PWM_EXPERIMENT_AGREE_DIFFERENCE_MA), method.standardDeviation());
}

void printResults() {
  logLine(TEXT_RESULT_TITLE);
  logLine(TEXT_RESULT_COLUMNS);
  const LevelResult* evaluated = nullptr;
  for (const LevelResult& result : results) {
    double reference = result.freeRunningMa.mean();
    double referenceAtE = result.freeRunningAtOffsetFrequencyMa.mean();
    logLine(TEXT_RESULT_LEVEL, result.fanPercent, reference,
            result.synchronousMa.mean(), result.synchronousMa.mean() - reference,
            result.synchronousMa.standardDeviation(),
            result.ditheredMa.mean(), result.ditheredMa.mean() - reference,
            result.ditheredMa.standardDeviation(),
            result.onPhaseAverageMa.mean(), result.onPhaseAverageMa.mean() - reference,
            result.onPhaseAverageMa.standardDeviation(),
            result.offsetFrequencyMa.mean(), result.offsetFrequencyMa.mean() - referenceAtE,
            result.offsetFrequencyMa.standardDeviation());
    if (result.fanPercent == PWM_EXPERIMENT_EVALUATION_LEVEL_PERCENT) evaluated = &result;
  }
  if (evaluated == nullptr) return;

  // A: aynı zaman çizelgesinde bütün tekrarlar aynı faza kilitlendiği için ortalamanın
  // referanstan sapması faz kilidini gösterir.
  double synchronousDifference = evaluated->synchronousMa.mean() - evaluated->freeRunningMa.mean();
  if (fabs(synchronousDifference) >= PWM_EXPERIMENT_CONFIRM_DIFFERENCE_MA) {
    logLine(TEXT_VERDICT_A_CONFIRMED, evaluated->fanPercent, synchronousDifference,
            static_cast<double>(PWM_EXPERIMENT_CONFIRM_DIFFERENCE_MA));
  } else {
    logLine(TEXT_VERDICT_A_NOT_CONFIRMED, evaluated->fanPercent, synchronousDifference,
            static_cast<double>(PWM_EXPERIMENT_CONFIRM_DIFFERENCE_MA));
  }

  logMethodVerdict(METHOD_LABEL_B, evaluated->fanPercent, evaluated->ditheredMa,
                   evaluated->freeRunningMa);
  logMethodVerdict(METHOD_LABEL_D, evaluated->fanPercent, evaluated->onPhaseAverageMa,
                   evaluated->freeRunningMa);
  logMethodVerdict(METHOD_LABEL_E, evaluated->fanPercent, evaluated->offsetFrequencyMa,
                   evaluated->freeRunningAtOffsetFrequencyMa);
}

}  // namespace

void runPwmSamplingExperiment() {
  fanStop();
  logLine(TEXT_SEPARATOR_MAJOR);
  logLine(TEXT_TITLE);
  logLine(TEXT_PURPOSE);
  logLine(TEXT_METHODS_1, static_cast<unsigned long>(PWM_EXPERIMENT_TICK_US),
          static_cast<unsigned long>(PWM_EXPERIMENT_SAMPLES_PER_TICK),
          static_cast<unsigned long>(PWM_EXPERIMENT_TICKS));
  logLine(TEXT_METHODS_2, static_cast<unsigned long>(PWM_EXPERIMENT_DITHER_RANGE_US - 1));
  logLine(TEXT_METHODS_3, static_cast<unsigned long>(PWM_EXPERIMENT_FREE_RUN_US));
  logLine(TEXT_METHODS_4);
  logLine(TEXT_METHODS_5, static_cast<unsigned long>(PWM_EXPERIMENT_E_FREQUENCY_HZ));
  logLine(TEXT_TIMEBASE);
  logLine(TEXT_PWM_INFO, static_cast<unsigned long>(PWM_EXPERIMENT_DEFAULT_FREQUENCY_HZ),
          static_cast<unsigned long>(PWM_EXPERIMENT_E_FREQUENCY_HZ));
  logLine(TEXT_PLAN);

  // Sıfır noktası fan dururken ölçülür.
  delay(FAN_STOP_WAIT_MS);
  RunningStats zero;
  currentSensorMeasureMillivolts(zero, AVERAGE_SAMPLE_COUNT, AVERAGE_SAMPLE_INTERVAL_US);
  currentSensorSetZeroMillivolts(static_cast<float>(zero.mean()));
  logLine(TEXT_ZERO, static_cast<unsigned long>(FAN_STOP_WAIT_MS), zero.mean());
  if (zero.mean() < ACS712_ZERO_MINIMUM_MILLIVOLTS || zero.mean() > ACS712_ZERO_MAXIMUM_MILLIVOLTS) {
    logLine(TEXT_ZERO_OUT_OF_RANGE, static_cast<double>(ACS712_ZERO_MINIMUM_MILLIVOLTS),
            static_cast<double>(ACS712_ZERO_MAXIMUM_MILLIVOLTS));
    return;
  }

  int previousPercent = 0;
  for (size_t i = 0; i < LEVEL_COUNT; i++) {
    LevelResult& result = results[i];
    result.fanPercent = PWM_EXPERIMENT_LEVELS_PERCENT[i];
    result.pwmValue = constrain(result.fanPercent, 0, 100) * PWM_MAXIMUM_VALUE / 100;
    result.dutyFraction = result.pwmValue / PWM_COUNTS_PER_PERIOD;
    setFanLevel(result.fanPercent, previousPercent);
    previousPercent = result.fanPercent;
    measureLevel(result);
  }
  // Fan, ürünün frekansına döndürülerek durdurulur.
  fanStop();
  fanSetPwmFrequency(FAN_PWM_FREQUENCY_HZ);
  fanStop();

  printResults();
  logLine(TEXT_EXPERIMENT_END, static_cast<unsigned long>(FAN_PWM_FREQUENCY_HZ));
}
