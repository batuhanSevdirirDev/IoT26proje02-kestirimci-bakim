#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../device_config.h"
#include "topics.h"

// ESP-IDF'in kendi MQTT istemcisinin (mqtt_client.h) sarmalayıcısı.
//
// Görevlerin işleri:
// - Sunucu bulma görevi istemciyi başlatır, durdurur ve adresini değiştirir (mqttLinkStart,
//   mqttLinkStop). ESP-IDF bu işlemlerin MQTT olay işleyicisinin içinden yapılmasına izin vermez.
// - Ana döngü giden mesajları mqttLinkSubmit ile yayın görevinin kuyruğuna bırakır ve beklemez.
// - Yayın görevi (mqttPublishTask) mesajları esp_mqtt_client_publish ile ağa yazar. Ağ yavaşsa ya da
//   bağlantı sessizce koptuysa yazma saniyelerce sürebilir; bu bekleme yalnızca yayın görevini durdurur.
//   esp_mqtt_client_enqueue kullanılmaz: kuyruğa konan mesajları MQTT görevi her turda yalnızca bir
//   tane ve aralarında 1 saniyeye kadar bekleyerek gönderir; ağ koptuğunda çağrının kendisi de
//   saniyelerce bekleyebilir.
// - MQTT olay işleyicisi MQTT görevinin içinde çalışır; yalnızca kısa işler yapar ve hiç beklemez:
//   gelen komutu, broker onayını ve bağlantı durumunu kuyruklara ve değişkenlere bırakır.

// MQTT hizmet seviyeleri. QoS 0: en fazla bir kez, kaybolabilir. QoS 1: en az bir kez, broker onaylar.
constexpr uint8_t MQTT_QOS_AT_MOST_ONCE = 0;
constexpr uint8_t MQTT_QOS_AT_LEAST_ONCE = 1;

// Gelen komutun ham metni. JSON burada okunmaz; ana döngü okur.
struct CommandMessage {
  uint16_t length;
  char payload[COMMAND_PAYLOAD_MAX_BYTES];
};

// Yayın görevine verilen giden mesaj.
struct OutgoingMessage {
  TopicKind topic;
  uint8_t qos;
  bool retain;
  // 0 değilse yayın görevi, esp_mqtt_client_publish'in döndürdüğü mesaj kimliğini bu numarayla
  // birlikte ana döngüye bildirir. Alarm olaylarının broker onayını eşleştirmek için kullanılır.
  uint32_t alarmEventId;
  uint16_t length;
  char payload[PAYLOAD_BUFFER_SIZE];
};

// Yayın görevinin alarm olayı için bildirdiği sonuç.
struct PublishResult {
  uint32_t alarmEventId;
  // MQTT mesaj kimliği. Eksiyse mesaj gönderilemedi.
  int messageId;
};

struct MqttLinkCounters {
  // Yayın kuyruğu dolu olduğu için mqttLinkSubmit'in kabul etmediği mesaj sayısı.
  uint32_t submitRejected;
  // esp_mqtt_client_publish'in başarısız olduğu ya da bağlantı yokken atılan mesaj sayısı.
  uint32_t publishFailed;
  // Komut kuyruğu dolu olduğu için atılan komut sayısı.
  uint32_t commandsDropped;
  // Parçalı gelen ya da çok uzun olduğu için atılan komut sayısı.
  uint32_t commandsTooLong;
  // Onay kuyruğu dolu olduğu için atılan broker onayı sayısı.
  uint32_t acknowledgementsDropped;
};

// İstemciyi oluşturur ama başlatmaz; sunucunun adresi henüz bilinmez. Yayın görevini başlatır.
// topicsBegin daha önce çağrılmış olmalıdır. Başarısız olursa false döner.
bool mqttLinkBegin(const char* clientId, const char* username, const char* password);

// Yalnızca sunucu bulma görevi çağırır.
// İstemciye adresi verir ve istemciyi başlatır. Bağlantı arka planda kurulur.
bool mqttLinkStart(uint32_t brokerAddress);
// İstemciyi durdurur. Bağlıysa broker'a düzgün kapanış mesajı gider.
void mqttLinkStop();
// Broker kullanıcı adını ya da şifreyi reddettiyse true döner ve bayrağı indirir.
bool mqttLinkTakeAuthRejected();

// Birden fazla görevden çağrılabilir.
bool mqttLinkIsConnected();
// Her başarılı bağlantıda bir artar. Ana döngü yeni bir bağlantı kurulduğunu buradan anlar;
// iki bakış arasında bağlantı kopup yeniden kurulsa da sayı değiştiği için kaçırılmaz.
// Sayı, mqttLinkIsConnected true dönmeye başlamadan önce artar.
uint32_t mqttLinkConnectionCount();

// Yalnızca ana döngü çağırır; hiçbiri beklemez.
// Mesajı yayın görevinin kuyruğuna bırakır. Kuyruk doluysa false döner.
bool mqttLinkSubmit(const OutgoingMessage& message);
bool mqttLinkReceiveCommand(CommandMessage& message);
// Broker'ın QoS 1 onayını (PUBACK) verdiği mesajın kimliği.
bool mqttLinkReceiveAcknowledged(int& messageId);
bool mqttLinkReceivePublishResult(PublishResult& result);

MqttLinkCounters mqttLinkCounters();
