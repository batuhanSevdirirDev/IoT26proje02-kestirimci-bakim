#include "alarm_outbox.h"

bool AlarmOutbox::add(const AlarmMessage& message, uint32_t nowMs) {
  AlarmEvent event;
  event.eventId = nextEventId_++;
  // Numara sıfıra dönerse 0 atlanır; 0, yayın görevinde "sonuç bildirme" anlamına gelir.
  if (nextEventId_ == 0) nextEventId_ = 1;
  event.message = message;
  event.createdAtMs = nowMs;
  event.delivery = AlarmDelivery::Unsent;
  event.messageId = -1;
  event.submittedAtMs = 0;
  return events_.push(event);
}

void AlarmOutbox::stampUntimedEvents(uint32_t nowMs, int64_t nowEpochMs) {
  for (size_t i = 0; i < events_.size(); i++) {
    AlarmEvent& event = events_.at(i);
    if (event.message.ts != 0) continue;
    // İşaretsiz çıkarma, millis() sayacı başa dönmüş olsa da geçen süreyi doğru verir.
    uint32_t ageMs = nowMs - event.createdAtMs;
    event.message.ts = nowEpochMs - static_cast<int64_t>(ageMs);
  }
}

const AlarmEvent* AlarmOutbox::nextToSend() const {
  if (events_.empty()) return nullptr;
  const AlarmEvent& first = events_.at(0);
  return first.delivery == AlarmDelivery::Unsent ? &first : nullptr;
}

void AlarmOutbox::markSubmitted(uint32_t eventId, uint32_t nowMs) {
  size_t index = 0;
  if (!findEvent(eventId, index)) return;
  AlarmEvent& event = events_.at(index);
  event.delivery = AlarmDelivery::Submitted;
  event.submittedAtMs = nowMs;
}

void AlarmOutbox::removeFirst() {
  events_.dropFront();
}

void AlarmOutbox::onPublishResult(uint32_t eventId, int messageId) {
  size_t index = 0;
  if (!findEvent(eventId, index)) return;
  AlarmEvent& event = events_.at(index);
  if (event.delivery != AlarmDelivery::Submitted) return;

  if (messageId < 0) {
    event.delivery = AlarmDelivery::Unsent;
    return;
  }
  // Onay, yayın görevinin sonucundan önce gelmiş olabilir.
  if (takeUnmatchedAcknowledgement(messageId)) {
    events_.eraseAt(index);
    return;
  }
  event.delivery = AlarmDelivery::InFlight;
  event.messageId = messageId;
}

void AlarmOutbox::onAcknowledged(int messageId) {
  for (size_t i = 0; i < events_.size(); i++) {
    const AlarmEvent& event = events_.at(i);
    if (event.delivery == AlarmDelivery::InFlight && event.messageId == messageId) {
      events_.eraseAt(i);
      return;
    }
  }
  // Eşleşen olay yok: onay kalibrasyon ya da durum mesajına ait olabilir, ya da olayın sonucu
  // henüz gelmemiştir. Sonuç gelince bakılsın diye saklanır.
  unmatchedAcknowledgements_.push(messageId);
}

void AlarmOutbox::onNewConnection() {
  for (size_t i = 0; i < events_.size(); i++) {
    AlarmEvent& event = events_.at(i);
    event.delivery = AlarmDelivery::Unsent;
    event.messageId = -1;
  }
  unmatchedAcknowledgements_.clear();
}

void AlarmOutbox::checkTimeouts(uint32_t nowMs) {
  for (size_t i = 0; i < events_.size(); i++) {
    AlarmEvent& event = events_.at(i);
    if (event.delivery == AlarmDelivery::Unsent) continue;
    if (nowMs - event.submittedAtMs >= ALARM_ACK_TIMEOUT_MS) {
      event.delivery = AlarmDelivery::Unsent;
      event.messageId = -1;
    }
  }
}

size_t AlarmOutbox::size() const {
  return events_.size();
}

bool AlarmOutbox::empty() const {
  return events_.empty();
}

uint32_t AlarmOutbox::droppedCount() const {
  return events_.droppedCount();
}

bool AlarmOutbox::findEvent(uint32_t eventId, size_t& index) const {
  for (size_t i = 0; i < events_.size(); i++) {
    if (events_.at(i).eventId == eventId) {
      index = i;
      return true;
    }
  }
  return false;
}

bool AlarmOutbox::takeUnmatchedAcknowledgement(int messageId) {
  for (size_t i = 0; i < unmatchedAcknowledgements_.size(); i++) {
    if (unmatchedAcknowledgements_.at(i) == messageId) {
      unmatchedAcknowledgements_.eraseAt(i);
      return true;
    }
  }
  return false;
}
