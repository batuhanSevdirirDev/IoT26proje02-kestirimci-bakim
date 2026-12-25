// IoT26proje02 fan ve titreşim testi (derleme hedefi: fan_vibration_test).
// Kart açılınca test kendiliğinden başlar. Test bitince fan kapalıyken her saniye titreşim
// ölçülüp yazdırılır. Testi yeniden çalıştırmak için RST düğmesine basılır.

#include <Arduino.h>

#include "config.h"
#include "fan.h"
#include "fan_vibration_test.h"
#include "i2c_util.h"
#include "log.h"
#include "pins.h"
#include "relays.h"
#include "texts.h"

namespace {
bool testCompleted = false;
}  // namespace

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
  testCompleted = runFanVibrationTest();
}

void loop() {
  if (!testCompleted) return;
  // Ölçüm 1 saniye sürdüğü için ayrıca beklemeye gerek yoktur.
  printFanVibrationMonitorLine();
}
