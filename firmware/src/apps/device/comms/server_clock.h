#pragma once

#include <stdint.h>

// Saatin sunucudan alınması. Demoda internet olmadığı için NTP kullanılmaz; saat, sunucunun HTTP
// yanıtlarındaki Date başlığından alınır ve ESP32'nin sistem saatine yazılır. Saat bir kez
// alındıktan sonra bağlantı kopsa da işlemeye devam eder; yalnızca ESP32 yeniden başlayınca kaybolur.

// Sunucunun GET /api/health yanıtındaki Date başlığından saati alır ve sistem saatini ayarlar.
// Yalnızca sunucu bulma görevi çağırır. İstek en fazla CLOCK_HTTP_TIMEOUT_MS bekler.
// Saat alınamazsa false döner ve sistem saati değişmez.
bool serverClockSync(uint32_t serverAddress);

// Şimdiki an (Unix zamanı, ms). Saat henüz alınmadıysa ya da 1 Ocak 2020'den eskiyse 0 döner;
// sunucu 0 görünce kendi alış zamanını kullanır. Birden fazla görevden çağrılabilir.
int64_t epochMillisOrZero();

bool serverClockIsSynced();

// Son yeniden almada saatin ne kadar düzeltildiği (ms). İlk almada ve hiç alınmadıysa 0'dır.
// Değer ±2^31 ms ile sınırlanır.
int32_t serverClockLastCorrectionMs();
