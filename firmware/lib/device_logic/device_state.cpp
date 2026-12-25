#include "device_state.h"

#include <stddef.h>

namespace {

// Sıra DeviceState ile aynıdır.
constexpr const char* DEVICE_STATE_WIRE_NAMES[] = {"calibrating", "normal", "warning", "alarm"};
static_assert(sizeof(DEVICE_STATE_WIRE_NAMES) / sizeof(DEVICE_STATE_WIRE_NAMES[0]) ==
                  static_cast<size_t>(DeviceState::Count),
              "DEVICE_STATE_WIRE_NAMES, DeviceState ile aynı sayıda olmalı");

// Sıra SensorChannel ile aynıdır.
constexpr const char* SENSOR_CHANNEL_WIRE_NAMES[] = {"vibration", "current", "temperature"};
static_assert(sizeof(SENSOR_CHANNEL_WIRE_NAMES) / sizeof(SENSOR_CHANNEL_WIRE_NAMES[0]) ==
                  static_cast<size_t>(SensorChannel::Count),
              "SENSOR_CHANNEL_WIRE_NAMES, SensorChannel ile aynı sayıda olmalı");

}  // namespace

const char* deviceStateWireName(DeviceState state) {
  size_t index = static_cast<size_t>(state);
  if (index >= static_cast<size_t>(DeviceState::Count)) index = static_cast<size_t>(DeviceState::Normal);
  return DEVICE_STATE_WIRE_NAMES[index];
}

DeviceState determineDeviceState(bool calibrating, bool anyAlarmActive, bool anyLastSampleAbove) {
  if (calibrating) return DeviceState::Calibrating;
  if (anyAlarmActive) return DeviceState::Alarm;
  if (anyLastSampleAbove) return DeviceState::Warning;
  return DeviceState::Normal;
}

const char* sensorChannelWireName(SensorChannel channel) {
  size_t index = static_cast<size_t>(channel);
  if (index >= static_cast<size_t>(SensorChannel::Count)) index = 0;
  return SENSOR_CHANNEL_WIRE_NAMES[index];
}
