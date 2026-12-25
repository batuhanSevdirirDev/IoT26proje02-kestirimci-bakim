#pragma once

#include <stdint.h>

// Cihazın durumu. Telemetrideki state alanına yazılır.
enum class DeviceState : uint8_t { Calibrating, Normal, Warning, Alarm, Count };

// Durumun telemetrideki yazılışı. Sunucu yalnızca bu dört değeri kabul eder.
const char* deviceStateWireName(DeviceState state);

// Cihazın durumunu, sunucu tarafındaki simülatörün CurrentState işleviyle aynı sırayla belirler:
// 1. Kalibrasyon için ölçüm toplanıyorsa "calibrating".
// 2. Herhangi bir kanalda alarm sürüyorsa "alarm".
// 3. Herhangi bir kanalın son ölçümü eşiğin üstündeyse "warning".
// 4. Diğer durumlarda "normal".
DeviceState determineDeviceState(bool calibrating, bool anyAlarmActive, bool anyLastSampleAbove);

// Ölçüm kanalları. Sıra, telemetrideki ve alarm mesajlarındaki kanal sırasıdır.
enum class SensorChannel : uint8_t { Vibration, Current, Temperature, Count };

constexpr uint8_t SENSOR_CHANNEL_COUNT = static_cast<uint8_t>(SensorChannel::Count);

// Kanalın alarm mesajındaki type alanında ve telemetrideki sensor_faults listesinde yazılışı.
// Sunucu alarm mesajında yalnızca bu üç değeri kabul eder.
const char* sensorChannelWireName(SensorChannel channel);
