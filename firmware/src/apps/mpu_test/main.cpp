// IoT26proje02 MPU-6050 doğrulama testi (derleme hedefi: mpu_test).
// Kart açılınca test kendiliğinden başlar. Test bitince her saniye titreşim ölçülüp yazdırılır.
// Testi yeniden çalıştırmak için RST düğmesine basılır.

#include <Arduino.h>

#include "config.h"
#include "fan.h"
#include "i2c_util.h"
#include "log.h"
#include "mpu_validation_test.h"
#include "pins.h"
#include "relays.h"
#include "texts.h"

namespace {
bool mpuReady = false;
}  // namespace

void setup() {
  // Röleler ve fan pinleri seri ekrandan bile önce kapatılır. Fan bu testte bağlı olmasa da
  // pinler açılışta belirsiz kalmasın diye LOW yapılır.
  relaysBegin();
  fanBegin();

  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_START_DELAY_MS);
  logLine(TEXT_RELAYS_OFF, static_cast<unsigned>(RELAY_COUNT));

  if (!i2cBegin()) {
    logLine(TEXT_I2C_BEGIN_FAILED);
    return;
  }
  mpuReady = runMpuValidationTest();
}

void loop() {
  if (!mpuReady) return;
  // Ölçüm 1 saniye sürdüğü için ayrıca beklemeye gerek yoktur.
  printMpuMonitorLine();
}
