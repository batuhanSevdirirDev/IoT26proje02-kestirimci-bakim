#include "network_link.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_netif.h>
#include <esp_netif_sta_list.h>
#include <esp_wifi.h>
#include <freertos/queue.h>
#include <stdio.h>
#include <string.h>

#include "../device_config.h"
#include "../texts.h"
#include "log.h"

namespace {

// "aa:bb:cc:dd:ee:ff" ve '\0'.
constexpr size_t MAC_TEXT_SIZE = 18;

QueueHandle_t stationEvents = nullptr;
bool accessPointMode = false;

void formatMac(const uint8_t* mac, char* buffer, size_t size) {
  snprintf(buffer, size, "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4],
           mac[5]);
}

void queueStationEvent(StationEventType type, uint32_t ipAddress) {
  if (stationEvents == nullptr) return;
  StationEvent event;
  event.type = type;
  event.ipAddress = ipAddress;
  // Kuyruk doluysa olay atılır. Olaylar yalnızca aramayı hızlandırır; sunucu bulma görevi bağlı
  // cihazların listesini ayrıca düzenli okuduğu için kaybolan bir olay bir adayı kaçırtmaz.
  xQueueSend(stationEvents, &event, 0);
}

// Wi-Fi olayları Arduino çekirdeğinin olay görevinde çalışır. Burada yalnızca log yazılır ve
// olay kuyruğa bırakılır; beklenmez.
void onWifiEvent(arduino_event_id_t eventId, arduino_event_info_t info) {
  char macText[MAC_TEXT_SIZE];
  char ipText[IPV4_TEXT_SIZE];

  switch (eventId) {
    case ARDUINO_EVENT_WIFI_AP_STACONNECTED:
      formatMac(info.wifi_ap_staconnected.mac, macText, sizeof(macText));
      logLine(TEXT_STATION_CONNECTED, macText);
      break;

    case ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED:
      formatIpv4(info.wifi_ap_staipassigned.ip.addr, ipText, sizeof(ipText));
      logLine(TEXT_STATION_IP_ASSIGNED, ipText);
      queueStationEvent(StationEventType::IpAssigned, info.wifi_ap_staipassigned.ip.addr);
      break;

    case ARDUINO_EVENT_WIFI_AP_STADISCONNECTED:
      formatMac(info.wifi_ap_stadisconnected.mac, macText, sizeof(macText));
      logLine(TEXT_STATION_LEFT, macText);
      queueStationEvent(StationEventType::Left, 0);
      break;

    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      formatIpv4(info.got_ip.ip_info.ip.addr, ipText, sizeof(ipText));
      logLine(TEXT_STATION_MODE_GOT_IP, ipText);
      break;

    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      logLine(TEXT_STATION_MODE_DISCONNECTED,
              static_cast<unsigned>(info.wifi_sta_disconnected.reason));
      break;

    default:
      break;
  }
}

}  // namespace

bool networkLinkBeginAccessPoint(const AccessPointSettings& settings) {
  accessPointMode = true;
  stationEvents = xQueueCreate(STATION_EVENT_QUEUE_LENGTH, sizeof(StationEvent));
  if (stationEvents == nullptr) return false;

  // Wi-Fi ayarları her açılışta flash belleğe yazılmasın diye kalıcı kayıt kapatılır.
  WiFi.persistent(false);
  WiFi.onEvent(onWifiEvent);
  if (!WiFi.mode(WIFI_AP)) return false;

  // Adres ESP32'nin varsayılan adresiyle aynıdır, ama açıkça verilir: bilgisayardaki güvenlik
  // duvarı kuralları bu alt ağa göre yazılır.
  IPAddress localIp(AP_LOCAL_IP[0], AP_LOCAL_IP[1], AP_LOCAL_IP[2], AP_LOCAL_IP[3]);
  IPAddress subnetMask(AP_SUBNET_MASK[0], AP_SUBNET_MASK[1], AP_SUBNET_MASK[2], AP_SUBNET_MASK[3]);
  if (!WiFi.softAPConfig(localIp, localIp, subnetMask)) return false;

  // Ağ WPA2 ile şifrelidir ve adı gizlenmez.
  constexpr int SSID_VISIBLE = 0;
  if (!WiFi.softAP(settings.ssid, settings.password, settings.channel, SSID_VISIBLE,
                   settings.maxConnections)) {
    return false;
  }

  // Wi-Fi uyku kipi kapatılır; uyku kipinde gelen paketler gecikebilir.
  // Çekirdek bu ayarı yalnızca istasyon kipinde uygular; erişim noktası zaten uyumaz.
  WiFi.setSleep(false);
  return true;
}

bool networkLinkBeginStation(const StationSettings& settings) {
  accessPointMode = false;
  WiFi.persistent(false);
  WiFi.onEvent(onWifiEvent);
  if (!WiFi.mode(WIFI_STA)) return false;
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);
  WiFi.begin(settings.ssid, settings.password);
  return true;
}

bool networkLinkReceiveStationEvent(StationEvent& event, TickType_t waitTicks) {
  if (stationEvents == nullptr) {
    // İstasyon kipinde olay yoktur. Çağıran yer yine de beklesin diye bekleme süresi uygulanır.
    vTaskDelay(waitTicks);
    return false;
  }
  return xQueueReceive(stationEvents, &event, waitTicks) == pdTRUE;
}

size_t networkLinkStationAddresses(uint32_t* addresses, size_t maxCount) {
  if (!accessPointMode) return 0;

  wifi_sta_list_t wifiList;
  esp_netif_sta_list_t netifList;
  memset(&wifiList, 0, sizeof(wifiList));
  memset(&netifList, 0, sizeof(netifList));
  // Önce Wi-Fi katmanından bağlı cihazların MAC adresleri, sonra DHCP sunucusundan bu cihazlara
  // verilen IP adresleri alınır.
  if (esp_wifi_ap_get_sta_list(&wifiList) != ESP_OK) return 0;
  if (esp_netif_get_sta_list(&wifiList, &netifList) != ESP_OK) return 0;

  size_t count = 0;
  for (int i = 0; i < netifList.num; i++) {
    if (count >= maxCount) break;
    // Bağlanmış ama henüz adres almamış cihazın adresi 0'dır.
    uint32_t address = netifList.sta[i].ip.addr;
    if (address != 0) addresses[count++] = address;
  }
  return count;
}

uint32_t networkLinkStationCount() {
  if (accessPointMode) return WiFi.softAPgetStationNum();
  return networkLinkStationConnected() ? 1 : 0;
}

bool networkLinkStationConnected() {
  return !accessPointMode && WiFi.status() == WL_CONNECTED;
}

void formatIpv4(uint32_t address, char* buffer, size_t size) {
  // Adresin baytları bellekte yazılış sırasındadır: 192.168.4.2 için 192, 168, 4, 2.
  const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&address);
  snprintf(buffer, size, "%u.%u.%u.%u", static_cast<unsigned>(bytes[0]),
           static_cast<unsigned>(bytes[1]), static_cast<unsigned>(bytes[2]),
           static_cast<unsigned>(bytes[3]));
}
