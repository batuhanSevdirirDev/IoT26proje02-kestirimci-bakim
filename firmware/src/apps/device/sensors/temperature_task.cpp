#include "temperature_task.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <math.h>

#include "../device_config.h"
#include "scenario_clock.h"
#include "sources.h"

namespace {

constexpr char TEMPERATURE_TASK_NAME[] = "temperature";

// latestReading iki görev arasında paylaşılır. Yapı küçük olduğu için okuma ve yazma kısa bir
// kritik bölgede yapılır; kritik bölge kesmeleri de kapatarak yarım yazılmış bir değerin
// okunmasını önler.
portMUX_TYPE latestReadingLock = portMUX_INITIALIZER_UNLOCKED;
SensorReading latestReading = {NAN, SensorStatus::NotStarted};

void storeReading(const SensorReading& reading) {
  taskENTER_CRITICAL(&latestReadingLock);
  latestReading = reading;
  taskEXIT_CRITICAL(&latestReadingLock);
}

void temperatureTask(void*) {
  TemperatureSource& source = temperatureSource();
  const TickType_t period = pdMS_TO_TICKS(TEMPERATURE_READ_INTERVAL_MS);
  TickType_t lastWakeTick = xTaskGetTickCount();

  for (;;) {
    SensorReading reading = source.read(scenarioClockElapsedMs(millis()));
    // Sunucunun kabul ettiği aralığın dışındaki değer geçersiz sayılır.
    bool outOfRange = !isfinite(reading.value) || reading.value < TEMPERATURE_VALID_MINIMUM_C ||
                      reading.value > TEMPERATURE_VALID_MAXIMUM_C;
    if (reading.status == SensorStatus::Ok && outOfRange) reading.status = SensorStatus::OutOfRange;
    storeReading(reading);
    vTaskDelayUntil(&lastWakeTick, period);
  }
}

}  // namespace

bool temperatureTaskStart() {
  BaseType_t created =
      xTaskCreatePinnedToCore(temperatureTask, TEMPERATURE_TASK_NAME, TEMPERATURE_TASK_STACK_BYTES,
                              nullptr, TEMPERATURE_TASK_PRIORITY, nullptr, APP_TASK_CORE);
  return created == pdPASS;
}

SensorReading latestTemperatureReading() {
  taskENTER_CRITICAL(&latestReadingLock);
  SensorReading reading = latestReading;
  taskEXIT_CRITICAL(&latestReadingLock);
  return reading;
}
