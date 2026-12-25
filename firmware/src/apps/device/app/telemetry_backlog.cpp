#include "telemetry_backlog.h"

void TelemetryBacklog::add(const TelemetryRecord& record) {
  records_.push(record);
  storedCount_++;
}

bool TelemetryBacklog::peekOldest(TelemetryRecord& record) const {
  if (records_.empty()) return false;
  record = records_.at(0);
  return true;
}

void TelemetryBacklog::removeOldest() {
  records_.dropFront();
}

size_t TelemetryBacklog::size() const {
  return records_.size();
}

bool TelemetryBacklog::empty() const {
  return records_.empty();
}

uint32_t TelemetryBacklog::storedCount() const {
  return storedCount_;
}

uint32_t TelemetryBacklog::droppedCount() const {
  return records_.droppedCount();
}
