// IoT26proje02 cihaz yazılımı.
// Şu an yalnız fan modülü (L9110) ile akım sensörü (ACS712) için doğrulama testini çalıştırır.
// Kart açılınca test kendiliğinden başlar. Test bitince fan kapalıyken akım sensörü her saniye
// okunup yazdırılır. Testi yeniden çalıştırmak için RST düğmesine basılır.

#include <Arduino.h>

#include "config.h"
#include "current_sensor.h"
#include "fan.h"
#include "log.h"
#include "pins.h"
#include "relays.h"
#include "texts.h"
#include "validation_test.h"

namespace {
bool currentSensorReady = false;
uint32_t lastMonitorMs = 0;
}  // namespace

void setup() {
  // Röleler ve fan, seri ekrandan bile önce kapatılır. Açılışta pinler belirsiz kalırsa
  // röleler çekebilir ya da fan dönebilir.
  relaysBegin();
  fanBegin();

  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_START_DELAY_MS);
  logLine(TEXT_RELAYS_OFF, static_cast<unsigned>(RELAY_COUNT));

  currentSensorReady = currentSensorBegin();
  if (!currentSensorReady) {
    logLine(TEXT_SENSOR_BEGIN_FAILED, static_cast<unsigned>(PIN_ACS712_OUT));
    return;
  }

  runValidationTest();
  lastMonitorMs = millis();
}

void loop() {
  if (!currentSensorReady) return;
  if (millis() - lastMonitorMs < MONITOR_INTERVAL_MS) return;
  lastMonitorMs = millis();
  printMonitorLine();
}
