#include "payloads.h"

#include <ArduinoJson.h>
#include <math.h>

#include "../device_config.h"
#include "rounding.h"

namespace {

constexpr char EVENT_START[] = "start";
constexpr char EVENT_END[] = "end";

int channelDecimals(SensorChannel channel) {
  switch (channel) {
    case SensorChannel::Vibration:
      return VIBRATION_DECIMALS;
    case SensorChannel::Current:
      return CURRENT_DECIMALS;
    case SensorChannel::Temperature:
    case SensorChannel::Count:
      break;
  }
  return TEMPERATURE_DECIMALS;
}

bool isFaulty(const TelemetryRecord& record, SensorChannel channel) {
  return (record.sensorFaultBits & (1u << static_cast<uint8_t>(channel))) != 0;
}

// Belge sığıyorsa buffer'a yazar. Sonda '\0' için yer kalmalı; sığmayan mesaj kesik gönderilmez.
size_t serialize(const JsonDocument& document, char* buffer, size_t size) {
  size_t length = measureJson(document);
  if (length == 0 || length >= size) return 0;
  return serializeJson(document, buffer, size);
}

}  // namespace

size_t buildTelemetryJson(const TelemetryRecord& record, char* buffer, size_t size) {
  bool vibrationFaulty = isFaulty(record, SensorChannel::Vibration);
  bool currentFaulty = isFaulty(record, SensorChannel::Current);
  bool temperatureFaulty = isFaulty(record, SensorChannel::Temperature);
  // Arızalı olmayan her kanalın değeri sonlu bir sayı olmalıdır.
  if (!vibrationFaulty && !isfinite(record.vibrationRmsG)) return 0;
  if (!currentFaulty && !isfinite(record.currentMa)) return 0;
  if (!temperatureFaulty && !isfinite(record.temperatureC)) return 0;

  JsonDocument document;
  document["seq"] = record.seq;
  document["ts"] = record.ts;
  if (!vibrationFaulty) document["vib_rms_g"] = roundToDecimals(record.vibrationRmsG, VIBRATION_DECIMALS);
  if (!currentFaulty) document["current_ma"] = roundToDecimals(record.currentMa, CURRENT_DECIMALS);
  if (!temperatureFaulty) document["temp_c"] = roundToDecimals(record.temperatureC, TEMPERATURE_DECIMALS);
  document["pwm"] = static_cast<unsigned>(record.pwmPercent);
  document["state"] = deviceStateWireName(record.state);

  // Arıza yoksa alan hiç yazılmaz.
  if (vibrationFaulty || currentFaulty || temperatureFaulty) {
    JsonArray faults = document["sensor_faults"].to<JsonArray>();
    if (vibrationFaulty) faults.add(sensorChannelWireName(SensorChannel::Vibration));
    if (currentFaulty) faults.add(sensorChannelWireName(SensorChannel::Current));
    if (temperatureFaulty) faults.add(sensorChannelWireName(SensorChannel::Temperature));
  }
  return serialize(document, buffer, size);
}

size_t buildAlarmJson(const AlarmMessage& message, char* buffer, size_t size) {
  if (!isfinite(message.value) || !isfinite(message.threshold)) return 0;

  int decimals = channelDecimals(message.channel);
  JsonDocument document;
  document["ts"] = message.ts;
  document["type"] = sensorChannelWireName(message.channel);
  document["event"] = message.isStart ? EVENT_START : EVENT_END;
  document["value"] = roundToDecimals(message.value, decimals);
  document["threshold"] = roundToDecimals(message.threshold, decimals);
  return serialize(document, buffer, size);
}

size_t buildCalibJson(int64_t ts, const CalibrationSet& calibration, double temperatureThresholdC,
                      char* buffer, size_t size) {
  const ChannelCalibration& vibration = calibration.vibration;
  const ChannelCalibration& current = calibration.current;
  bool finite = isfinite(vibration.mean) && isfinite(vibration.standardDeviation) &&
                isfinite(vibration.threshold) && isfinite(current.mean) &&
                isfinite(current.standardDeviation) && isfinite(current.threshold) &&
                isfinite(temperatureThresholdC);
  if (!finite) return 0;

  // Kalibrasyon değerleri hesaplanırken yuvarlandı; burada aynen yazılır.
  JsonDocument document;
  document["ts"] = ts;
  JsonObject vibrationObject = document["vib"].to<JsonObject>();
  vibrationObject["mean"] = vibration.mean;
  vibrationObject["std"] = vibration.standardDeviation;
  vibrationObject["threshold"] = vibration.threshold;
  JsonObject currentObject = document["current"].to<JsonObject>();
  currentObject["mean"] = current.mean;
  currentObject["std"] = current.standardDeviation;
  currentObject["threshold"] = current.threshold;
  JsonObject temperatureObject = document["temp"].to<JsonObject>();
  temperatureObject["threshold"] = temperatureThresholdC;
  return serialize(document, buffer, size);
}
