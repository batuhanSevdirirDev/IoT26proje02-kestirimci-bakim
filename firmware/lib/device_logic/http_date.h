#pragma once

#include <stdint.h>

// HTTP yanıtlarındaki Date başlığını 1 Ocak 1970 00:00:00 UTC'den beri geçen saniyeye çevirir.
// Beklenen biçim RFC 1123 biçimidir; ay ve gün adları İngilizcedir. Örnek: "Sun, 20 Dec 2026 19:06:23 GMT"
// Biçim tutmazsa ya da tarih geçersizse (örneğin 30 Şubat) false döner ve epochSeconds değişmez.
bool parseHttpDate(const char* text, int64_t& epochSeconds);

// Takvim tarihinin 1 Ocak 1970'ten kaç gün sonra olduğunu hesaplar. month 1-12, day 1-31.
// Tarihin geçerli olduğunu çağıran yer denetler.
// timegm kullanılmaz, çünkü ESP32'nin C kütüphanesinde bulunmayabilir; mktime da kullanılmaz,
// çünkü sonucu cihazın yerel saat dilimi ayarına bağlıdır.
int64_t daysSinceEpoch(int32_t year, uint32_t month, uint32_t day);
