// IoT26proje02 MAX31865 ve PT100 doğrulama testi (derleme hedefi: pt100_test).
// Kart açılınca test kendiliğinden başlar. Test bitince her saniye sıcaklık yazdırılır.
// Testi yeniden çalıştırmak için RST düğmesine basılır.

#include <Arduino.h>

#include "config.h"
#include "fan.h"
#include "log.h"
#include "max31865.h"
#include "pins.h"
#include "pt100_validation_test.h"
#include "relays.h"

namespace {
bool sensorReady = false;
}  // namespace

void setup() {
  // Röleler ve fan pinleri seri ekrandan bile önce kapatılır.
  relaysBegin();
  fanBegin();

  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_START_DELAY_MS);

  max31865Begin();
  sensorReady = runPt100ValidationTest();
}

void loop() {
  if (sensorReady) printPt100MonitorLine();
  delay(MONITOR_INTERVAL_MS);
}
