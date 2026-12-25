#include "pt100_validation_test.h"

#include <Arduino.h>
#include <math.h>

#include "check_report.h"
#include "config.h"
#include "log.h"
#include "max31865.h"
#include "pins.h"
#include "pt100_math.h"
#include "signal_math.h"
#include "texts.h"

namespace {

constexpr uint32_t STEP_COUNT = 5;
constexpr uint32_t MILLISECONDS_PER_SECOND = 1000;

uint32_t currentStepNumber = 0;
// 3. adımda ölçümden bulunan referans direnci.
float referenceOhm = NAN;

struct FaultDescription {
  uint8_t mask;
  const char* text;
};

constexpr FaultDescription FAULT_DESCRIPTIONS[] = {
    {MAX31865_FAULT_HIGH_THRESHOLD, FAULT_HIGH_THRESHOLD},
    {MAX31865_FAULT_LOW_THRESHOLD, FAULT_LOW_THRESHOLD},
    {MAX31865_FAULT_REFIN_HIGH, FAULT_REFIN_HIGH},
    {MAX31865_FAULT_REFIN_LOW, FAULT_REFIN_LOW},
    {MAX31865_FAULT_RTDIN_LOW, FAULT_RTDIN_LOW},
    {MAX31865_FAULT_VOLTAGE, FAULT_VOLTAGE},
};

void startStep(const char* title, const char* action) {
  currentStepNumber++;
  logLine(TEXT_SEPARATOR_MINOR);
  logLine(TEXT_STEP_HEADER, static_cast<unsigned long>(currentStepNumber),
          static_cast<unsigned long>(STEP_COUNT), title);
  if (action != nullptr) logLine(TEXT_STEP_ACTION, action);
}

// Çip arıza bildirmediyse ve ham değer iki uç değerden birinde değilse ölçüm geçerlidir.
bool sampleIsValid(const Max31865Sample& sample) {
  return sample.faultCheckCompleted && sample.faults == 0 && sample.code > 0 &&
         sample.code < MAX31865_CODE_MAXIMUM;
}

float sampleCelsius(const Max31865Sample& sample) {
  return pt100OhmsToCelsius(max31865CodeToOhms(sample.code, referenceOhm), PT100_NOMINAL_OHM);
}

bool resistanceIsPlausible(float ohms) {
  return ohms >= PT100_PLAUSIBLE_MINIMUM_OHM && ohms <= PT100_PLAUSIBLE_MAXIMUM_OHM;
}

void printLinkRow(uint32_t attempt, const Max31865LinkResult& link) {
  logLine(TEXT_LINK_ROW, static_cast<unsigned long>(attempt), static_cast<unsigned>(link.written[0]),
          static_cast<unsigned>(link.readBack[0]), static_cast<unsigned>(link.written[1]),
          static_cast<unsigned>(link.readBack[1]));
}

void printLinkHint(const Max31865LinkResult& link) {
  if (link.readBack[0] == 0x0000 && link.readBack[1] == 0x0000) {
    logLine(TEXT_LINK_HINT_ZERO);
  } else if (link.readBack[0] == 0xFFFF && link.readBack[1] == 0xFFFF) {
    logLine(TEXT_LINK_HINT_ONES);
  } else {
    logLine(TEXT_LINK_HINT_OTHER);
  }
}

// 1. adım. Çip bulunana kadar dönmez.
void stepLink() {
  startStep(STEP_TITLE_LINK, nullptr);
  uint32_t attempt = 1;
  Max31865LinkResult link = max31865CheckLink();
  printLinkRow(attempt, link);
  if (link.ok) {
    addCheck(CheckResult::Passed, CHECK_LINK_PASSED);
    return;
  }

  printLinkHint(link);
  logLine(TEXT_LINK_RETRY);
  uint32_t consecutiveHits = 0;
  while (consecutiveHits < MAX31865_REQUIRED_HITS) {
    delay(MAX31865_RETRY_INTERVAL_MS);
    attempt++;
    link = max31865CheckLink();
    printLinkRow(attempt, link);
    consecutiveHits = link.ok ? consecutiveHits + 1 : 0;
  }
  addCheck(CheckResult::Warning, CHECK_LINK_LATE, static_cast<unsigned long>(attempt));
}

// 2. adım. Arıza olsa da test sürer; 3. adımdaki ham değerler arızanın yerini bulmaya yardım eder.
void stepFault() {
  startStep(STEP_TITLE_FAULT, nullptr);
  Max31865Sample sample = max31865Read();
  if (!sample.faultCheckCompleted) {
    addCheck(CheckResult::Failed, CHECK_FAULT_TIMEOUT);
    return;
  }
  logLine(TEXT_FAULT_REGISTER, static_cast<unsigned>(sample.faults));
  for (const FaultDescription& fault : FAULT_DESCRIPTIONS) {
    if (sample.faults & fault.mask) logLine(TEXT_FAULT_BIT, fault.text);
  }
  if (sample.faults == 0) {
    addCheck(CheckResult::Passed, CHECK_FAULT_PASSED);
  } else {
    addCheck(CheckResult::Failed, CHECK_FAULT_FAILED, static_cast<unsigned>(sample.faults));
  }
}

// 3. adım. Referans direnci bulunamazsa false döner.
bool stepRawSamples() {
  startStep(STEP_TITLE_RAW, nullptr);
  RunningStats codes;
  for (uint32_t i = 1; i <= PT100_RAW_SAMPLE_COUNT; i++) {
    Max31865Sample sample = max31865Read();
    logLine(TEXT_RAW_ROW, static_cast<unsigned long>(i), static_cast<unsigned>(sample.code),
            max31865CodeToOhms(sample.code, MAX31865_RREF_PT100_BOARD_OHM),
            max31865CodeToOhms(sample.code, MAX31865_RREF_PT1000_BOARD_OHM),
            static_cast<unsigned>(sample.faults));
    codes.add(sample.code);
  }

  uint16_t meanCode = static_cast<uint16_t>(lround(codes.mean()));
  // İki RREF değeri arasında 10 kat fark olduğu için en fazla biri makul direnç verir.
  for (float candidateOhm : {MAX31865_RREF_PT100_BOARD_OHM, MAX31865_RREF_PT1000_BOARD_OHM}) {
    float ohms = max31865CodeToOhms(meanCode, candidateOhm);
    if (!resistanceIsPlausible(ohms)) continue;
    referenceOhm = candidateOhm;
    addCheck(CheckResult::Passed, CHECK_REFERENCE_PASSED, referenceOhm, ohms);
    logLine(TEXT_REFERENCE_NOTE);
    return true;
  }
  addCheck(CheckResult::Failed, CHECK_REFERENCE_FAILED, codes.mean());
  return false;
}

// 4. adım. Geçerli ölçüm yoksa NAN, varsa ortalama sıcaklık döner.
float stepRoomTemperature() {
  startStep(STEP_TITLE_ROOM, STEP_ACTION_ROOM);
  RunningStats temperatures;
  for (uint32_t i = 0; i < PT100_ROOM_SAMPLE_COUNT; i++) {
    Max31865Sample sample = max31865Read();
    if (sampleIsValid(sample)) temperatures.add(sampleCelsius(sample));
  }

  unsigned long attempted = PT100_ROOM_SAMPLE_COUNT;
  unsigned long invalid = PT100_ROOM_SAMPLE_COUNT - temperatures.count;
  if (invalid == 0) {
    addCheck(CheckResult::Passed, CHECK_SAMPLES_PASSED, attempted);
  } else {
    addCheck(CheckResult::Failed, CHECK_SAMPLES_FAILED, attempted, invalid);
  }
  if (temperatures.count == 0) return NAN;

  double mean = temperatures.mean();
  double deviation = temperatures.standardDeviation();
  logLine(TEXT_ROOM_RESULT, static_cast<unsigned long>(temperatures.count), mean,
          temperatures.minimum, temperatures.maximum, deviation);
  if (!PT100_THREE_WIRE) logLine(TEXT_LEAD_NOTE);

  bool inRange = mean >= PT100_ROOM_MINIMUM_C && mean <= PT100_ROOM_MAXIMUM_C;
  addCheck(inRange ? CheckResult::Passed : CheckResult::Warning,
           inRange ? CHECK_ROOM_PASSED : CHECK_ROOM_WARNING, mean, PT100_ROOM_MINIMUM_C,
           PT100_ROOM_MAXIMUM_C);
  bool quiet = deviation <= PT100_MAXIMUM_DEVIATION_C;
  addCheck(quiet ? CheckResult::Passed : CheckResult::Warning,
           quiet ? CHECK_NOISE_PASSED : CHECK_NOISE_WARNING, deviation, PT100_MAXIMUM_DEVIATION_C);
  return static_cast<float>(mean);
}

// 5. adım. Beklenen artış görülünce süre dolmadan biter.
void stepHeat(float baselineCelsius) {
  startStep(STEP_TITLE_HEAT, STEP_ACTION_HEAT);
  for (uint32_t left = PT100_HEAT_COUNTDOWN_SECONDS; left > 0; left--) {
    logLine(TEXT_COUNTDOWN, static_cast<unsigned long>(left));
    delay(MILLISECONDS_PER_SECOND);
  }
  logLine(TEXT_HEAT_START);

  float highestRise = 0.0f;
  uint32_t startMs = millis();
  for (uint32_t second = 1; second <= PT100_HEAT_DURATION_SECONDS; second++) {
    while (millis() - startMs < second * MILLISECONDS_PER_SECOND) delay(1);
    Max31865Sample sample = max31865Read();
    if (!sampleIsValid(sample)) {
      logLine(TEXT_HEAT_FAULT, static_cast<unsigned long>(second),
              static_cast<unsigned>(sample.faults));
      continue;
    }
    float celsius = sampleCelsius(sample);
    float rise = celsius - baselineCelsius;
    logLine(TEXT_HEAT_ROW, static_cast<unsigned long>(second), celsius, rise);
    if (rise > highestRise) highestRise = rise;
    if (highestRise >= PT100_HEAT_MINIMUM_RISE_C) {
      addCheck(CheckResult::Passed, CHECK_HEAT_PASSED, highestRise);
      return;
    }
  }
  addCheck(CheckResult::Warning, CHECK_HEAT_WARNING, highestRise, PT100_HEAT_MINIMUM_RISE_C);
}

}  // namespace

bool runPt100ValidationTest() {
  checkReportReset();
  currentStepNumber = 0;
  referenceOhm = NAN;

  logLine(TEXT_SEPARATOR_MAJOR);
  logLine(TEXT_TITLE);
  logLine(TEXT_PINS, static_cast<unsigned>(PIN_MAX31865_SCK),
          static_cast<unsigned>(PIN_MAX31865_MISO), static_cast<unsigned>(PIN_MAX31865_MOSI),
          static_cast<unsigned>(PIN_MAX31865_CS));
  logLine(TEXT_WIRING, PT100_THREE_WIRE ? WIRING_THREE : WIRING_TWO_OR_FOUR);

  stepLink();
  stepFault();
  if (!stepRawSamples()) {
    printCheckSummary();
    logLine(TEXT_TEST_STOPPED);
    return false;
  }
  float roomCelsius = stepRoomTemperature();
  // Oda sıcaklığı ölçülemediyse artışın karşılaştırılacağı bir değer yoktur.
  if (!isnan(roomCelsius)) stepHeat(roomCelsius);

  printCheckSummary();
  logLine(TEXT_TEST_END);
  logLine(TEXT_MONITOR_START);
  return true;
}

void printPt100MonitorLine() {
  Max31865Sample sample = max31865Read();
  if (!sample.faultCheckCompleted) {
    logLine(TEXT_MONITOR_NO_REPLY);
  } else if (!sampleIsValid(sample)) {
    logLine(TEXT_MONITOR_FAULT, static_cast<unsigned>(sample.faults),
            static_cast<unsigned>(sample.code));
  } else {
    logLine(TEXT_MONITOR_LINE, sampleCelsius(sample),
            max31865CodeToOhms(sample.code, referenceOhm), static_cast<unsigned>(sample.code));
  }
}
