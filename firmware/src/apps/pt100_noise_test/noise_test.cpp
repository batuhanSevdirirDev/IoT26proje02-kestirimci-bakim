#include "noise_test.h"

#include <Arduino.h>

#include "config.h"
#include "fan.h"
#include "log.h"
#include "max31865.h"
#include "pt100_math.h"
#include "signal_math.h"
#include "texts.h"

namespace {

constexpr size_t LEVEL_COUNT =
    sizeof(NOISE_TEST_LEVELS_PERCENT) / sizeof(NOISE_TEST_LEVELS_PERCENT[0]);

// Açılış değerleri. Çip sıfırlanırsa register'lar bunlara döner.
constexpr uint16_t HIGH_THRESHOLD_RESET = 0xFFFF;
constexpr uint16_t LOW_THRESHOLD_RESET = 0x0000;
// Testin yazdığı eşikler: açılış değerlerinden farklıdır, ama ölçüm aralığını daraltmaz.
constexpr uint16_t HIGH_THRESHOLD_TEST = 0xFFFC;
constexpr uint16_t LOW_THRESHOLD_TEST = 0x0002;
constexpr uint16_t LINK_PATTERNS[] = {0x5AA4, 0xA55A};

constexpr uint8_t CONFIG_BIASED = MAX31865_CONFIG_BASE | MAX31865_CONFIG_BIAS_ON;

// Süreler max31865Read içindekilerle aynıdır.
constexpr uint32_t BIAS_SETTLE_MS = 10;
constexpr uint32_t FAULT_CYCLE_TIMEOUT_MS = 10;
constexpr uint32_t CONVERSION_WAIT_MS = 75;

enum class Cause : uint8_t { Spi, Reset, Input, Count };
constexpr size_t CAUSE_COUNT = static_cast<size_t>(Cause::Count);
// Cause ile aynı sırada olmalıdır.
constexpr const char* CAUSE_NAMES[] = {CAUSE_SPI, CAUSE_RESET, CAUSE_INPUT};
static_assert(sizeof(CAUSE_NAMES) / sizeof(CAUSE_NAMES[0]) == CAUSE_COUNT,
              "Her nedenin bir adı olmalı");

struct LinkResult {
  uint32_t writeErrors;
  uint32_t readErrors;
  uint32_t resets;
};

struct DetailedRead {
  // Aynı ölçümün art arda iki okuması. Ölçüm bittiği için eşit olmalıdır.
  uint16_t firstCode;
  uint16_t secondCode;
  uint8_t faults;
  uint8_t configAfterFaultCycle;
  uint8_t configAfterConversion;
  uint16_t highThreshold;
  uint16_t lowThreshold;
};

struct LevelResult {
  LinkResult fastLink;
  LinkResult slowLink;
  uint32_t badReads;
  uint32_t causes[CAUSE_COUNT];
};

// Alt eşiğe değer yazar ve iki kez okur. İki okuma aynı ama yazılandan farklıysa yazma, iki okuma
// farklıysa okuma bozulmuştur. Üst eşik denemede hiç yazılmaz; açılış değerine dönmesi çipin
// sıfırlandığını gösterir.
LinkResult testLink(uint32_t clockHz) {
  LinkResult result = {};
  max31865SetClockHz(clockHz);
  max31865Write16(MAX31865_REGISTER_HIGH_THRESHOLD, HIGH_THRESHOLD_TEST);
  for (uint32_t i = 0; i < NOISE_TEST_LINK_COUNT; i++) {
    uint16_t pattern = LINK_PATTERNS[i % 2];
    max31865Write16(MAX31865_REGISTER_LOW_THRESHOLD, pattern);
    uint16_t first = max31865Read16(MAX31865_REGISTER_LOW_THRESHOLD);
    uint16_t second = max31865Read16(MAX31865_REGISTER_LOW_THRESHOLD);
    if (first == pattern && second == pattern) continue;

    if (first != second) {
      result.readErrors++;
    } else if (max31865Read16(MAX31865_REGISTER_HIGH_THRESHOLD) == HIGH_THRESHOLD_RESET &&
               first == LOW_THRESHOLD_RESET) {
      result.resets++;
      max31865Write16(MAX31865_REGISTER_HIGH_THRESHOLD, HIGH_THRESHOLD_TEST);
    } else {
      result.writeErrors++;
    }
  }
  max31865SetClockHz(MAX31865_DEFAULT_CLOCK_HZ);
  return result;
}

// max31865Read ile aynı sıra; ek olarak çipin ayarları geri okunur.
DetailedRead readDetailed() {
  DetailedRead read = {};
  max31865Write16(MAX31865_REGISTER_HIGH_THRESHOLD, HIGH_THRESHOLD_TEST);
  max31865Write16(MAX31865_REGISTER_LOW_THRESHOLD, LOW_THRESHOLD_TEST);
  max31865Write8(MAX31865_REGISTER_CONFIG, CONFIG_BIASED | MAX31865_CONFIG_FAULT_CLEAR);
  delay(BIAS_SETTLE_MS);

  max31865Write8(MAX31865_REGISTER_CONFIG, CONFIG_BIASED | MAX31865_CONFIG_FAULT_CYCLE_AUTOMATIC);
  uint32_t startMs = millis();
  do {
    delay(1);
    read.configAfterFaultCycle = max31865Read8(MAX31865_REGISTER_CONFIG);
  } while (read.configAfterFaultCycle != CONFIG_BIASED &&
           millis() - startMs < FAULT_CYCLE_TIMEOUT_MS);

  max31865Write8(MAX31865_REGISTER_CONFIG, CONFIG_BIASED | MAX31865_CONFIG_ONE_SHOT);
  delay(CONVERSION_WAIT_MS);
  read.firstCode = max31865Read16(MAX31865_REGISTER_RTD) >> 1;
  read.secondCode = max31865Read16(MAX31865_REGISTER_RTD) >> 1;
  read.faults = max31865Read8(MAX31865_REGISTER_FAULT);
  read.configAfterConversion = max31865Read8(MAX31865_REGISTER_CONFIG);
  read.highThreshold = max31865Read16(MAX31865_REGISTER_HIGH_THRESHOLD);
  read.lowThreshold = max31865Read16(MAX31865_REGISTER_LOW_THRESHOLD);
  max31865Write8(MAX31865_REGISTER_CONFIG, MAX31865_CONFIG_BASE);
  return read;
}

// Ürünün geçerlilik kuralı; ek olarak iki okuma eşit olmalıdır.
bool isBad(const DetailedRead& read) {
  bool faultCycleDone = (read.configAfterFaultCycle & MAX31865_CONFIG_FAULT_CYCLE_MASK) == 0 &&
                        (read.configAfterFaultCycle & MAX31865_CONFIG_BIAS_ON) != 0;
  return !faultCycleDone || read.faults != 0 || read.firstCode == 0 ||
         read.firstCode >= MAX31865_CODE_MAXIMUM || read.firstCode != read.secondCode;
}

Cause classify(const DetailedRead& read) {
  if (read.firstCode != read.secondCode) return Cause::Spi;
  // Ayar register'ı sıfırlanmadan sonra yeniden yazılmış olabilir; eşikler ölçüm boyunca bir kez
  // yazıldığı için ikisinin birden açılış değerinde olması sıfırlanmayı gösterir.
  if (read.highThreshold == HIGH_THRESHOLD_RESET && read.lowThreshold == LOW_THRESHOLD_RESET) {
    return Cause::Reset;
  }
  bool settingsIntact = read.configAfterFaultCycle == CONFIG_BIASED &&
                        read.configAfterConversion == CONFIG_BIASED &&
                        read.highThreshold == HIGH_THRESHOLD_TEST &&
                        read.lowThreshold == LOW_THRESHOLD_TEST;
  return settingsIntact ? Cause::Input : Cause::Spi;
}

void printLink(uint32_t clockHz, const LinkResult& link) {
  logLine(TEXT_LINK, static_cast<unsigned long>(clockHz / 1000),
          static_cast<unsigned long>(NOISE_TEST_LINK_COUNT),
          static_cast<unsigned long>(link.writeErrors), static_cast<unsigned long>(link.readErrors),
          static_cast<unsigned long>(link.resets));
}

void setFan(int percent) {
  if (percent == 0) {
    fanStop();
  } else {
    // Yumuşak kalkış her kademede 0'dan başlar; besleme ani akımla çökmesin.
    fanSoftStart(percent);
  }
  delay(NOISE_TEST_SETTLE_MS);
}

LevelResult runLevel() {
  LevelResult result = {};
  result.fastLink = testLink(MAX31865_DEFAULT_CLOCK_HZ);
  printLink(MAX31865_DEFAULT_CLOCK_HZ, result.fastLink);
  result.slowLink = testLink(NOISE_TEST_SLOW_CLOCK_HZ);
  printLink(NOISE_TEST_SLOW_CLOCK_HZ, result.slowLink);

  RunningStats temperatures;
  for (uint32_t i = 1; i <= NOISE_TEST_READ_COUNT; i++) {
    DetailedRead read = readDetailed();
    if (!isBad(read)) {
      temperatures.add(pt100OhmsToCelsius(
          max31865CodeToOhms(read.firstCode, MAX31865_RREF_PT100_BOARD_OHM), PT100_NOMINAL_OHM));
      continue;
    }
    size_t cause = static_cast<size_t>(classify(read));
    result.causes[cause]++;
    result.badReads++;
    if (result.badReads == 1) {
      logLine(TEXT_DETAIL_HEADER, static_cast<unsigned>(CONFIG_BIASED),
              static_cast<unsigned>(CONFIG_BIASED), static_cast<unsigned>(HIGH_THRESHOLD_TEST),
              static_cast<unsigned>(LOW_THRESHOLD_TEST));
    }
    if (result.badReads <= NOISE_TEST_MAX_DETAIL_LINES) {
      logLine(TEXT_DETAIL, static_cast<unsigned long>(i), static_cast<unsigned>(read.firstCode),
              static_cast<unsigned>(read.secondCode), static_cast<unsigned>(read.faults),
              static_cast<unsigned>(read.configAfterFaultCycle),
              static_cast<unsigned>(read.configAfterConversion),
              static_cast<unsigned>(read.highThreshold), static_cast<unsigned>(read.lowThreshold),
              CAUSE_NAMES[cause]);
    }
  }
  logLine(TEXT_READS, static_cast<unsigned long>(NOISE_TEST_READ_COUNT),
          static_cast<unsigned long>(result.badReads),
          static_cast<unsigned long>(result.causes[static_cast<size_t>(Cause::Spi)]),
          static_cast<unsigned long>(result.causes[static_cast<size_t>(Cause::Reset)]),
          static_cast<unsigned long>(result.causes[static_cast<size_t>(Cause::Input)]));
  if (temperatures.count > 0) {
    logLine(TEXT_VALID_MEAN, temperatures.mean(), temperatures.standardDeviation());
  }
  return result;
}

uint32_t linkErrors(const LinkResult& link) {
  return link.writeErrors + link.readErrors + link.resets;
}

void printVerdict(const LevelResult* results) {
  uint32_t offReads = 0, offBad = 0, onReads = 0, onBad = 0, fastErrors = 0, slowErrors = 0;
  uint32_t causes[CAUSE_COUNT] = {};
  for (size_t i = 0; i < LEVEL_COUNT; i++) {
    const LevelResult& level = results[i];
    if (NOISE_TEST_LEVELS_PERCENT[i] == 0) {
      offReads += NOISE_TEST_READ_COUNT;
      offBad += level.badReads;
      continue;
    }
    onReads += NOISE_TEST_READ_COUNT;
    onBad += level.badReads;
    fastErrors += linkErrors(level.fastLink);
    slowErrors += linkErrors(level.slowLink);
    for (size_t cause = 0; cause < CAUSE_COUNT; cause++) causes[cause] += level.causes[cause];
  }

  uint32_t spi = causes[static_cast<size_t>(Cause::Spi)];
  uint32_t reset = causes[static_cast<size_t>(Cause::Reset)];
  uint32_t input = causes[static_cast<size_t>(Cause::Input)];
  logLine(TEXT_SEPARATOR_MAJOR);
  logLine(TEXT_VERDICT_TITLE);
  logLine(TEXT_VERDICT_TOTALS, static_cast<unsigned long>(offReads),
          static_cast<unsigned long>(offBad), static_cast<unsigned long>(onReads),
          static_cast<unsigned long>(onBad));
  logLine(TEXT_VERDICT_CAUSES, static_cast<unsigned long>(spi), static_cast<unsigned long>(reset),
          static_cast<unsigned long>(input));
  logLine(TEXT_VERDICT_LINK, static_cast<unsigned long>(fastErrors),
          static_cast<unsigned long>(slowErrors));
  if (offBad > 0) logLine(TEXT_VERDICT_BASELINE);
  if (onBad == 0) {
    logLine(TEXT_VERDICT_NONE);
  } else if (reset >= spi && reset >= input) {
    logLine(TEXT_VERDICT_RESET);
  } else if (spi >= input) {
    logLine(TEXT_VERDICT_SPI);
  } else {
    logLine(TEXT_VERDICT_INPUT);
  }
}

}  // namespace

void runNoiseTest() {
  logLine(TEXT_SEPARATOR_MAJOR);
  logLine(TEXT_TITLE);
  logLine(TEXT_WARNING);

  LevelResult results[LEVEL_COUNT];
  for (size_t i = 0; i < LEVEL_COUNT; i++) {
    logLine(TEXT_SEPARATOR_MINOR);
    logLine(TEXT_LEVEL, static_cast<unsigned long>(i + 1), static_cast<unsigned long>(LEVEL_COUNT),
            NOISE_TEST_LEVELS_PERCENT[i]);
    setFan(NOISE_TEST_LEVELS_PERCENT[i]);
    results[i] = runLevel();
  }
  fanStop();
  printVerdict(results);
  logLine(TEXT_END);
}
