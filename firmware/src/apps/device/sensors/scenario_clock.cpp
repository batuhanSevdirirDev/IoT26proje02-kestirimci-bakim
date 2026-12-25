#include "scenario_clock.h"

#include <atomic>

namespace {

std::atomic<bool> started{false};
std::atomic<uint32_t> startMs{0};

}  // namespace

void scenarioClockStart(uint32_t nowMs) {
  // Başlangıç anı, started true olmadan önce yazılır. Böylece started'ı true gören görev
  // her zaman doğru başlangıç anını okur.
  if (started.load()) return;
  startMs.store(nowMs);
  started.store(true);
}

bool scenarioClockStarted() {
  return started.load();
}

uint32_t scenarioClockElapsedMs(uint32_t nowMs) {
  if (!started.load()) return nowMs;
  return nowMs - startMs.load();
}
