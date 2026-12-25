#include "log.h"

#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>

namespace {
// Bir satırın en fazla uzunluğu. Daha uzun satırların sonu kesilir.
constexpr size_t LOG_LINE_BUFFER_SIZE = 256;
// Satır sonu karakterleri: "\r\n".
constexpr size_t LINE_END_LENGTH = 2;
}  // namespace

void logLine(const char* format, ...) {
  // Satır sonu da aynı diziye eklenir ve satır tek bir Serial.write çağrısıyla yazılır.
  // Serial.write bir satırı yazarken UART'ı kilitler. Böylece farklı görevlerden aynı anda
  // yazılan satırlar birbirine karışmaz. Serial.println ise metni ve satır sonunu iki ayrı
  // çağrıyla yazar; iki çağrının arasına başka bir görevin satırı girebilir.
  char buffer[LOG_LINE_BUFFER_SIZE + LINE_END_LENGTH];
  va_list arguments;
  va_start(arguments, format);
  int written = vsnprintf(buffer, LOG_LINE_BUFFER_SIZE, format, arguments);
  va_end(arguments);

  // vsnprintf, sığmayan satırda yazmak istediği uzunluğu döndürür. Yazılan kısım dizinin sonuna kadardır.
  size_t length = 0;
  if (written > 0) {
    length = static_cast<size_t>(written);
    if (length > LOG_LINE_BUFFER_SIZE - 1) length = LOG_LINE_BUFFER_SIZE - 1;
  }
  buffer[length++] = '\r';
  buffer[length++] = '\n';
  Serial.write(reinterpret_cast<const uint8_t*>(buffer), length);
}
