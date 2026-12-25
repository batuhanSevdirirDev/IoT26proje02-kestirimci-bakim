#include "check_report.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>

#include "common_texts.h"
#include "log.h"

namespace {

constexpr size_t MAX_CHECK_COUNT = 32;
// Denetim açıklamalarının en uzunu yaklaşık 250 bayttır (Türkçe harfler ikişer bayt).
constexpr size_t CHECK_DESCRIPTION_SIZE = 320;

// CheckResult ile aynı sırada olmalıdır.
constexpr const char* CHECK_RESULT_LABELS[] = {TEXT_RESULT_PASSED, TEXT_RESULT_WARNING,
                                               TEXT_RESULT_FAILED};
static_assert(sizeof(CHECK_RESULT_LABELS) / sizeof(CHECK_RESULT_LABELS[0]) ==
                  static_cast<size_t>(CheckResult::Count),
              "Her CheckResult değerinin bir etiketi olmalı");

struct CheckRecord {
  CheckResult result;
  char description[CHECK_DESCRIPTION_SIZE];
};

CheckRecord checkRecords[MAX_CHECK_COUNT];
size_t checkCount = 0;
bool listFullReported = false;

}  // namespace

void checkReportReset() {
  checkCount = 0;
  listFullReported = false;
}

void addCheck(CheckResult result, const char* format, ...) {
  char description[CHECK_DESCRIPTION_SIZE];
  va_list arguments;
  va_start(arguments, format);
  vsnprintf(description, sizeof(description), format, arguments);
  va_end(arguments);

  logLine(TEXT_CHECK_LINE, CHECK_RESULT_LABELS[static_cast<size_t>(result)], description);

  if (checkCount >= MAX_CHECK_COUNT) {
    if (!listFullReported) logLine(TEXT_CHECK_LIST_FULL);
    listFullReported = true;
    return;
  }
  CheckRecord& record = checkRecords[checkCount++];
  record.result = result;
  snprintf(record.description, sizeof(record.description), "%s", description);
}

void printCheckSummary() {
  logLine(TEXT_SEPARATOR_MAJOR);
  logLine(TEXT_SUMMARY_TITLE);

  unsigned resultCounts[static_cast<size_t>(CheckResult::Count)] = {};
  for (size_t i = 0; i < checkCount; i++) {
    const CheckRecord& record = checkRecords[i];
    logLine(TEXT_CHECK_LINE, CHECK_RESULT_LABELS[static_cast<size_t>(record.result)],
            record.description);
    resultCounts[static_cast<size_t>(record.result)]++;
  }
  logLine(TEXT_SUMMARY_COUNTS, resultCounts[static_cast<size_t>(CheckResult::Passed)],
          resultCounts[static_cast<size_t>(CheckResult::Warning)],
          resultCounts[static_cast<size_t>(CheckResult::Failed)]);
}
