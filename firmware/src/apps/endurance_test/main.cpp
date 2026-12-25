// IoT26proje02 uzun süreli test (derleme hedefi: endurance_test).
// Kart açılınca test kendiliğinden başlar ve yaklaşık 66 dakika sürer. Test bitince fan kapanır
// ve kart bekler. Testi yeniden çalıştırmak için RST düğmesine basılır.

#include <Arduino.h>

#include "config.h"
#include "current_sensor.h"
#include "endurance_test.h"
#include "fan.h"
#include "i2c_util.h"
#include "log.h"
#include "max31865.h"
#include "pins.h"
#include "relays.h"
#include "texts.h"

void setup() {
  // Röleler ve fan, seri ekrandan bile önce kapatılır. Açılışta pinler belirsiz kalırsa
  // röleler çekebilir ya da fan dönebilir.
  relaysBegin();
  fanBegin();

  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_START_DELAY_MS);
  logLine(TEXT_RELAYS_OFF, static_cast<unsigned>(RELAY_COUNT));

  if (!i2cBegin()) {
    logLine(TEXT_I2C_BEGIN_FAILED);
    return;
  }
  if (!currentSensorBegin()) {
    logLine(TEXT_SENSOR_BEGIN_FAILED);
    return;
  }
  max31865Begin();
  runEnduranceTest();
}

void loop() {
  // Test setup içinde çalışır ve biter. Sonrasında yapılacak bir şey yoktur.
  delay(1000);
}
