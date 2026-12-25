#include "fan_controller.h"

#include <atomic>

#include "../device_config.h"
#include "fan.h"

namespace {

std::atomic<uint8_t> appliedPercent{0};

}  // namespace

void FanController::begin(uint8_t targetPercent, uint32_t nowMs) {
  applied_ = 0;
  appliedPercent.store(0);
  lastStepMs_ = nowMs;
  setTarget(targetPercent);
}

void FanController::setTarget(uint8_t targetPercent) {
  if (targetPercent > 100) targetPercent = 100;
  target_ = targetPercent;
  atTarget_ = applied_ == target_;
}

void FanController::update(uint32_t nowMs) {
  if (applied_ == target_) return;
  if (nowMs - lastStepMs_ < FAN_SOFT_START_STEP_DELAY_MS) return;
  lastStepMs_ = nowMs;

  // Güç bir adım hedefe yaklaştırılır; son adım hedefi geçmesin diye hedefe eşitlenir.
  int step = FAN_SOFT_START_STEP_PERCENT;
  int next = applied_;
  if (target_ > applied_) {
    next = applied_ + step;
    if (next > target_) next = target_;
  } else {
    next = applied_ - step;
    if (next < target_) next = target_;
  }
  apply(static_cast<uint8_t>(next));

  if (applied_ == target_) {
    atTarget_ = true;
    reachedTargetMs_ = nowMs;
  }
}

uint8_t FanController::targetPercent() const {
  return target_;
}

bool FanController::isSettled(uint32_t nowMs) const {
  return atTarget_ && applied_ == target_ && nowMs - reachedTargetMs_ >= FAN_SETTLE_MS;
}

void FanController::apply(uint8_t percent) {
  applied_ = percent;
  appliedPercent.store(percent);
#if FAN_OUTPUT == FAN_OUTPUT_L9110
  if (percent == 0) {
    fanStop();
  } else {
    fan(percent, true);
  }
#endif
}

uint8_t fanAppliedPercent() {
  return appliedPercent.load();
}
