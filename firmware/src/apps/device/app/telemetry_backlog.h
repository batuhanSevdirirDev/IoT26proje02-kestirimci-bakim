#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../comms/payloads.h"
#include "../device_config.h"
#include "ring_buffer.h"

// Bağlantı yokken saklanan telemetri. Bağlantı gelince sırayla gönderilir; böylece kısa bir
// kopukluktan sonra sunucudaki grafikte boşluk kalmaz ve veri doğru zamanlarıyla yerine oturur.
// Kayıtlar JSON olarak değil, TelemetryRecord yapısı olarak tutulur (kayıt başına yaklaşık 32 bayt).
// Yalnızca saat alındıktan sonraki kayıtlar saklanır; saatsiz bir kayıt sonradan gönderilirse sunucu
// ona kendi alış zamanını verir ve saklanan kayıtlar grafikte tek bir noktaya yığılır.
// RAM'de tutulur; elektrik kesilirse içerik kaybolur. Yalnızca ana döngüden kullanılır.
class TelemetryBacklog {
 public:
  // Kaydı sona ekler. Kuyruk doluysa en eski kayıt atılır.
  void add(const TelemetryRecord& record);
  // En eski kaydı record'a kopyalar; kuyruk boşsa false döner.
  bool peekOldest(TelemetryRecord& record) const;
  void removeOldest();

  size_t size() const;
  bool empty() const;
  // Açılıştan beri saklanan kayıt sayısı.
  uint32_t storedCount() const;
  // Kuyruk doluyken atılan kayıt sayısı.
  uint32_t droppedCount() const;

 private:
  RingBuffer<TelemetryRecord, TELEMETRY_BACKLOG_CAPACITY> records_;
  uint32_t storedCount_ = 0;
};
