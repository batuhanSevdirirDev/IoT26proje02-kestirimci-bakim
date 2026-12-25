#include "mpu_validation_test.h"

#include <Arduino.h>
#include <esp_arduino_version.h>
#include <math.h>

#include "check_report.h"
#include "config.h"
#include "i2c_util.h"
#include "log.h"
#include "mpu6050_raw.h"
#include "pins.h"
#include "texts.h"
#include "vibration.h"

namespace {

constexpr uint32_t STEP_COUNT = 6;
constexpr size_t MAX_SCAN_RESULTS = 16;
// AD0 ucu 3,3 V'tayken MPU-6050'nin adresi.
constexpr uint8_t MPU6050_ALTERNATE_ADDRESS = 0x69;
constexpr uint32_t MILLISECONDS_PER_SECOND = 1000;

// ---- Ayar register'ları ----

struct RegisterSetting {
  const char* name;
  uint8_t address;
  uint8_t value;
};

// mpuConfigure'ın iki çip ailesinde de yazdığı değerler. Geri okuma bunlarla karşılaştırılır.
constexpr RegisterSetting COMMON_SETTINGS[] = {
    {REGISTER_NAME_PWR_MGMT_1, MPU6050_REGISTER_PWR_MGMT_1, MPU6050_PWR_MGMT_1_AWAKE},
    {REGISTER_NAME_ACCEL_CONFIG, MPU6050_REGISTER_ACCEL_CONFIG, MPU6050_ACCEL_CONFIG_4G},
    {REGISTER_NAME_CONFIG, MPU6050_REGISTER_CONFIG, MPU6050_CONFIG_DLPF_184HZ},
};
// mpuConfigure'ın yalnız MPU-6500 ailesinde yazdığı ivme filtresi ayarı.
constexpr RegisterSetting MPU6500_ACCEL_FILTER_SETTING = {
    REGISTER_NAME_ACCEL_CONFIG_2, MPU6500_REGISTER_ACCEL_CONFIG_2, MPU6500_ACCEL_CONFIG_2_DLPF_184HZ};

// ---- Test boyunca tutulan değerler ----

uint32_t currentStepNumber = 0;

// Kart dururken ölçülen titreşim (g). Vurma testinde karşılaştırma için kullanılır.
double restVibrationG = NAN;

// Ölçümler sırayla yapıldığı için tek bir değişken yeterlidir.
VibrationMeasurement measurement;

// ---- Yardımcı işlevler ----

void startStep(const char* title, const char* action) {
  currentStepNumber++;
  logLine(TEXT_SEPARATOR_MINOR);
  logLine(TEXT_STEP_HEADER, static_cast<unsigned long>(currentStepNumber),
          static_cast<unsigned long>(STEP_COUNT), title);
  if (action != nullptr) logLine(TEXT_STEP_ACTION, action);
}

// seconds saniyeden geriye sayar; her saniye bir satır yazar.
void countDown(uint32_t seconds) {
  for (uint32_t secondsLeft = seconds; secondsLeft > 0; secondsLeft--) {
    logLine(TEXT_COUNTDOWN, static_cast<unsigned long>(secondsLeft));
    delay(MILLISECONDS_PER_SECOND);
  }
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

void printVibrationDetails(const VibrationMeasurement& source, uint32_t expectedDurationUs) {
  logLine(TEXT_VIBRATION_TIMING, static_cast<unsigned long>(source.sampleCount),
          static_cast<unsigned long>(source.errorCount),
          static_cast<unsigned long>(source.recoveryCount),
          static_cast<unsigned long>(source.durationUs),
          static_cast<unsigned long>(expectedDurationUs),
          static_cast<unsigned long>(source.longestGapUs));
  logLine(TEXT_VIBRATION_AXES, source.x.mean(), source.x.standardDeviation(), source.y.mean(),
          source.y.standardDeviation(), source.z.mean(), source.z.standardDeviation());
  logLine(TEXT_VIBRATION_RESULT, source.magnitude.mean(), source.magnitude.minimum,
          source.magnitude.maximum, source.rmsG);
}

// Bir register'ı okur, yazılan değerle birlikte yazdırır. Okunan değer yazılanla aynıysa true döner.
bool readBackAndPrint(const RegisterSetting& setting) {
  uint8_t readValue = 0;
  if (!mpuReadRegisters(setting.address, &readValue, 1)) {
    logLine(TEXT_REGISTER_READBACK_FAILED, setting.name, static_cast<unsigned>(setting.address),
            static_cast<unsigned>(setting.value));
    return false;
  }
  logLine(TEXT_REGISTER_READBACK, setting.name, static_cast<unsigned>(setting.address),
          static_cast<unsigned>(setting.value), static_cast<unsigned>(readValue));
  return readValue == setting.value;
}

// ---- I2C taraması ----

// Bir I2C taramasının sonucu.
struct ScanResult {
  size_t foundCount;
  bool mpuFound;
  bool alternateAddressFound;
};

// I2C hattını bir kez tarar. printDevices true ise bulunan her cihazı adıyla yazdırır.
ScanResult scanBus(bool printDevices) {
  uint8_t foundAddresses[MAX_SCAN_RESULTS];
  ScanResult result = {};
  result.foundCount = i2cScan(foundAddresses, MAX_SCAN_RESULTS);

  for (size_t i = 0; i < result.foundCount; i++) {
    uint8_t address = foundAddresses[i];
    if (address == MPU6050_I2C_ADDRESS) result.mpuFound = true;
    if (address == MPU6050_ALTERNATE_ADDRESS) result.alternateAddressFound = true;
    if (!printDevices) continue;
    const char* name = i2cKnownDeviceName(address);
    if (name != nullptr) {
      logLine(TEXT_SCAN_FOUND_KNOWN, static_cast<unsigned>(address), name);
    } else {
      logLine(TEXT_SCAN_FOUND_UNKNOWN, static_cast<unsigned>(address));
    }
  }
  return result;
}

const char* levelName(bool high) {
  return high ? LEVEL_HIGH : LEVEL_LOW;
}

// Hat seviyelerinin ne anlama geldiğini yazdırır.
void printLineLevelMeaning(const I2cLineLevels& levels) {
  if (levels.sdaHigh && levels.sclHigh) {
    logLine(TEXT_LINES_BOTH_HIGH);
  } else if (!levels.sdaHigh && !levels.sclHigh) {
    logLine(TEXT_LINES_BOTH_LOW);
  } else if (!levels.sdaHigh) {
    logLine(TEXT_LINE_SDA_LOW);
  } else {
    logLine(TEXT_LINE_SCL_LOW);
  }
}

// Pinler ters çevrilmiş olarak bir kez tarar ve sonucu yazdırır.
void printSwappedPinScan() {
  logLine(TEXT_SWAPPED_SCAN_START);
  uint8_t foundAddresses[MAX_SCAN_RESULTS];
  size_t foundCount = i2cScanWithSwappedPins(foundAddresses, MAX_SCAN_RESULTS);
  if (foundCount > 0) {
    logLine(TEXT_SWAPPED_SCAN_FOUND, static_cast<unsigned>(foundCount));
  } else {
    logLine(TEXT_SWAPPED_SCAN_NOTHING);
  }
}

// MPU-6050'nin neden bulunamadığına dair ipucunu yazdırır.
void printScanProblem(const ScanResult& result) {
  if (result.alternateAddressFound) {
    logLine(TEXT_SCAN_PROBLEM_WRONG_ADDRESS);
  } else if (result.foundCount == 0) {
    logLine(TEXT_SCAN_PROBLEM_NOTHING);
  } else {
    logLine(TEXT_SCAN_PROBLEM_MISSING, static_cast<unsigned>(MPU6050_I2C_ADDRESS));
  }
}

// ---- Adımlar ----

// 1. adım: I2C taraması.
// Taramadan önce SDA ve SCL hatlarının seviyesi okunur. Böylece modülün dirençlerinin ESP32'ye
// ulaşıp ulaşmadığı, yani hatların modüle kadar bağlı olup olmadığı görülür.
// MPU-6050 ilk taramada 0x68 adresinde bulunursa adım hemen geçer.
// Bulunamazsa hat seviyelerinin anlamı yazılır. İki hat da HIGH ve hatta hiç cihaz yoksa
// kabloların ters takılıp takılmadığını görmek için pinler ters çevrilerek bir kez daha taranır.
// Sonra test durmaz: tarama MPU_CONTINUOUS_SCAN_INTERVAL_MS aralıkla tekrarlanır ve her
// taramanın sonucu hat seviyeleriyle birlikte yazdırılır. Kullanıcı modülü bastırıp oynatarak
// temasın ne zaman kurulup ne zaman koptuğunu ekranda görebilir. Cihaz art arda
// MPU_CONTINUOUS_SCAN_REQUIRED_HITS taramada bulununca test devam eder. Cihaz hiç bulunmazsa
// tarama RST'ye basılana kadar sürer.
void stepScan() {
  startStep(STEP_TITLE_SCAN, nullptr);

  I2cLineLevels firstLevels = i2cReadLineLevelsWithPullDown();
  logLine(TEXT_LINE_LEVELS, levelName(firstLevels.sdaHigh), levelName(firstLevels.sclHigh));
  logLine(TEXT_LINE_LEVELS_METHOD);

  ScanResult firstScan = scanBus(true);
  logLine(TEXT_SCAN_COUNT, static_cast<unsigned>(firstScan.foundCount));
  if (firstScan.mpuFound) {
    addCheck(CheckResult::Passed, CHECK_SCAN_PASSED, static_cast<unsigned>(MPU6050_I2C_ADDRESS));
    return;
  }

  printScanProblem(firstScan);
  printLineLevelMeaning(firstLevels);
  if (firstLevels.sdaHigh && firstLevels.sclHigh && firstScan.foundCount == 0) {
    printSwappedPinScan();
  }

  logLine(TEXT_CONTINUOUS_SCAN_START, static_cast<unsigned long>(MPU_CONTINUOUS_SCAN_INTERVAL_MS),
          static_cast<unsigned long>(MPU_CONTINUOUS_SCAN_REQUIRED_HITS));

  // AD0 uyarısı her taramada tekrar yazılmasın diye bir kez yazıldığı tutulur.
  bool alternateAddressReported = firstScan.alternateAddressFound;
  uint32_t scanNumber = 1;
  uint32_t consecutiveHits = 0;

  while (consecutiveHits < MPU_CONTINUOUS_SCAN_REQUIRED_HITS) {
    delay(MPU_CONTINUOUS_SCAN_INTERVAL_MS);
    scanNumber++;
    I2cLineLevels levels = i2cReadLineLevelsWithPullDown();
    ScanResult scan = scanBus(false);

    if (scan.mpuFound) {
      consecutiveHits++;
      logLine(TEXT_CONTINUOUS_SCAN_FOUND, static_cast<unsigned long>(scanNumber),
              static_cast<unsigned long>(consecutiveHits),
              static_cast<unsigned long>(MPU_CONTINUOUS_SCAN_REQUIRED_HITS),
              levelName(levels.sdaHigh), levelName(levels.sclHigh));
    } else {
      consecutiveHits = 0;
      logLine(TEXT_CONTINUOUS_SCAN_MISSING, static_cast<unsigned long>(scanNumber),
              static_cast<unsigned>(scan.foundCount), levelName(levels.sdaHigh),
              levelName(levels.sclHigh));
      if (scan.alternateAddressFound && !alternateAddressReported) {
        logLine(TEXT_SCAN_PROBLEM_WRONG_ADDRESS);
        alternateAddressReported = true;
      }
    }
  }

  addCheck(CheckResult::Warning, CHECK_SCAN_FOUND_LATE, static_cast<unsigned>(MPU6050_I2C_ADDRESS),
           static_cast<unsigned long>(scanNumber));
}

// 2. adım: WHO_AM_I. Register okunabilirse true döner.
// MPU-6050 ve MPU-6500 ailesi geçer; bilinmeyen değer yalnız uyarıdır.
bool stepIdentity() {
  startStep(STEP_TITLE_IDENTITY, nullptr);

  uint8_t identity = 0;
  if (!mpuReadRegisters(MPU6050_REGISTER_WHO_AM_I, &identity, 1)) {
    addCheck(CheckResult::Failed, CHECK_IDENTITY_READ_FAILED);
    return false;
  }
  MpuModel model = mpuModelFromIdentity(identity);
  logLine(TEXT_IDENTITY_VALUE, static_cast<unsigned>(identity), modelName(model));

  switch (model) {
    case MpuModel::Mpu6050:
      addCheck(CheckResult::Passed, CHECK_IDENTITY_MPU6050, static_cast<unsigned>(identity));
      break;
    case MpuModel::Mpu6500Family:
      addCheck(CheckResult::Passed, CHECK_IDENTITY_MPU6500, static_cast<unsigned>(identity));
      break;
    default:
      addCheck(CheckResult::Warning, CHECK_IDENTITY_UNKNOWN, static_cast<unsigned>(identity));
      break;
  }
  return true;
}

// 3. adım: ayarları yazar ve her register'ı geri okuyup yazılan değerle karşılaştırır.
// mpuConfigure kimliği yeniden okur ve çip ailesine göre ivme filtresini yazar.
void stepConfigure() {
  startStep(STEP_TITLE_CONFIGURE, nullptr);

  uint8_t powerBefore = 0;
  if (mpuReadRegisters(MPU6050_REGISTER_PWR_MGMT_1, &powerBefore, 1)) {
    logLine(TEXT_POWER_BEFORE, static_cast<unsigned>(powerBefore));
  } else {
    logLine(TEXT_POWER_BEFORE_FAILED);
  }

  bool allMatch = mpuConfigure();
  for (const RegisterSetting& setting : COMMON_SETTINGS) {
    if (!readBackAndPrint(setting)) allMatch = false;
  }
  if (mpuDetectedModel() == MpuModel::Mpu6500Family) {
    if (!readBackAndPrint(MPU6500_ACCEL_FILTER_SETTING)) allMatch = false;
    logLine(TEXT_FILTER_MPU6500);
  } else {
    logLine(TEXT_FILTER_MPU6050);
  }

  if (allMatch) {
    addCheck(CheckResult::Passed, CHECK_CONFIGURE_PASSED);
  } else {
    addCheck(CheckResult::Failed, CHECK_CONFIGURE_FAILED);
  }
}

// 4. adım: ham örnekleri yazdırır, ivmenin değiştiğini ve sıcaklığın makul olduğunu denetler.
void stepRawSamples() {
  startStep(STEP_TITLE_RAW, nullptr);
  logLine(TEXT_RAW_HEADER, static_cast<unsigned long>(MPU_RAW_SAMPLE_COUNT),
          static_cast<unsigned long>(MPU_RAW_SAMPLE_INTERVAL_MS));
  logLine(TEXT_RAW_COLUMNS);

  RunningStats accelX, accelY, accelZ, temperature, gyroX, gyroY, gyroZ;
  MpuFullSample firstSample = {};
  bool haveFirstSample = false;
  bool allAccelSame = true;
  uint32_t failedReads = 0;

  for (uint32_t i = 0; i < MPU_RAW_SAMPLE_COUNT; i++) {
    MpuFullSample sample;
    if (mpuReadFull(sample)) {
      logLine(TEXT_RAW_ROW, static_cast<unsigned long>(i), sample.accelX, sample.accelY,
              sample.accelZ, sample.temperature, sample.gyroX, sample.gyroY, sample.gyroZ);
      if (!haveFirstSample) {
        firstSample = sample;
        haveFirstSample = true;
      } else if (sample.accelX != firstSample.accelX || sample.accelY != firstSample.accelY ||
                 sample.accelZ != firstSample.accelZ) {
        allAccelSame = false;
      }
      accelX.add(mpuAccelToG(sample.accelX));
      accelY.add(mpuAccelToG(sample.accelY));
      accelZ.add(mpuAccelToG(sample.accelZ));
      temperature.add(mpuTemperatureToCelsius(sample.temperature));
      gyroX.add(mpuGyroToDegreesPerSecond(sample.gyroX));
      gyroY.add(mpuGyroToDegreesPerSecond(sample.gyroY));
      gyroZ.add(mpuGyroToDegreesPerSecond(sample.gyroZ));
    } else {
      failedReads++;
      logLine(TEXT_RAW_ROW_FAILED, static_cast<unsigned long>(i));
    }
    delay(MPU_RAW_SAMPLE_INTERVAL_MS);
  }

  const char* temperatureFormula = mpuDetectedModel() == MpuModel::Mpu6500Family
                                       ? TEXT_TEMPERATURE_FORMULA_MPU6500
                                       : TEXT_TEMPERATURE_FORMULA_MPU6050;
  logLine(TEXT_RAW_UNITS, temperatureFormula);

  if (!haveFirstSample) {
    addCheck(CheckResult::Failed, CHECK_RAW_READ_FAILED);
    return;
  }

  double magnitude = sqrt(accelX.mean() * accelX.mean() + accelY.mean() * accelY.mean() +
                          accelZ.mean() * accelZ.mean());
  logLine(TEXT_RAW_AVERAGE_ACCEL, accelX.mean(), accelY.mean(), accelZ.mean(), magnitude);
  logLine(TEXT_RAW_AVERAGE_OTHER, temperature.mean(), gyroX.mean(), gyroY.mean(), gyroZ.mean());
  logLine(TEXT_RAW_GYRO_NOTE);

  // Çip ölçüm yapıyorsa gürültü yüzünden ham değerler her örnekte biraz değişir.
  // Bütün örnekler birebir aynıysa çip yeni ölçüm üretmiyordur.
  if (accelX.count > 1 && allAccelSame) {
    addCheck(CheckResult::Failed, CHECK_RAW_STUCK, static_cast<unsigned long>(accelX.count));
  } else {
    addCheck(CheckResult::Passed, CHECK_RAW_CHANGING, static_cast<unsigned long>(failedReads));
  }

  double celsius = temperature.mean();
  if (celsius >= MPU_TEMPERATURE_MINIMUM_C && celsius <= MPU_TEMPERATURE_MAXIMUM_C) {
    addCheck(CheckResult::Passed, CHECK_TEMPERATURE_PASSED, celsius, MPU_TEMPERATURE_MINIMUM_C,
             MPU_TEMPERATURE_MAXIMUM_C);
  } else {
    addCheck(CheckResult::Warning, CHECK_TEMPERATURE_WARNING, celsius, MPU_TEMPERATURE_MINIMUM_C,
             MPU_TEMPERATURE_MAXIMUM_C);
  }
}

// 5. adım: kart dururken 1 saniyelik 500 Hz ölçüm. Kartın konumu önemli değildir.
// Kullanıcıya kartı bırakması için geri sayım verilir, sonra ölçülür.
void stepRest() {
  startStep(STEP_TITLE_REST, STEP_ACTION_REST);
  countDown(MPU_REST_COUNTDOWN_SECONDS);

  measureVibration(measurement, VIBRATION_SAMPLE_COUNT, VIBRATION_SAMPLE_INTERVAL_US);
  // İlk örnek 0. µs'de, son örnek (N-1) aralık sonra alınır.
  uint32_t expectedDurationUs = (VIBRATION_SAMPLE_COUNT - 1) * VIBRATION_SAMPLE_INTERVAL_US;
  printVibrationDetails(measurement, expectedDurationUs);

  unsigned long attempted = VIBRATION_SAMPLE_COUNT;
  unsigned long errors = measurement.errorCount;
  if (errors == 0) {
    addCheck(CheckResult::Passed, CHECK_I2C_ERRORS_NONE, attempted);
  } else if (errors < attempted / 2) {
    addCheck(CheckResult::Warning, CHECK_I2C_ERRORS_SOME, attempted, errors);
  } else {
    addCheck(CheckResult::Failed, CHECK_I2C_ERRORS_MANY, attempted, errors);
  }
  if (measurement.sampleCount == 0) return;

  // Ölçüm beklenenden en fazla %5 uzun sürmeli ve iki okuma arası iki aralığı geçmemeli.
  bool timingOk =
      measurement.durationUs <= expectedDurationUs * (1.0f + MPU_TIMING_TOLERANCE_RATIO) &&
      measurement.longestGapUs <= 2 * VIBRATION_SAMPLE_INTERVAL_US;
  if (timingOk) {
    addCheck(CheckResult::Passed, CHECK_TIMING_PASSED,
             static_cast<unsigned long>(measurement.durationUs),
             static_cast<unsigned long>(measurement.longestGapUs));
  } else {
    addCheck(CheckResult::Warning, CHECK_TIMING_WARNING,
             static_cast<unsigned long>(measurement.durationUs),
             static_cast<unsigned long>(expectedDurationUs),
             static_cast<unsigned long>(measurement.longestGapUs));
  }

  // İvmenin büyüklüğü yalnız bilgi olarak yazılır; titreşimi etkilemediği için denetlenmez.
  logLine(TEXT_GRAVITY_NOTE, measurement.magnitude.mean());

  restVibrationG = measurement.rmsG;
  if (restVibrationG <= MPU_REST_VIBRATION_MAXIMUM_G) {
    addCheck(CheckResult::Passed, CHECK_REST_VIBRATION_PASSED, restVibrationG,
             MPU_REST_VIBRATION_MAXIMUM_G);
  } else {
    addCheck(CheckResult::Warning, CHECK_REST_VIBRATION_WARNING, restVibrationG,
             MPU_REST_VIBRATION_MAXIMUM_G);
  }
}

// 6. adım: vurma testi. Kullanıcı yüzeye vururken titreşim değerinin, kart dururken
// ölçülen değerin en az TAP_MINIMUM_RATIO katına çıktığı denetlenir.
void stepTap() {
  startStep(STEP_TITLE_TAP, STEP_ACTION_TAP);
  countDown(TAP_COUNTDOWN_SECONDS);
  logLine(TEXT_TAP_START);

  double highestVibrationG = 0.0;
  for (uint32_t i = 1; i <= TAP_MEASUREMENT_COUNT; i++) {
    measureVibration(measurement, VIBRATION_SAMPLE_COUNT, VIBRATION_SAMPLE_INTERVAL_US);
    logLine(TEXT_TAP_ROW, static_cast<unsigned long>(i), measurement.rmsG,
            measurement.magnitude.maximum);
    if (measurement.rmsG > highestVibrationG) highestVibrationG = measurement.rmsG;
  }
  logLine(TEXT_TAP_END);

  // Dururken ölçüm yapılamadıysa karşılaştırılacak değer yoktur.
  if (isnan(restVibrationG) || restVibrationG <= 0.0) return;
  double ratio = highestVibrationG / restVibrationG;
  if (ratio >= TAP_MINIMUM_RATIO) {
    addCheck(CheckResult::Passed, CHECK_TAP_PASSED, highestVibrationG, restVibrationG, ratio);
  } else {
    addCheck(CheckResult::Warning, CHECK_TAP_WARNING, highestVibrationG, restVibrationG, ratio,
             TAP_MINIMUM_RATIO);
  }
}

}  // namespace

bool runMpuValidationTest() {
  checkReportReset();
  currentStepNumber = 0;
  restVibrationG = NAN;

  logLine(TEXT_SEPARATOR_MAJOR);
  logLine(TEXT_TITLE);
  logLine(TEXT_CORE_VERSION, ESP_ARDUINO_VERSION_MAJOR, ESP_ARDUINO_VERSION_MINOR,
          ESP_ARDUINO_VERSION_PATCH);
  logLine(TEXT_PINS, static_cast<unsigned>(PIN_I2C_SDA), static_cast<unsigned>(PIN_I2C_SCL),
          static_cast<unsigned long>(I2C_CLOCK_HZ), static_cast<unsigned>(MPU6050_I2C_ADDRESS));
  logLine(TEXT_TEST_PLAN);

  // stepScan, MPU-6050 bulunana kadar döner; bu yüzden sonuç döndürmez.
  stepScan();
  // Çip bulunduğu hâlde kimliği okunamazsa sonraki adımların hepsi başarısız olacağı için
  // test burada durur.
  bool mpuReachable = stepIdentity();
  if (!mpuReachable) {
    printCheckSummary();
    logLine(TEXT_TEST_STOPPED);
    return false;
  }

  stepConfigure();
  stepRawSamples();
  stepRest();
  stepTap();

  printCheckSummary();
  logLine(TEXT_TEST_END);
  logLine(TEXT_MONITOR_START);
  return true;
}

void printMpuMonitorLine() {
  measureVibration(measurement, VIBRATION_SAMPLE_COUNT, VIBRATION_SAMPLE_INTERVAL_US);
  logLine(TEXT_MONITOR_LINE, measurement.rmsG, measurement.x.mean(), measurement.y.mean(),
          measurement.z.mean(), measurement.magnitude.mean(),
          static_cast<unsigned long>(measurement.errorCount));
}
