#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../comms/payloads.h"
#include "../device_config.h"
#include "ring_buffer.h"

// Gönderilmeyi bekleyen alarm olayları. Bağlantı yokken oluşan alarm olayları kaybolursa sunucuda
// bitişi gelmeyen açık alarmlar ya da hiç başlamamış alarmlar kalır. Bu yüzden olaylar broker'ın
// QoS 1 onayı (PUBACK) gelene kadar burada tutulur.
//
// Olaylar oluştukları sırayla ve tek tek gönderilir: bir olayın onayı gelmeden sıradaki gönderilmez.
// Aynı kanalın "end" olayı "start" olayından önce sunucuya ulaşırsa sunucu "end"i yok sayar ve
// alarm açık kalır; sıra bu yüzden korunur.
//
// Bağlantı onaydan önce koparsa olay "gönderilmemiş" sayılır ve yeniden bağlanınca tekrar gönderilir.
// Sunucu, bir önceki alarm mesajıyla birebir aynı olan mesajı tekrar sayar ve atlar. Bu yüzden olayın zamanı
// bir kez yazılır ve yeniden gönderirken değişmez.
// RAM'de tutulur; elektrik kesilirse içerik kaybolur. Yalnızca ana döngüden kullanılır.

enum class AlarmDelivery : uint8_t {
  // Henüz gönderilmedi ya da yeniden gönderilecek.
  Unsent,
  // Yayın görevine verildi; mesaj kimliği bekleniyor.
  Submitted,
  // Broker'a yazıldı; broker onayı bekleniyor.
  InFlight
};

struct AlarmEvent {
  // Olayın numarası. Yayın görevinin bildirdiği sonuçla eşleştirmek için kullanılır; 0 olmaz.
  uint32_t eventId;
  AlarmMessage message;
  // Olayın oluştuğu an (millis). Saat alınmadan oluşan olayın gerçek zamanı bundan hesaplanır.
  uint32_t createdAtMs;
  AlarmDelivery delivery;
  // InFlight aşamasında MQTT mesaj kimliği.
  int messageId;
  // Yayın görevine verildiği an (millis).
  uint32_t submittedAtMs;
};

class AlarmOutbox {
 public:
  // Olayı sıranın sonuna ekler. Kuyruk doluysa en eski olay atılır ve false döner.
  bool add(const AlarmMessage& message, uint32_t nowMs);
  // Saat alınmadan oluşmuş olayların zamanını yazar. nowEpochMs, nowMs anının Unix zamanıdır (ms).
  // Zamanı belli olan olaylar değişmez.
  void stampUntimedEvents(uint32_t nowMs, int64_t nowEpochMs);
  // Sıranın başındaki olay gönderilmeyi bekliyorsa onu döndürür; yoksa nullptr döner.
  // Başındaki olay onay bekliyorsa da nullptr döner; böylece sıra korunur.
  const AlarmEvent* nextToSend() const;
  void markSubmitted(uint32_t eventId, uint32_t nowMs);
  // Sıranın başındaki olayı gönderilmeden siler. JSON'a çevrilemeyen bir olay sırayı tıkamasın diye
  // kullanılır.
  void removeFirst();
  // Yayın görevinin bildirdiği sonuç. messageId eksiyse olay yeniden gönderilecek.
  void onPublishResult(uint32_t eventId, int messageId);
  // Broker onayı gelen mesajın kimliği. Eşleşen olay silinir.
  void onAcknowledged(int messageId);
  // Yeni bir MQTT bağlantısı kuruldu. Önceki bağlantıda onayı gelmemiş olaylar yeniden gönderilecek.
  void onNewConnection();
  // Onayı ALARM_ACK_TIMEOUT_MS içinde gelmeyen olay yeniden gönderilecek.
  void checkTimeouts(uint32_t nowMs);

  size_t size() const;
  bool empty() const;
  // Kuyruk doluyken yeni olay geldiği için atılan olay sayısı (açılıştan beri).
  uint32_t droppedCount() const;

 private:
  // Olay numarası eventId olan olayın sırasını index'e yazar. Bulunamazsa false döner.
  bool findEvent(uint32_t eventId, size_t& index) const;
  bool takeUnmatchedAcknowledgement(int messageId);

  RingBuffer<AlarmEvent, ALARM_OUTBOX_CAPACITY> events_;
  // Yayın görevinin sonucu ana döngüye ulaşmadan gelen onaylar. Sonuç gelince burada aranır.
  RingBuffer<int, UNMATCHED_ACK_CAPACITY> unmatchedAcknowledgements_;
  uint32_t nextEventId_ = 1;
};
