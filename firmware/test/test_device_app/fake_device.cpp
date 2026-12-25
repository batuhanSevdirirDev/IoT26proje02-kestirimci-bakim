#include "fake_device.h"

#include <Arduino.h>
#include <Wire.h>
#include <freertos/queue.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../../src/apps/device/app/settings_store.h"
#include "../../src/apps/device/comms/broker_discovery.h"
#include "../../src/apps/device/comms/mqtt_link.h"
#include "../../src/apps/device/comms/network_link.h"
#include "../../src/apps/device/comms/server_clock.h"
#include "../../src/apps/device/device_config.h"
#include "../../src/apps/device/sensors/sampler_task.h"
#include "../../src/apps/device/sensors/scenario_clock.h"
#include "current_sensor.h"
#include "i2c_util.h"
#include "log.h"
#include "max31865.h"
#include "mpu6050_raw.h"

FakeDevice fake;
FakeEsp ESP;
FakeWire Wire;

namespace {

// MPU-6500'ün açılış değeri: uyanık, ivme aralığı ±2 g.
constexpr uint8_t MPU6500_POWER_ON_PWR_MGMT_1 = 0x01;
constexpr double LSB_PER_G_AT_2G = 16384.0;
constexpr double LSB_PER_G_AT_4G = 8192.0;

// Yayın görevinin ana döngüye bildirdiği sonuçlar ve broker onayları.
std::deque<PublishResult> publishResults;
std::deque<int> acknowledgements;
int nextMessageId = 1;

double pendingMillivoltFraction = 0.0;
bool scenarioClockRunning = false;

// Çip, ivmeyi o an ayarlı olduğu aralığa göre ham sayıya çevirir. Ayar kaybolduysa aralık ±2 g'dir ve
// aynı titreşim iki kat büyük sayı verir; gerçek çipte de böyledir.
void writeAccelerationRegisters() {
  static bool positive = false;
  positive = !positive;
  double lsbPerG = fake.mpuRegisters[MPU6050_REGISTER_ACCEL_CONFIG] == MPU6050_ACCEL_CONFIG_4G
                       ? LSB_PER_G_AT_4G
                       : LSB_PER_G_AT_2G;
  // X ekseni ortalamanın iki yanında eşit gidip gelir; standart sapması tam olarak vibrationG olur.
  // Z ekseninde yerçekimi vardır.
  int16_t axes[3] = {static_cast<int16_t>(lround((positive ? 1 : -1) * fake.vibrationG * lsbPerG)), 0,
                     static_cast<int16_t>(lsbPerG - 1)};
  for (int axis = 0; axis < 3; axis++) {
    uint16_t raw = static_cast<uint16_t>(axes[axis]);
    fake.mpuRegisters[MPU6050_REGISTER_DATA_START + 2 * axis] = static_cast<uint8_t>(raw >> 8);
    fake.mpuRegisters[MPU6050_REGISTER_DATA_START + 2 * axis + 1] = static_cast<uint8_t>(raw & 0xFF);
  }
}

}  // namespace

FakeDevice::FakeDevice() {
  powerCycleMpu();
}

void FakeDevice::powerCycleMpu() {
  memset(mpuRegisters, 0, sizeof(mpuRegisters));
  mpuRegisters[MPU6050_REGISTER_WHO_AM_I] = MPU6050_WHO_AM_I_MPU6500;
  mpuRegisters[MPU6050_REGISTER_PWR_MGMT_1] = MPU6500_POWER_ON_PWR_MGMT_1;
}

// ---------------------------------------------------------------------------------------------
// Arduino ve FreeRTOS
// ---------------------------------------------------------------------------------------------

uint32_t millis() {
  return fake.nowMs;
}

void delay(uint32_t milliseconds) {
  fake.nowMs += milliseconds;
}

uint32_t analogReadMilliVolts(uint8_t /*pin*/) {
  if (!fake.currentWireConnected) return static_cast<uint32_t>(lround(fake.floatingPinMillivolts));

  double exact = fake.currentZeroMillivolts +
                 CURRENT_SENSOR_POLARITY * fake.currentMa * ACS712_MILLIVOLTS_PER_AMP / 1000.0;
  // Gerçek işlev tam sayı döndürür ve gürültü sayesinde ortalama ara değerleri de verir. Burada kesirli
  // kısım biriktirilir; böylece örneklerin ortalaması tam değere eşit olur.
  double withCarry = exact + pendingMillivoltFraction;
  double whole = floor(withCarry);
  pendingMillivoltFraction = withCarry - whole;
  return static_cast<uint32_t>(whole);
}

BaseType_t xQueueReceive(QueueHandle_t /*queue*/, void* item, TickType_t waitTicks) {
  if (waitTicks > 0 && fake.duringNextQueueWait) {
    std::function<void()> action = fake.duringNextQueueWait;
    fake.duringNextQueueWait = nullptr;
    action();
  }
  if (fake.measurements.empty()) return pdFALSE;
  *static_cast<Measurement*>(item) = fake.measurements.front();
  fake.measurements.pop_front();
  return pdTRUE;
}

void logLine(const char* format, ...) {
  char line[512];
  va_list arguments;
  va_start(arguments, format);
  vsnprintf(line, sizeof(line), format, arguments);
  va_end(arguments);
  fake.logLines.push_back(line);
}

// ---------------------------------------------------------------------------------------------
// Titreşim sensörü
// ---------------------------------------------------------------------------------------------

void FakeWire::beginTransmission(uint8_t /*address*/) {
  writtenCount_ = 0;
}

size_t FakeWire::write(uint8_t value) {
  // İlk bayt register adresi, ikinci bayt yazılacak değerdir.
  if (writtenCount_ == 0) registerAddress_ = value;
  if (writtenCount_ == 1) writtenValue_ = value;
  writtenCount_++;
  return 1;
}

uint8_t FakeWire::endTransmission(bool sendStop) {
  if (!sendStop) return 0;
  if (!fake.mpuConnected) return 2;
  if (writtenCount_ == 2) fake.mpuRegisters[registerAddress_] = writtenValue_;
  return 0;
}

uint8_t FakeWire::requestFrom(int /*address*/, int count) {
  readIndex_ = 0;
  if (!fake.mpuConnected) return 0;
  if (registerAddress_ == MPU6050_REGISTER_DATA_START) writeAccelerationRegisters();
  memcpy(readBuffer_, &fake.mpuRegisters[registerAddress_], static_cast<size_t>(count));
  return static_cast<uint8_t>(count);
}

int FakeWire::read() {
  return readBuffer_[readIndex_++];
}

bool i2cBegin() {
  return true;
}

void i2cRecover() {
  delay(10);
}

// ---------------------------------------------------------------------------------------------
// Akım sensörü
// ---------------------------------------------------------------------------------------------

bool currentSensorBegin() {
  return true;
}

void currentSensorMeasureMillivolts(RunningStats& stats, uint32_t sampleCount, uint32_t /*intervalUs*/) {
  // Gerçekte bu ölçüm yalnız fan dururken, akım yokken yapılır.
  stats.reset();
  for (uint32_t i = 0; i < sampleCount; i++) stats.add(fake.currentZeroMillivolts);
}

void currentSensorSetZeroMillivolts(float /*zeroMillivolts*/) {}

// ---------------------------------------------------------------------------------------------
// Sıcaklık sensörü
// ---------------------------------------------------------------------------------------------

void max31865Begin() {}

Max31865LinkResult max31865CheckLink() {
  Max31865LinkResult result = {};
  result.ok = fake.max31865Connected;
  return result;
}

Max31865Sample max31865Read() {
  fake.temperatureReadCount++;
  Max31865Sample sample = {};
  if (!fake.max31865Connected) return sample;

  sample.faultCheckCompleted = true;
  sample.settingsIntact = true;
  if (fake.corruptedTemperatureReads > 0) {
    // Çipe yazılan eşikler bozuk gitti: ölçüm eşiği aşmış görünür ve çip yanlışlıkla arıza bildirir.
    fake.corruptedTemperatureReads--;
    sample.settingsIntact = false;
    sample.faults = MAX31865_FAULT_HIGH_THRESHOLD;
  }
  if (fake.pt100WireBroken) {
    sample.faults = MAX31865_FAULT_HIGH_THRESHOLD;
    sample.code = MAX31865_CODE_MAXIMUM;
    return sample;
  }
  double t = fake.temperatureC;
  double ohms = PT100_NOMINAL_OHM * (1.0 + 3.9083e-3 * t - 5.775e-7 * t * t);
  sample.code = static_cast<uint16_t>(lround(ohms / MAX31865_RREF_OHM * 32768.0));
  return sample;
}

// ---------------------------------------------------------------------------------------------
// MQTT, saat, ağ ve kalıcı ayarlar
// ---------------------------------------------------------------------------------------------

bool mqttLinkIsConnected() {
  return fake.mqttConnected;
}

uint32_t mqttLinkConnectionCount() {
  return fake.mqttConnectionCount;
}

bool mqttLinkSubmit(const OutgoingMessage& message) {
  fake.published.push_back({message.topic, std::string(message.payload, message.length)});
  // Broker alarm olayını hemen onaylar.
  if (message.alarmEventId != 0) {
    publishResults.push_back({message.alarmEventId, nextMessageId});
    if (fake.brokerAcknowledges) acknowledgements.push_back(nextMessageId);
    nextMessageId++;
  }
  return true;
}

bool mqttLinkReceiveCommand(CommandMessage& /*message*/) {
  return false;
}

bool mqttLinkReceiveAcknowledged(int& messageId) {
  if (acknowledgements.empty()) return false;
  messageId = acknowledgements.front();
  acknowledgements.pop_front();
  return true;
}

bool mqttLinkReceivePublishResult(PublishResult& result) {
  if (publishResults.empty()) return false;
  result = publishResults.front();
  publishResults.pop_front();
  return true;
}

MqttLinkCounters mqttLinkCounters() {
  return MqttLinkCounters{};
}

int64_t epochMillisOrZero() {
  return fake.clockStartEpochMs == 0 ? 0 : fake.clockStartEpochMs + fake.nowMs;
}

bool serverClockIsSynced() {
  return fake.clockStartEpochMs != 0;
}

int32_t serverClockLastCorrectionMs() {
  return 0;
}

uint32_t networkLinkStationCount() {
  return 1;
}

void formatIpv4(uint32_t /*address*/, char* buffer, size_t size) {
  snprintf(buffer, size, "-");
}

uint32_t brokerDiscoveryAddress() {
  return 0;
}

void settingsSaveCalibration(const CalibrationSet& /*calibration*/) {}
void settingsSaveTemperatureThreshold(float /*thresholdC*/) {}
void settingsSavePwm(uint8_t /*pwmPercent*/) {}

void scenarioClockStart(uint32_t /*nowMs*/) {
  scenarioClockRunning = true;
}

bool scenarioClockStarted() {
  return scenarioClockRunning;
}

uint32_t samplerDroppedMeasurementCount() {
  return 0;
}

uint32_t samplerLateTickCount() {
  return 0;
}

uint32_t samplerTakeLongestTickIntervalUs() {
  return 0;
}

// ---------------------------------------------------------------------------------------------
// LED
// ---------------------------------------------------------------------------------------------

void statusLedSetDevicePattern(LedPattern pattern) {
  fake.ledPattern = pattern;
}

void statusLedSetLinkPattern(LedPattern /*pattern*/) {}
void statusLedUpdate(uint32_t /*nowMs*/) {}
