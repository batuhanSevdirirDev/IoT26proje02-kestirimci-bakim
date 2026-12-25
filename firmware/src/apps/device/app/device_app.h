#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <stdint.h>

#include "calibration_math.h"

// Ana döngünün işleri: ölçümleri izleme mantığına vermek, alarm olaylarını ve telemetriyi üretmek,
// komutları uygulamak, fanı ve LED'leri sürmek, mesajları doğru sırayla göndermek.
// Cihazın durumunun tek sahibi ana döngüdür: kalibrasyon, eşik dedektörleri, alarm kuyruğu,
// telemetri saklama kuyruğu, fan denetleyicisi ve LED'ler yalnızca buradan değiştirilir.

// Açılışta kalıcı ayarlardan okunan değerler.
struct BootSettings {
  bool hasStoredCalibration;
  CalibrationSet storedCalibration;
  float temperatureThresholdC;
  uint8_t pwmPercent;
};

// setup içinden bir kez çağrılır. Ölçümler measurementQueue kuyruğundan okunur.
void deviceAppBegin(const BootSettings& settings, QueueHandle_t measurementQueue);

// Arduino loop her turda çağırır. Ölçüm kuyruğunu en fazla LOOP_IDLE_WAIT_MS bekler; başka hiçbir
// yerde beklemez.
void deviceAppLoopOnce();
