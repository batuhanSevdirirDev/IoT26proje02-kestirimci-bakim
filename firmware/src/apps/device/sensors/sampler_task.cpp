#include "sampler_task.h"

#include <Arduino.h>
#include <esp_timer.h>

#include <atomic>

#include "../comms/server_clock.h"
#include "../control/fan_controller.h"
#include "../device_config.h"
#include "scenario_clock.h"
#include "sensor_types.h"
#include "sources.h"
#include "temperature_task.h"

namespace {

constexpr char SAMPLER_TASK_NAME[] = "sampler";

QueueHandle_t outputQueue = nullptr;
std::atomic<uint32_t> droppedMeasurements{0};
std::atomic<uint32_t> lateTicks{0};
std::atomic<uint32_t> longestTickIntervalUs{0};

void recordTickInterval(uint32_t intervalUs) {
  uint32_t longest = longestTickIntervalUs.load();
  if (intervalUs > longest) longestTickIntervalUs.store(intervalUs);
}

void samplerTask(void*) {
  WindowedSource& vibration = vibrationSource();
  WindowedSource& current = currentSource();

  const TickType_t period = pdMS_TO_TICKS(SAMPLE_TICK_MS);
  TickType_t lastWakeTick = xTaskGetTickCount();
  int64_t previousWakeUs = 0;
  uint32_t ticksInWindow = 0;
  uint16_t lateTicksInWindow = 0;
  uint32_t windowIndex = 0;

  for (;;) {
    // vTaskDelayUntil, bir önceki uyanıştan tam period sonra uyandırır. Beklerken işlemci
    // başka görevlere geçer; mevcut ölçüm işlevlerindeki gibi işlemci meşgul edilerek beklenmez.
    vTaskDelayUntil(&lastWakeTick, period);

    int64_t nowUs = esp_timer_get_time();
    if (previousWakeUs != 0) {
      uint32_t intervalUs = static_cast<uint32_t>(nowUs - previousWakeUs);
      recordTickInterval(intervalUs);
      if (intervalUs > LATE_TICK_LIMIT_US) {
        lateTicksInWindow++;
        lateTicks.fetch_add(1);
      }
    }
    previousWakeUs = nowUs;

    vibration.sampleTick();
    current.sampleTick();

    ticksInWindow++;
    if (ticksInWindow < TICKS_PER_WINDOW) continue;
    ticksInWindow = 0;

    uint32_t elapsedMs = scenarioClockElapsedMs(millis());
    Measurement measurement;
    measurement.windowIndex = windowIndex++;
    measurement.windowEndEpochMs = epochMillisOrZero();
    measurement.vibrationRmsG = vibration.finishWindow(elapsedMs);
    measurement.currentMa = current.finishWindow(elapsedMs);
    measurement.temperatureC = latestTemperatureReading();
    measurement.pwmPercent = fanAppliedPercent();
    measurement.lateTickCount = lateTicksInWindow;
    lateTicksInWindow = 0;

    // Kuyruk doluysa beklenmez; ölçüm atılır. Beklemek bir sonraki pencerenin ritmini bozardı.
    if (xQueueSend(outputQueue, &measurement, 0) != pdTRUE) droppedMeasurements.fetch_add(1);
  }
}

}  // namespace

bool samplerTaskStart(QueueHandle_t measurementQueue) {
  outputQueue = measurementQueue;
  BaseType_t created = xTaskCreatePinnedToCore(samplerTask, SAMPLER_TASK_NAME, SAMPLER_TASK_STACK_BYTES,
                                               nullptr, SAMPLER_TASK_PRIORITY, nullptr, APP_TASK_CORE);
  return created == pdPASS;
}

uint32_t samplerDroppedMeasurementCount() {
  return droppedMeasurements.load();
}

uint32_t samplerLateTickCount() {
  return lateTicks.load();
}

uint32_t samplerTakeLongestTickIntervalUs() {
  return longestTickIntervalUs.exchange(0);
}
