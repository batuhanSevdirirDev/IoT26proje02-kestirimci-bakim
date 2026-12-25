#pragma once

#include <stddef.h>
#include <stdint.h>

// MQTT konularının metinleri. Biçim sunucudaki Topics sınıfıyla aynıdır:
// iot26/p02/{cihaz kimliği}/{telemetry|alarm|status|calib|cmd}
enum class TopicKind : uint8_t { Telemetry, Alarm, Status, Calib, Command, Count };

// "iot26/p02/" (10) + kimlik (en fazla 32) + "/" (1) + en uzun son ek "telemetry" (9) + '\0' (1) = 53.
constexpr size_t TOPIC_BUFFER_SIZE = 64;

// Bütün konuların metinlerini cihaz kimliğiyle bir kez üretir. Kimlik sığmazsa false döner.
bool topicsBegin(const char* deviceId);

// Konunun metni. topicsBegin çağrılmadan önce boş metindir.
const char* topicFor(TopicKind kind);
