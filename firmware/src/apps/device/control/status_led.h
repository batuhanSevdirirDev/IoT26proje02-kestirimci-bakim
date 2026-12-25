#pragma once

#include <stdint.h>

// LED gösterimleri. LED'ler yalnızca ana döngüden, millis() ile zamanlanarak sürülür; delay
// kullanılmaz. Ana döngü her turda statusLedUpdate çağırır.
//
// Kart üstü LED (GPIO23) cihazın durumunu gösterir. Bu gösterim ağdan bağımsızdır; Wi-Fi ya da
// broker yokken de alarm LED'de görünür.
// Harici LED (GPIO4) takılıysa (LINK_LED_INSTALLED) bağlantının durumunu gösterir.
enum class LedPattern : uint8_t {
  Off,
  On,
  // 500 ms yanık, 500 ms sönük: kalibrasyon.
  SlowBlink,
  // 150 ms yanık, 150 ms sönük: uyarı.
  FastBlink,
  // 2 saniyede bir iki kısa yanma: bir sensör geçersiz okuma veriyor.
  DoubleBlink,
  // 50 ms yanık, 50 ms sönük: açılış hatası.
  BootError,
  // 1 saniye aralıkla yanıp sönme: ağa cihaz bağlı ama MQTT bağlı değil.
  LinkBlink,
  Count
};

void statusLedBegin();
void statusLedSetDevicePattern(LedPattern pattern);
void statusLedSetLinkPattern(LedPattern pattern);
void statusLedUpdate(uint32_t nowMs);
