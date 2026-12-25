#include "status_led.h"

#include <Arduino.h>

#include "../device_config.h"
#include "pins.h"

namespace {

struct LedOutput {
  uint8_t pin;
  bool enabled;
  LedPattern pattern;
  // Pine en son yazılan seviye. Seviye değişmedikçe pine yeniden yazılmaz.
  bool level;
};

LedOutput deviceLed = {PIN_WARNING_LED, true, LedPattern::Off, false};
#if LINK_LED_INSTALLED
LedOutput linkLed = {PIN_LINK_LED, true, LedPattern::Off, false};
#else
LedOutput linkLed = {0, false, LedPattern::Off, false};
#endif

// period ms'lik yanık ve period ms'lik sönük süreleri olan yanıp sönmede LED'in o anki durumu.
bool blinkLevel(uint32_t nowMs, uint32_t periodMs) {
  return (nowMs / periodMs) % 2 == 0;
}

bool patternLevel(LedPattern pattern, uint32_t nowMs) {
  switch (pattern) {
    case LedPattern::On:
      return true;
    case LedPattern::SlowBlink:
      return blinkLevel(nowMs, LED_SLOW_BLINK_MS);
    case LedPattern::FastBlink:
      return blinkLevel(nowMs, LED_FAST_BLINK_MS);
    case LedPattern::BootError:
      return blinkLevel(nowMs, LED_BOOT_ERROR_BLINK_MS);
    case LedPattern::LinkBlink:
      return blinkLevel(nowMs, LED_LINK_BLINK_MS);
    case LedPattern::DoubleBlink: {
      // Periyodun başında iki kısa yanma: 0-150 ms yanık, 150-300 ms sönük, 300-450 ms yanık.
      uint32_t phase = nowMs % LED_DOUBLE_BLINK_PERIOD_MS;
      bool firstFlash = phase < LED_DOUBLE_BLINK_ON_MS;
      bool secondFlash = phase >= 2 * LED_DOUBLE_BLINK_ON_MS && phase < 3 * LED_DOUBLE_BLINK_ON_MS;
      return firstFlash || secondFlash;
    }
    case LedPattern::Off:
    case LedPattern::Count:
      break;
  }
  return false;
}

void updateOutput(LedOutput& output, uint32_t nowMs) {
  if (!output.enabled) return;
  bool level = patternLevel(output.pattern, nowMs);
  if (level == output.level) return;
  output.level = level;
  digitalWrite(output.pin, level ? HIGH : LOW);
}

void beginOutput(LedOutput& output) {
  if (!output.enabled) return;
  pinMode(output.pin, OUTPUT);
  digitalWrite(output.pin, LOW);
  output.level = false;
}

}  // namespace

void statusLedBegin() {
  beginOutput(deviceLed);
  beginOutput(linkLed);
}

void statusLedSetDevicePattern(LedPattern pattern) {
  deviceLed.pattern = pattern;
}

void statusLedSetLinkPattern(LedPattern pattern) {
  linkLed.pattern = pattern;
}

void statusLedUpdate(uint32_t nowMs) {
  updateOutput(deviceLed, nowMs);
  updateOutput(linkLed, nowMs);
}
