#include "mqtt_link.h"

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <mqtt_client.h>
#include <stdio.h>
#include <string.h>

#include <atomic>

#include "../texts.h"
#include "log.h"
#include "network_link.h"

namespace {

constexpr char PUBLISH_TASK_NAME[] = "mqtt_publish";
constexpr char STATUS_ONLINE[] = "online";
constexpr char STATUS_OFFLINE[] = "offline";
constexpr int QOS_AT_LEAST_ONCE = 1;
constexpr int RETAIN_ON = 1;
constexpr int RETAIN_OFF = 0;
// lwt_msg_len 0 verilirse istemci mesajın uzunluğunu strlen ile kendisi bulur.
constexpr int LENGTH_FROM_TEXT = 0;

esp_mqtt_client_handle_t client = nullptr;
QueueHandle_t outgoingQueue = nullptr;
QueueHandle_t commandQueue = nullptr;
QueueHandle_t acknowledgedQueue = nullptr;
QueueHandle_t resultQueue = nullptr;

std::atomic<bool> connected{false};
std::atomic<bool> authRejected{false};
std::atomic<uint32_t> connectionCount{0};

std::atomic<uint32_t> submitRejected{0};
std::atomic<uint32_t> publishFailed{0};
std::atomic<uint32_t> commandsDropped{0};
std::atomic<uint32_t> commandsTooLong{0};
std::atomic<uint32_t> acknowledgementsDropped{0};

void handleConnected() {
  // Komut konusuna abone olunur ve "online" durumu yayınlanır. İkisi de MQTT görevinin içinde,
  // bağlantı kurulur kurulmaz yapılır. connected bayrağı ancak bundan sonra kalkar; böylece yayın
  // görevinin mesajları "online"dan önce gitmez.
  esp_mqtt_client_subscribe(client, topicFor(TopicKind::Command), QOS_AT_LEAST_ONCE);
  esp_mqtt_client_publish(client, topicFor(TopicKind::Status), STATUS_ONLINE, LENGTH_FROM_TEXT,
                          QOS_AT_LEAST_ONCE, RETAIN_ON);
  authRejected.store(false);
  // Sayı, bağlantı açık gösterilmeden önce artırılır. Böylece bağlantıyı açık gören ana döngü, onun yeni bir
  // bağlantı olduğunu da görür (device_app.cpp, linkReady).
  connectionCount.fetch_add(1);
  connected.store(true);
  logLine(TEXT_MQTT_CONNECTED);
}

void handleData(const esp_mqtt_event_t* event) {
  // Uzun bir mesaj birden fazla parça hâlinde gelebilir; konu yalnızca ilk parçada bulunur.
  // Komutlar kısadır ve 512 baytlık tampona sığar; parçalı gelen mesaj atlanır.
  if (event->current_data_offset != 0 || event->data_len != event->total_data_len) {
    commandsTooLong.fetch_add(1);
    logLine(TEXT_MQTT_COMMAND_FRAGMENTED, event->total_data_len);
    return;
  }

  // Cihaz yalnızca komut konusuna abonedir; yine de konu denetlenir.
  const char* commandTopic = topicFor(TopicKind::Command);
  size_t topicLength = strlen(commandTopic);
  if (event->topic == nullptr || event->topic_len < 0 ||
      static_cast<size_t>(event->topic_len) != topicLength ||
      memcmp(event->topic, commandTopic, topicLength) != 0) {
    return;
  }

  if (event->data_len < 0 || static_cast<size_t>(event->data_len) > COMMAND_PAYLOAD_MAX_BYTES) {
    commandsTooLong.fetch_add(1);
    logLine(TEXT_MQTT_COMMAND_FRAGMENTED, event->total_data_len);
    return;
  }

  // JSON burada okunmaz. Metin sabit boyutlu yapıya kopyalanır ve ana döngüye bırakılır.
  CommandMessage message;
  message.length = static_cast<uint16_t>(event->data_len);
  memcpy(message.payload, event->data, message.length);
  if (xQueueSend(commandQueue, &message, 0) != pdTRUE) {
    commandsDropped.fetch_add(1);
    logLine(TEXT_MQTT_COMMAND_QUEUE_FULL);
  }
}

void handleError(const esp_mqtt_event_t* event) {
  const esp_mqtt_error_codes_t* error = event->error_handle;
  if (error == nullptr) return;

  if (error->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED) {
    esp_mqtt_connect_return_code_t code = error->connect_return_code;
    // 4: kullanıcı adı ya da şifre hatalı. 5: yetkisiz. Mosquitto yanlış şifrede 5 döndürür.
    if (code == MQTT_CONNECTION_REFUSE_BAD_USERNAME || code == MQTT_CONNECTION_REFUSE_NOT_AUTHORIZED) {
      authRejected.store(true);
      logLine(TEXT_MQTT_AUTH_REJECTED, static_cast<int>(code));
    } else {
      logLine(TEXT_MQTT_CONNECTION_REFUSED, static_cast<int>(code));
    }
    return;
  }

  if (error->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
    logLine(TEXT_MQTT_TRANSPORT_ERROR, error->esp_transport_sock_errno);
  }
}

// MQTT olay işleyicisi. MQTT görevinin içinde çalışır; hiç beklemez.
void mqttEventHandler(void*, esp_event_base_t, int32_t eventId, void* eventData) {
  const esp_mqtt_event_t* event = static_cast<const esp_mqtt_event_t*>(eventData);

  switch (static_cast<esp_mqtt_event_id_t>(eventId)) {
    case MQTT_EVENT_CONNECTED:
      handleConnected();
      break;

    case MQTT_EVENT_DISCONNECTED:
      if (connected.exchange(false)) logLine(TEXT_MQTT_DISCONNECTED);
      break;

    case MQTT_EVENT_DATA:
      handleData(event);
      break;

    case MQTT_EVENT_PUBLISHED: {
      int messageId = event->msg_id;
      if (xQueueSend(acknowledgedQueue, &messageId, 0) != pdTRUE) acknowledgementsDropped.fetch_add(1);
      break;
    }

    case MQTT_EVENT_ERROR:
      handleError(event);
      break;

    default:
      break;
  }
}

// Yayın görevi. Ana döngünün bıraktığı mesajları sırayla ağa yazar.
void publishTask(void*) {
  // Mesaj 500 bayttan büyük olduğu için görevin yığınında değil, burada bir kez ayrılır.
  static OutgoingMessage message;

  for (;;) {
    if (xQueueReceive(outgoingQueue, &message, portMAX_DELAY) != pdTRUE) continue;

    int messageId = -1;
    if (connected.load()) {
      // QoS 0 mesajda başarılı yayın 0, QoS 1 mesajda mesaj kimliği döner; hata -1'dir.
      messageId = esp_mqtt_client_publish(client, topicFor(message.topic), message.payload,
                                          message.length, message.qos,
                                          message.retain ? RETAIN_ON : RETAIN_OFF);
    }
    if (messageId < 0) publishFailed.fetch_add(1);

    if (message.alarmEventId != 0) {
      PublishResult result;
      result.alarmEventId = message.alarmEventId;
      result.messageId = messageId;
      // Kuyruk doluysa sonuç atılır. Alarm olayı onay beklerken süre aşımına uğrar ve yeniden
      // gönderilir; kaybolmaz.
      xQueueSend(resultQueue, &result, 0);
    }
  }
}

}  // namespace

bool mqttLinkBegin(const char* clientId, const char* username, const char* password) {
  outgoingQueue = xQueueCreate(OUTGOING_QUEUE_LENGTH, sizeof(OutgoingMessage));
  commandQueue = xQueueCreate(COMMAND_QUEUE_LENGTH, sizeof(CommandMessage));
  acknowledgedQueue = xQueueCreate(PUBLISHED_QUEUE_LENGTH, sizeof(int));
  resultQueue = xQueueCreate(PUBLISH_RESULT_QUEUE_LENGTH, sizeof(PublishResult));
  if (outgoingQueue == nullptr || commandQueue == nullptr || acknowledgedQueue == nullptr ||
      resultQueue == nullptr) {
    return false;
  }

  esp_mqtt_client_config_t config;
  memset(&config, 0, sizeof(config));
  config.uri = MQTT_PLACEHOLDER_URI;
  config.client_id = clientId;
  config.username = username;
  config.password = password;
  // Son vasiyet mesajı: bağlantı düzgün kapatılmadan koparsa broker status konusuna "offline" yazar.
  config.lwt_topic = topicFor(TopicKind::Status);
  config.lwt_msg = STATUS_OFFLINE;
  config.lwt_msg_len = LENGTH_FROM_TEXT;
  config.lwt_qos = QOS_AT_LEAST_ONCE;
  config.lwt_retain = RETAIN_ON;
  config.keepalive = MQTT_KEEPALIVE_SECONDS;
  // Temiz oturum: broker önceki bağlantıdan hiçbir şey saklamaz (şartnameyle aynı).
  config.disable_clean_session = 0;
  config.reconnect_timeout_ms = MQTT_RECONNECT_TIMEOUT_MS;
  config.buffer_size = MQTT_BUFFER_SIZE;

  // İstemci yapılandırmadaki metinlerin kopyasını alır.
  client = esp_mqtt_client_init(&config);
  if (client == nullptr) return false;
  if (esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, mqttEventHandler, nullptr) != ESP_OK) {
    return false;
  }

  BaseType_t created = xTaskCreatePinnedToCore(publishTask, PUBLISH_TASK_NAME, PUBLISH_TASK_STACK_BYTES,
                                               nullptr, PUBLISH_TASK_PRIORITY, nullptr, APP_TASK_CORE);
  return created == pdPASS;
}

bool mqttLinkStart(uint32_t brokerAddress) {
  char host[IPV4_TEXT_SIZE];
  char uri[MQTT_URI_BUFFER_SIZE];
  formatIpv4(brokerAddress, host, sizeof(host));
  snprintf(uri, sizeof(uri), "mqtt://%s:%u", host, static_cast<unsigned>(MQTT_PORT));

  authRejected.store(false);
  if (esp_mqtt_client_set_uri(client, uri) != ESP_OK) return false;
  return esp_mqtt_client_start(client) == ESP_OK;
}

void mqttLinkStop() {
  // İstemci çalışmıyorsa esp_mqtt_client_stop hata döndürür ve hiçbir şey yapmaz.
  esp_mqtt_client_stop(client);
  if (connected.exchange(false)) logLine(TEXT_MQTT_DISCONNECTED);
}

bool mqttLinkTakeAuthRejected() {
  return authRejected.exchange(false);
}

bool mqttLinkIsConnected() {
  return connected.load();
}

uint32_t mqttLinkConnectionCount() {
  return connectionCount.load();
}

bool mqttLinkSubmit(const OutgoingMessage& message) {
  if (xQueueSend(outgoingQueue, &message, 0) == pdTRUE) return true;
  submitRejected.fetch_add(1);
  return false;
}

bool mqttLinkReceiveCommand(CommandMessage& message) {
  return xQueueReceive(commandQueue, &message, 0) == pdTRUE;
}

bool mqttLinkReceiveAcknowledged(int& messageId) {
  return xQueueReceive(acknowledgedQueue, &messageId, 0) == pdTRUE;
}

bool mqttLinkReceivePublishResult(PublishResult& result) {
  return xQueueReceive(resultQueue, &result, 0) == pdTRUE;
}

MqttLinkCounters mqttLinkCounters() {
  MqttLinkCounters counters;
  counters.submitRejected = submitRejected.load();
  counters.publishFailed = publishFailed.load();
  counters.commandsDropped = commandsDropped.load();
  counters.commandsTooLong = commandsTooLong.load();
  counters.acknowledgementsDropped = acknowledgementsDropped.load();
  return counters;
}
