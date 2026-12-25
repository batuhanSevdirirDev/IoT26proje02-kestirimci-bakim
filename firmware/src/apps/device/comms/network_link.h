#pragma once

#include <freertos/FreeRTOS.h>
#include <stddef.h>
#include <stdint.h>

// ESP32'nin Wi-Fi bağlantısı. İki kip vardır (NETWORK_MODE seçeneği):
// - Erişim noktası kipi: ESP32 kendi ağını kurar (192.168.4.1), bilgisayar bu ağa bağlanır.
//   Ağa bağlanan cihazlara ESP32'nin DHCP sunucusu 192.168.4.2'den başlayarak adres verir.
// - İstasyon kipi: ESP32 bir Wi-Fi yönlendiricisine bağlanır.
// IPv4 adresleri uint32_t olarak tutulur. Baytlar bellekte adresin yazılış sırasındadır
// (lwIP'nin ve Arduino'nun IPAddress sınıfının kullandığı düzen).

struct AccessPointSettings {
  const char* ssid;
  const char* password;
  uint8_t channel;
  uint8_t maxConnections;
};

struct StationSettings {
  const char* ssid;
  const char* password;
};

// Erişim noktası kipinde ağa bağlanan cihazlarla ilgili olaylar. Sunucu bulma görevi okur.
enum class StationEventType : uint8_t { IpAssigned, Left };

struct StationEvent {
  StationEventType type;
  // IpAssigned olayında cihaza verilen adres; Left olayında 0.
  uint32_t ipAddress;
};

constexpr size_t MAC_ADDRESS_LENGTH = 6;
// "255.255.255.255" ve '\0'.
constexpr size_t IPV4_TEXT_SIZE = 16;

// Erişim noktası kipinde ağı açar. Başarısız olursa false döner.
bool networkLinkBeginAccessPoint(const AccessPointSettings& settings);
// İstasyon kipinde yönlendiriciye bağlanmayı başlatır. Bağlantı arka planda kurulur.
bool networkLinkBeginStation(const StationSettings& settings);

// Erişim noktası kipinde gelen olayı en fazla waitTicks bekleyerek okur.
bool networkLinkReceiveStationEvent(StationEvent& event, TickType_t waitTicks);

// Erişim noktası kipinde ESP32'ye bağlı ve adres almış cihazların adreslerini addresses dizisine
// yazar ve kaç adres yazıldığını döndürür. En fazla maxCount adres yazılır.
size_t networkLinkStationAddresses(uint32_t* addresses, size_t maxCount);

// Erişim noktası kipinde ağa bağlı cihaz sayısı; istasyon kipinde yönlendiriciye bağlıysa 1, değilse 0.
uint32_t networkLinkStationCount();

// İstasyon kipinde yönlendiriciye bağlı ve adres almışsa true döner.
bool networkLinkStationConnected();

// Adresi "192.168.4.2" biçiminde yazar. buffer en az IPV4_TEXT_SIZE bayt olmalıdır.
void formatIpv4(uint32_t address, char* buffer, size_t size);
