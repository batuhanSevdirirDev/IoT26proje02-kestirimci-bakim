// IoT26proje02 PT100 teşhis testi (derleme hedefi: pt100_noise_test).
// Fan dönerken PT100 okumalarının neden bozulduğunu araştırır. Kart açılınca kendiliğinden başlar,
// yaklaşık 1 dakika sürer ve fanı kapatır. Yeniden çalıştırmak için RST düğmesine basılır.

#include <Arduino.h>

#include "config.h"
#include "fan.h"
#include "max31865.h"
#include "noise_test.h"
#include "relays.h"

void setup() {
  // Röleler ve fan, seri ekrandan bile önce kapatılır.
  relaysBegin();
  fanBegin();
  Serial.begin(SERIAL_BAUD_RATE);
  delay(SERIAL_START_DELAY_MS);
  max31865Begin();
  runNoiseTest();
}

void loop() {
  delay(1000);
}
