#pragma once

// Seri ekrana biçimli bir satır yazar ve satırı bitirir. Biçim printf ile aynıdır.
// Bütün seri ekran çıktısı bu işlevden geçer.
void logLine(const char* format, ...) __attribute__((format(printf, 1, 2)));
