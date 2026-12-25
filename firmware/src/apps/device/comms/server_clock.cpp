#include "server_clock.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <sys/time.h>
#include <time.h>

#include <atomic>

#include "../device_config.h"
#include "../texts.h"
#include "http_date.h"
#include "log.h"
#include "network_link.h"

namespace {

constexpr char DATE_HEADER_NAME[] = "Date";
constexpr int64_t MILLISECONDS_PER_SECOND = 1000;
constexpr int64_t MICROSECONDS_PER_MILLISECOND = 1000;
// "2026-12-20 19:06:23" ve '\0'.
constexpr size_t UTC_TEXT_SIZE = 20;

std::atomic<bool> clockSynced{false};
std::atomic<int32_t> lastCorrectionMs{0};

int64_t systemEpochMillis() {
  struct timeval now;
  gettimeofday(&now, nullptr);
  return static_cast<int64_t>(now.tv_sec) * MILLISECONDS_PER_SECOND +
         static_cast<int64_t>(now.tv_usec) / MICROSECONDS_PER_MILLISECOND;
}

void setSystemEpochMillis(int64_t epochMs) {
  struct timeval value;
  value.tv_sec = static_cast<time_t>(epochMs / MILLISECONDS_PER_SECOND);
  value.tv_usec = static_cast<suseconds_t>((epochMs % MILLISECONDS_PER_SECOND) * MICROSECONDS_PER_MILLISECOND);
  settimeofday(&value, nullptr);
}

int32_t clampToInt32(int64_t value) {
  if (value > INT32_MAX) return INT32_MAX;
  if (value < INT32_MIN) return INT32_MIN;
  return static_cast<int32_t>(value);
}

void formatUtc(int64_t epochMs, char* buffer, size_t size) {
  time_t seconds = static_cast<time_t>(epochMs / MILLISECONDS_PER_SECOND);
  struct tm parts;
  gmtime_r(&seconds, &parts);
  strftime(buffer, size, "%Y-%m-%d %H:%M:%S", &parts);
}

}  // namespace

bool serverClockSync(uint32_t serverAddress) {
  char host[IPV4_TEXT_SIZE];
  formatIpv4(serverAddress, host, sizeof(host));

  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(CLOCK_HTTP_TIMEOUT_MS);
  http.setTimeout(CLOCK_HTTP_TIMEOUT_MS);
  if (!http.begin(client, host, SERVER_HTTP_PORT, CLOCK_HTTP_PATH)) {
    logLine(TEXT_CLOCK_REQUEST_FAILED, host, static_cast<unsigned>(SERVER_HTTP_PORT), 0);
    return false;
  }

  // Kütüphane yanıt başlıklarından yalnızca istenenleri saklar; Date başlığı istenir.
  const char* headerNames[] = {DATE_HEADER_NAME};
  http.collectHeaders(headerNames, 1);

  // İsteğin gönderildiği ve yanıtın geldiği an ölçülür. Yanıtın yolda geçirdiği süre, toplam
  // sürenin yarısı olarak tahmin edilir.
  uint32_t requestStartMs = millis();
  int statusCode = http.GET();
  uint32_t roundTripMs = millis() - requestStartMs;

  // Sunucu her yanıta Date başlığı koyar; 404 gibi bir yanıt da saat için yeterlidir.
  // Sıfır ya da eksi kod, yanıt hiç alınamadı demektir.
  if (statusCode <= 0) {
    logLine(TEXT_CLOCK_REQUEST_FAILED, host, static_cast<unsigned>(SERVER_HTTP_PORT), statusCode);
    http.end();
    return false;
  }

  // Kütüphane başlığı String olarak döndürür. Değer yerel bir değişkende tutulur ve
  // ayrıştırıcıya c_str() ile verilir; String birleştirmesi yapılmaz.
  String dateHeader = http.header(DATE_HEADER_NAME);
  http.end();

  int64_t epochSeconds = 0;
  if (!parseHttpDate(dateHeader.c_str(), epochSeconds)) {
    logLine(TEXT_CLOCK_BAD_DATE, dateHeader.c_str());
    return false;
  }

  int64_t newEpochMs = epochSeconds * MILLISECONDS_PER_SECOND + HTTP_DATE_ROUNDING_MS + roundTripMs / 2;
  bool wasSynced = clockSynced.load();
  int64_t correctionMs = newEpochMs - systemEpochMillis();
  setSystemEpochMillis(newEpochMs);
  clockSynced.store(true);

  char utcText[UTC_TEXT_SIZE];
  formatUtc(newEpochMs, utcText, sizeof(utcText));
  if (wasSynced) {
    lastCorrectionMs.store(clampToInt32(correctionMs));
    logLine(TEXT_CLOCK_RESYNCED, utcText, static_cast<long>(clampToInt32(correctionMs)),
            static_cast<unsigned long>(roundTripMs));
  } else {
    logLine(TEXT_CLOCK_SYNCED, utcText, static_cast<unsigned long>(roundTripMs));
  }
  return true;
}

int64_t epochMillisOrZero() {
  if (!clockSynced.load()) return 0;
  int64_t epochMs = systemEpochMillis();
  if (epochMs < EARLIEST_TRUSTED_EPOCH_SECONDS * MILLISECONDS_PER_SECOND) return 0;
  return epochMs;
}

bool serverClockIsSynced() {
  return clockSynced.load();
}

int32_t serverClockLastCorrectionMs() {
  return lastCorrectionMs.load();
}
