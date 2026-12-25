#pragma once

#include <stddef.h>

// Cihaz kimliğinin kuralı sunucudakiyle aynıdır: yalnızca küçük harf, rakam ve tire içerir,
// 3 ile 32 karakter arasındadır. Sunucu bu kurala uymayan bir kimliğin hiçbir mesajını işlemez.
constexpr size_t DEVICE_ID_MINIMUM_LENGTH = 3;
constexpr size_t DEVICE_ID_MAXIMUM_LENGTH = 32;

// Kimlik kurala uyuyorsa true döner. nullptr verilirse false döner.
bool isValidDeviceId(const char* deviceId);
