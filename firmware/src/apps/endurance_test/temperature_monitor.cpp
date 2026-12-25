#include "temperature_monitor.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <math.h>

#include "config.h"
#include "max31865.h"
#include "pt100_math.h"

namespace {

constexpr char TASK_NAME[] = "pt100";
constexpr uint32_t TASK_STACK_BYTES = 4096;
constexpr uint32_t TASK_PRIORITY = 1;
constexpr int TASK_CORE = 0;

// snapshot iki görev arasında paylaşılır; okuma ve yazma kısa bir kritik bölgede yapılır.
portMUX_TYPE snapshotLock = portMUX_INITIALIZER_UNLOCKED;
TemperatureSnapshot snapshot = {false, NAN, 0, 0, 0, 0.0f, -INFINITY};

void readAndStore() {
  Max31865Sample sample = max31865Read();
  bool valid = sample.faultCheckCompleted && sample.faults == 0 && sample.code > 0 &&
               sample.code < MAX31865_CODE_MAXIMUM;
  float celsius = NAN;
  if (valid) {
    celsius = pt100OhmsToCelsius(max31865CodeToOhms(sample.code, MAX31865_RREF_PT100_BOARD_OHM),
                                 PT100_NOMINAL_OHM);
  }

  taskENTER_CRITICAL(&snapshotLock);
  if (valid) {
    if (snapshot.valid) {
      float step = fabsf(celsius - snapshot.celsius);
      if (step > snapshot.largestStep) snapshot.largestStep = step;
    }
    if (celsius > snapshot.highest) snapshot.highest = celsius;
  } else {
    snapshot.invalidCount++;
  }
  snapshot.valid = valid;
  snapshot.celsius = celsius;
  snapshot.faults = sample.faults;
  snapshot.readCount++;
  taskEXIT_CRITICAL(&snapshotLock);
}

void monitorTask(void*) {
  TickType_t lastWakeTick = xTaskGetTickCount();
  for (;;) {
    vTaskDelayUntil(&lastWakeTick, pdMS_TO_TICKS(ENDURANCE_TEMPERATURE_INTERVAL_MS));
    readAndStore();
  }
}

}  // namespace

bool temperatureMonitorStart() {
  if (!max31865CheckLink().ok) return false;
  readAndStore();
  if (!temperatureMonitorSnapshot().valid) return false;
  return xTaskCreatePinnedToCore(monitorTask, TASK_NAME, TASK_STACK_BYTES, nullptr, TASK_PRIORITY,
                                 nullptr, TASK_CORE) == pdPASS;
}

TemperatureSnapshot temperatureMonitorSnapshot() {
  taskENTER_CRITICAL(&snapshotLock);
  TemperatureSnapshot copy = snapshot;
  taskEXIT_CRITICAL(&snapshotLock);
  return copy;
}
