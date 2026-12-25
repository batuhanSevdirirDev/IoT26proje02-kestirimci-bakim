#include "broker_discovery.h"

#include <Arduino.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>

#include "../app/settings_store.h"
#include "../device_config.h"
#include "../texts.h"
#include "log.h"
#include "mqtt_link.h"
#include "network_link.h"
#include "server_clock.h"

namespace {

constexpr char DISCOVERY_TASK_NAME[] = "broker_discovery";
constexpr uint32_t MILLISECONDS_PER_SECOND = 1000;
// İstasyon kipinde yönlendiriciye bağlanılması beklenirken bakılan aralık.
constexpr uint32_t STATION_WAIT_POLL_MS = 1000;

// Bir süre denenmeyecek aday.
struct CooldownEntry {
  uint32_t address;
  uint32_t untilMs;
};

BrokerDiscoverySettings settings = {true, 0, ""};
std::atomic<uint32_t> currentAddress{0};
CooldownEntry cooldowns[BROKER_COOLDOWN_CAPACITY] = {};
uint32_t rememberedAddress = 0;
// Bekleme sırasında olaydan gelen adres. Bir sonraki aramada ilk denenir.
uint32_t wokenAddress = 0;
uint32_t lastNoStationLogMs = 0;
bool noStationLogged = false;

void delayMs(uint32_t milliseconds) {
  vTaskDelay(pdMS_TO_TICKS(milliseconds));
}

// Fark işaretli sayıya çevrilerek bakılır; böylece millis() yaklaşık 49 günde bir sıfıra
// döndüğünde de karşılaştırma doğru kalır.
bool isBefore(uint32_t nowMs, uint32_t untilMs) {
  return static_cast<int32_t>(untilMs - nowMs) > 0;
}

bool inCooldown(uint32_t address, uint32_t nowMs) {
  for (const CooldownEntry& entry : cooldowns) {
    if (entry.address == address && isBefore(nowMs, entry.untilMs)) return true;
  }
  return false;
}

void addCooldown(uint32_t address, uint32_t nowMs) {
  // Aynı adresin kaydı varsa o, yoksa süresi dolmuş ilk kayıt, o da yoksa ilk kayıt kullanılır.
  CooldownEntry* slot = &cooldowns[0];
  for (CooldownEntry& entry : cooldowns) {
    if (entry.address == address) {
      slot = &entry;
      break;
    }
    if (!isBefore(nowMs, entry.untilMs)) slot = &entry;
  }
  slot->address = address;
  slot->untilMs = nowMs + BROKER_REJECT_COOLDOWN_MS;
}

bool containsAddress(const uint32_t* addresses, size_t count, uint32_t address) {
  for (size_t i = 0; i < count; i++) {
    if (addresses[i] == address) return true;
  }
  return false;
}

void addCandidate(uint32_t* candidates, size_t& count, uint32_t address) {
  if (address == 0 || count >= BROKER_CANDIDATE_CAPACITY) return;
  if (containsAddress(candidates, count, address)) return;
  candidates[count++] = address;
}

// Adayın 1883 portuna kısa bir TCP bağlantısı dener ve bağlantıyı hemen kapatır.
// Port açıksa true döner. Bu deneme yalnızca "bu adreste 1883 portunda bir şey dinliyor" der;
// yanlış bir cihaz seçilirse MQTT şifresi orada tutmaz ve aday bağlanma adımında bırakılır.
bool probeBroker(uint32_t address) {
  WiFiClient probe;
  bool open = probe.connect(IPAddress(address), MQTT_PORT, BROKER_PROBE_TIMEOUT_MS) == 1;
  probe.stop();

  char addressText[IPV4_TEXT_SIZE];
  formatIpv4(address, addressText, sizeof(addressText));
  logLine(open ? TEXT_DISCOVERY_PORT_OPEN : TEXT_DISCOVERY_PORT_CLOSED, addressText,
          static_cast<unsigned>(MQTT_PORT));
  return open;
}

// Erişim noktası kipinde portu açık bir aday bulunana kadar arar ve adayın adresini döndürür.
uint32_t searchAccessPoint() {
  for (;;) {
    uint32_t nowMs = millis();
    uint32_t stations[BROKER_CANDIDATE_CAPACITY];
    size_t stationCount = networkLinkStationAddresses(stations, BROKER_CANDIDATE_CAPACITY);

    // Aday sırası: önce kalıcı ayardaki adres (bağlı cihazlar arasındaysa), sonra olayla gelen yeni
    // adresler, sonra bağlı cihazların listesi.
    uint32_t candidates[BROKER_CANDIDATE_CAPACITY];
    size_t candidateCount = 0;
    bool rememberedPresent = containsAddress(stations, stationCount, rememberedAddress);
    if (rememberedPresent) addCandidate(candidates, candidateCount, rememberedAddress);
    addCandidate(candidates, candidateCount, wokenAddress);
    wokenAddress = 0;
    StationEvent event;
    while (networkLinkReceiveStationEvent(event, 0)) {
      if (event.type == StationEventType::IpAssigned) addCandidate(candidates, candidateCount, event.ipAddress);
    }
    for (size_t i = 0; i < stationCount; i++) addCandidate(candidates, candidateCount, stations[i]);

    if (candidateCount == 0) {
      if (!noStationLogged || nowMs - lastNoStationLogMs >= NO_STATION_LOG_INTERVAL_MS) {
        logLine(TEXT_DISCOVERY_NO_STATIONS);
        lastNoStationLogMs = nowMs;
        noStationLogged = true;
      }
    } else {
      noStationLogged = false;
    }

    for (size_t i = 0; i < candidateCount; i++) {
      uint32_t candidate = candidates[i];
      if (inCooldown(candidate, millis())) continue;
      if (rememberedPresent && candidate == rememberedAddress) {
        char addressText[IPV4_TEXT_SIZE];
        formatIpv4(candidate, addressText, sizeof(addressText));
        logLine(TEXT_DISCOVERY_TRY_REMEMBERED, addressText);
      }
      if (probeBroker(candidate)) return candidate;
    }

    // Bekleme sırasında bir cihaza adres verilirse beklemeden yeniden denenir.
    if (networkLinkReceiveStationEvent(event, pdMS_TO_TICKS(BROKER_CANDIDATE_REFRESH_MS)) &&
        event.type == StationEventType::IpAssigned) {
      wokenAddress = event.ipAddress;
    }
  }
}

// İstasyon kipinde sunucunun portu açık bulunana kadar bekler ve adresini döndürür.
uint32_t searchStation() {
  for (;;) {
    if (!networkLinkStationConnected()) {
      delayMs(STATION_WAIT_POLL_MS);
      continue;
    }

    // Önce adres olarak okunur; okunamazsa ağdaki ad olarak çözülür.
    IPAddress address;
    bool resolved = address.fromString(settings.stationBrokerHost) ||
                    WiFi.hostByName(settings.stationBrokerHost, address) == 1;
    if (!resolved) {
      logLine(TEXT_DISCOVERY_HOST_UNRESOLVED, settings.stationBrokerHost);
      delayMs(BROKER_CANDIDATE_REFRESH_MS);
      continue;
    }

    uint32_t candidate = static_cast<uint32_t>(address);
    if (!inCooldown(candidate, millis()) && probeBroker(candidate)) return candidate;
    delayMs(BROKER_CANDIDATE_REFRESH_MS);
  }
}

// MQTT istemcisini adayın adresiyle başlatır ve bağlantıyı bekler. Bağlanırsa true döner.
bool connectToBroker(uint32_t address, const char* addressText) {
  logLine(TEXT_DISCOVERY_CONNECTING, addressText, static_cast<unsigned>(MQTT_PORT));
  if (!mqttLinkStart(address)) {
    logLine(TEXT_DISCOVERY_START_FAILED);
    mqttLinkStop();
    return false;
  }

  uint32_t startMs = millis();
  while (millis() - startMs < BROKER_CONNECT_TIMEOUT_MS) {
    if (mqttLinkIsConnected()) return true;
    if (mqttLinkTakeAuthRejected()) {
      // Yanlış şifreyle tekrar tekrar denenmesin diye istemci durdurulur ve aday bir süre atlanır.
      mqttLinkStop();
      addCooldown(address, millis());
      logLine(TEXT_DISCOVERY_CANDIDATE_SKIPPED, addressText,
              static_cast<unsigned long>(BROKER_REJECT_COOLDOWN_MS / MILLISECONDS_PER_SECOND));
      return false;
    }
    delayMs(BROKER_CONNECTION_POLL_MS);
  }

  mqttLinkStop();
  addCooldown(address, millis());
  logLine(TEXT_DISCOVERY_CONNECT_TIMEOUT, addressText,
          static_cast<unsigned long>(BROKER_CONNECT_TIMEOUT_MS / MILLISECONDS_PER_SECOND));
  logLine(TEXT_DISCOVERY_CANDIDATE_SKIPPED, addressText,
          static_cast<unsigned long>(BROKER_REJECT_COOLDOWN_MS / MILLISECONDS_PER_SECOND));
  return false;
}

// Bağlıyken bağlantıyı izler. Aramaya dönülmesi gerektiğinde döner.
void monitorConnection(uint32_t address, const char* addressText) {
  bool lost = false;
  uint32_t lostSinceMs = 0;
  uint32_t lastStationCheckMs = millis();
  // Saat bağlanmadan hemen önce denendi; bir sonraki deneme bu andan sayılır.
  uint32_t lastClockAttemptMs = millis();

  for (;;) {
    delayMs(BROKER_MONITOR_POLL_MS);
    uint32_t nowMs = millis();

    // Bağlıyken gelen olaylar kuyrukta birikmesin diye okunup bırakılır; logları zaten yazıldı.
    StationEvent event;
    while (networkLinkReceiveStationEvent(event, 0)) {
    }

    if (mqttLinkIsConnected()) {
      lost = false;
    } else if (!lost) {
      lost = true;
      lostSinceMs = nowMs;
    } else if (nowMs - lostSinceMs >= BROKER_LOST_AFTER_MS) {
      logLine(TEXT_DISCOVERY_LOST, addressText,
              static_cast<unsigned long>(BROKER_LOST_AFTER_MS / MILLISECONDS_PER_SECOND));
      return;
    }

    if (mqttLinkTakeAuthRejected()) {
      addCooldown(address, nowMs);
      logLine(TEXT_DISCOVERY_CANDIDATE_SKIPPED, addressText,
              static_cast<unsigned long>(BROKER_REJECT_COOLDOWN_MS / MILLISECONDS_PER_SECOND));
      return;
    }

    // Erişim noktası kipinde sunucunun adresi bağlı cihazlar listesinden çıktıysa bilgisayar ağdan
    // ayrılmıştır. Yeniden bağlandığında farklı bir adres almış olabilir; arama bunu da bulur.
    if (settings.accessPointMode && nowMs - lastStationCheckMs >= BROKER_CANDIDATE_REFRESH_MS) {
      lastStationCheckMs = nowMs;
      uint32_t stations[BROKER_CANDIDATE_CAPACITY];
      size_t stationCount = networkLinkStationAddresses(stations, BROKER_CANDIDATE_CAPACITY);
      if (!containsAddress(stations, stationCount, address)) {
        logLine(TEXT_DISCOVERY_ADDRESS_LEFT, addressText);
        return;
      }
    }

    // Saat alınmadıysa CLOCK_RETRY_INTERVAL_MS, alındıysa CLOCK_RESYNC_INTERVAL_MS aralıkla
    // yeniden alınır.
    uint32_t clockIntervalMs = serverClockIsSynced() ? CLOCK_RESYNC_INTERVAL_MS : CLOCK_RETRY_INTERVAL_MS;
    if (mqttLinkIsConnected() && nowMs - lastClockAttemptMs >= clockIntervalMs) {
      lastClockAttemptMs = nowMs;
      if (!serverClockSync(address) && !serverClockIsSynced()) logLine(TEXT_CLOCK_MISSING);
    }
  }
}

void discoveryTask(void*) {
  for (;;) {
    uint32_t address = settings.accessPointMode ? searchAccessPoint() : searchStation();
    char addressText[IPV4_TEXT_SIZE];
    formatIpv4(address, addressText, sizeof(addressText));

    // Saat alınamasa da bağlanılır. Mesajlar ts 0 ile gider; saat bağlıyken yeniden denenir.
    if (!serverClockSync(address)) logLine(TEXT_CLOCK_MISSING);

    if (!connectToBroker(address, addressText)) continue;

    currentAddress.store(address);
    if (address != rememberedAddress) {
      settingsSaveBrokerAddress(address);
      rememberedAddress = address;
    }

    monitorConnection(address, addressText);

    mqttLinkStop();
    currentAddress.store(0);
    logLine(TEXT_DISCOVERY_RESTART);
  }
}

}  // namespace

bool brokerDiscoveryStart(const BrokerDiscoverySettings& startSettings) {
  settings = startSettings;
  rememberedAddress = startSettings.rememberedAddress;
  BaseType_t created = xTaskCreatePinnedToCore(discoveryTask, DISCOVERY_TASK_NAME,
                                               DISCOVERY_TASK_STACK_BYTES, nullptr,
                                               DISCOVERY_TASK_PRIORITY, nullptr, APP_TASK_CORE);
  return created == pdPASS;
}

uint32_t brokerDiscoveryAddress() {
  return currentAddress.load();
}
