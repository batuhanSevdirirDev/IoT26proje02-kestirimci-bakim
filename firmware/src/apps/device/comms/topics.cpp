#include "topics.h"

#include <stdio.h>

namespace {

constexpr char TOPIC_ROOT[] = "iot26/p02";
constexpr size_t TOPIC_KIND_COUNT = static_cast<size_t>(TopicKind::Count);

// Sıra TopicKind ile aynıdır.
constexpr const char* TOPIC_SUFFIXES[] = {"telemetry", "alarm", "status", "calib", "cmd"};
static_assert(sizeof(TOPIC_SUFFIXES) / sizeof(TOPIC_SUFFIXES[0]) == TOPIC_KIND_COUNT,
              "TOPIC_SUFFIXES, TopicKind ile aynı sayıda olmalı");

char topics[TOPIC_KIND_COUNT][TOPIC_BUFFER_SIZE] = {};

}  // namespace

bool topicsBegin(const char* deviceId) {
  for (size_t i = 0; i < TOPIC_KIND_COUNT; i++) {
    int written = snprintf(topics[i], TOPIC_BUFFER_SIZE, "%s/%s/%s", TOPIC_ROOT, deviceId,
                           TOPIC_SUFFIXES[i]);
    if (written < 0 || static_cast<size_t>(written) >= TOPIC_BUFFER_SIZE) return false;
  }
  return true;
}

const char* topicFor(TopicKind kind) {
  size_t index = static_cast<size_t>(kind);
  if (index >= TOPIC_KIND_COUNT) index = 0;
  return topics[index];
}
