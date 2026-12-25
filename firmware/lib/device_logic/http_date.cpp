#include "http_date.h"

#include <stddef.h>
#include <string.h>

namespace {

constexpr size_t NAME_LENGTH = 3;
constexpr size_t WEEKDAY_COUNT = 7;
constexpr size_t MONTH_COUNT = 12;
constexpr char WEEKDAY_NAMES[WEEKDAY_COUNT][NAME_LENGTH + 1] = {"Mon", "Tue", "Wed", "Thu",
                                                                 "Fri", "Sat", "Sun"};
constexpr char MONTH_NAMES[MONTH_COUNT][NAME_LENGTH + 1] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                             "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
constexpr uint8_t DAYS_IN_MONTH[MONTH_COUNT] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

constexpr int64_t SECONDS_PER_DAY = 86400;
constexpr int64_t SECONDS_PER_HOUR = 3600;
constexpr int64_t SECONDS_PER_MINUTE = 60;
constexpr int32_t EPOCH_YEAR = 1970;
constexpr uint32_t HOURS_PER_DAY = 24;
constexpr uint32_t MINUTES_PER_HOUR = 60;
constexpr uint32_t SECONDS_PER_MINUTE_LIMIT = 60;

// Biçimdeki alanların karakter sayıları: gün 2, yıl 4, saat, dakika ve saniye 2'şer rakam.
constexpr size_t DAY_DIGITS = 2;
constexpr size_t YEAR_DIGITS = 4;
constexpr size_t TIME_FIELD_DIGITS = 2;

// cursor'ın başındaki count karakter rakamsa sayıya çevirir ve cursor'ı ilerletir.
// Rakam olmayan ilk karakterde (metnin sonu dahil) durur ve false döner; böylece metnin sonundan
// öteye hiç okunmaz.
bool readDigits(const char*& cursor, size_t count, uint32_t& value) {
  uint32_t result = 0;
  for (size_t i = 0; i < count; i++) {
    char c = cursor[i];
    if (c < '0' || c > '9') return false;
    result = result * 10 + static_cast<uint32_t>(c - '0');
  }
  cursor += count;
  value = result;
  return true;
}

// cursor'ın başı expected ile aynıysa cursor'ı ilerletir.
bool readLiteral(const char*& cursor, const char* expected) {
  size_t length = strlen(expected);
  if (strncmp(cursor, expected, length) != 0) return false;
  cursor += length;
  return true;
}

// cursor'ın başındaki üç harfli adı names dizisinde arar. Bulursa sırasını index'e yazar ve
// cursor'ı ilerletir.
bool readName(const char*& cursor, const char (*names)[NAME_LENGTH + 1], size_t count,
              uint32_t& index) {
  for (size_t i = 0; i < count; i++) {
    if (strncmp(cursor, names[i], NAME_LENGTH) == 0) {
      cursor += NAME_LENGTH;
      index = static_cast<uint32_t>(i);
      return true;
    }
  }
  return false;
}

bool isLeapYear(int32_t year) {
  return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

uint32_t daysInMonth(int32_t year, uint32_t month) {
  if (month == 2 && isLeapYear(year)) return 29;
  return DAYS_IN_MONTH[month - 1];
}

}  // namespace

int64_t daysSinceEpoch(int32_t year, uint32_t month, uint32_t day) {
  // Howard Hinnant'ın days_from_civil yöntemi. Yıl Mart ayında başlıyormuş gibi sayılır; böylece
  // Şubat'ın 28 ya da 29 gün olması yılın sonuna düşer ve ayların gün sayısı tek bir formülle bulunur.
  // Hesap 400 yıllık dönemlerle yapılır, çünkü artık yıl kuralı her 400 yılda bir tekrar eder.
  int64_t shiftedYear = static_cast<int64_t>(year) - (month <= 2 ? 1 : 0);
  int64_t era = (shiftedYear >= 0 ? shiftedYear : shiftedYear - 399) / 400;
  int64_t yearOfEra = shiftedYear - era * 400;
  int64_t monthFromMarch = month > 2 ? static_cast<int64_t>(month) - 3 : static_cast<int64_t>(month) + 9;
  int64_t dayOfYear = (153 * monthFromMarch + 2) / 5 + static_cast<int64_t>(day) - 1;
  int64_t dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
  // 719468, 1 Mart 0000 ile 1 Ocak 1970 arasındaki gün sayısıdır.
  return era * 146097 + dayOfEra - 719468;
}

bool parseHttpDate(const char* text, int64_t& epochSeconds) {
  if (text == nullptr) return false;

  const char* cursor = text;
  uint32_t weekdayIndex = 0;
  uint32_t day = 0;
  uint32_t monthIndex = 0;
  uint32_t year = 0;
  uint32_t hour = 0;
  uint32_t minute = 0;
  uint32_t second = 0;

  // Gün adı yalnızca biçimin parçası olarak denetlenir; tarihle tutarlı olup olmadığına bakılmaz.
  if (!readName(cursor, WEEKDAY_NAMES, WEEKDAY_COUNT, weekdayIndex)) return false;
  if (!readLiteral(cursor, ", ")) return false;
  if (!readDigits(cursor, DAY_DIGITS, day)) return false;
  if (!readLiteral(cursor, " ")) return false;
  if (!readName(cursor, MONTH_NAMES, MONTH_COUNT, monthIndex)) return false;
  if (!readLiteral(cursor, " ")) return false;
  if (!readDigits(cursor, YEAR_DIGITS, year)) return false;
  if (!readLiteral(cursor, " ")) return false;
  if (!readDigits(cursor, TIME_FIELD_DIGITS, hour)) return false;
  if (!readLiteral(cursor, ":")) return false;
  if (!readDigits(cursor, TIME_FIELD_DIGITS, minute)) return false;
  if (!readLiteral(cursor, ":")) return false;
  if (!readDigits(cursor, TIME_FIELD_DIGITS, second)) return false;
  if (!readLiteral(cursor, " GMT")) return false;
  // Biçimden sonra başka karakter olmamalı.
  if (*cursor != '\0') return false;

  int32_t fullYear = static_cast<int32_t>(year);
  uint32_t month = monthIndex + 1;
  if (fullYear < EPOCH_YEAR) return false;
  if (day < 1 || day > daysInMonth(fullYear, month)) return false;
  if (hour >= HOURS_PER_DAY || minute >= MINUTES_PER_HOUR || second >= SECONDS_PER_MINUTE_LIMIT) {
    return false;
  }

  epochSeconds = daysSinceEpoch(fullYear, month, day) * SECONDS_PER_DAY +
                 static_cast<int64_t>(hour) * SECONDS_PER_HOUR +
                 static_cast<int64_t>(minute) * SECONDS_PER_MINUTE + static_cast<int64_t>(second);
  return true;
}
