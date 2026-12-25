#include "device_id.h"

bool isValidDeviceId(const char* deviceId) {
  if (deviceId == nullptr) return false;

  size_t length = 0;
  for (const char* character = deviceId; *character != '\0'; character++) {
    char c = *character;
    bool allowed = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
    if (!allowed) return false;
    length++;
    // Çok uzun bir metnin sonuna kadar okumamak için sınır aşılınca hemen durulur.
    if (length > DEVICE_ID_MAXIMUM_LENGTH) return false;
  }
  return length >= DEVICE_ID_MINIMUM_LENGTH;
}
