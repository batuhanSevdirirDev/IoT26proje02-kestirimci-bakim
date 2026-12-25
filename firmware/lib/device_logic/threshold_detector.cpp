#include "threshold_detector.h"

DetectorEvent ThresholdDetector::update(double value, double threshold) {
  lastSampleAbove_ = value > threshold;

  if (lastSampleAbove_) {
    consecutiveAbove_++;
    consecutiveBelow_ = 0;
    if (!alarmActive_ && consecutiveAbove_ >= REQUIRED_CONSECUTIVE_SAMPLES) {
      alarmActive_ = true;
      return DetectorEvent::Start;
    }
  } else {
    consecutiveBelow_++;
    consecutiveAbove_ = 0;
    if (alarmActive_ && consecutiveBelow_ >= REQUIRED_CONSECUTIVE_SAMPLES) {
      alarmActive_ = false;
      return DetectorEvent::End;
    }
  }
  return DetectorEvent::None;
}

bool ThresholdDetector::isAlarmActive() const {
  return alarmActive_;
}

bool ThresholdDetector::isLastSampleAbove() const {
  return lastSampleAbove_;
}

void ThresholdDetector::reset() {
  consecutiveAbove_ = 0;
  consecutiveBelow_ = 0;
  alarmActive_ = false;
  lastSampleAbove_ = false;
}
