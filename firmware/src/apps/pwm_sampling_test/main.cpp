// IoT26proje02 PWM ve akım örnekleme deneyi (derleme hedefi: pwm_sampling_test).
// Kart açılınca deney kendiliğinden başlar ve yaklaşık 3,5 dakika sürer. Deney bitince fan kapanır.
// Deneyi yeniden çalıştırmak için RST düğmesine basılır.

#include <Arduino.h>

#include "config.h"
#include "current_sensor.h"
#include "fan.h"
#include "log.h"
#include "pins.h"
#include "pwm_sampling_test.h"
#include "relays.h"
#include "texts.h"

void setup() {
  // Röleler ve fan, seri ekrandan bile önce kapatılır.
  relaysBegin();
  fanBegin();

  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_START_DELAY_MS);
  logLine(TEXT_RELAYS_OFF, static_cast<unsigned>(RELAY_COUNT));

  if (!currentSensorBegin()) {
    logLine(TEXT_SENSOR_BEGIN_FAILED);
    return;
  }
  runPwmSamplingExperiment();
}

void loop() {
  delay(1000);
}
