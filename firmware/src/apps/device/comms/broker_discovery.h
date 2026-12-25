#pragma once

#include <stdint.h>

// Sunucu bulma görevi (brokerDiscoveryTask). MQTT bağlı değilken sunucuyu arar, saati alır,
// MQTT istemcisine adresi verip başlatır ve bağlantıyı izler.
//
// Erişim noktası kipinde adaylar ESP32'nin ağına bağlı cihazlardır: yeni adres verilen cihaz,
// birkaç saniyede bir okunan bağlı cihaz listesi ve kalıcı ayarlardaki son başarılı adres.
// Her adayın 1883 portuna kısa bir bağlantı denenir; portu açık bulunan ilk aday seçilir.
// İstasyon kipinde tek aday STATION_BROKER_HOST adresidir.
//
// Görev ayrıdır, çünkü port denemesi ve HTTP isteği her aday için yüzlerce ms bekleyebilir;
// bu bekleme ana döngüde olsaydı LED ve eşik denetimi aksardı.
//
// Görevin adımları:
// 1. Arama: portu açık bir aday bulunana kadar sürer.
// 2. Saat: adayın 8080 portundan saat alınır. Başarısız olsa da devam edilir.
// 3. Bağlanma: MQTT istemcisi başlatılır. BROKER_CONNECT_TIMEOUT_MS içinde bağlanmazsa ya da broker
//    şifreyi reddederse istemci durdurulur, aday BROKER_REJECT_COOLDOWN_MS boyunca atlanır ve
//    aramaya dönülür.
// 4. Bağlı: adres değiştiyse kalıcı ayarlara yazılır. Bağlantı koparsa MQTT istemcisi aynı adrese
//    kendisi yeniden bağlanmayı dener; BROKER_LOST_AFTER_MS içinde bağlanamazsa ya da adres bağlı
//    cihazlar listesinden çıkarsa istemci durdurulur ve aramaya dönülür. Bağlıyken saat
//    CLOCK_RESYNC_INTERVAL_MS aralıkla yeniden alınır.

struct BrokerDiscoverySettings {
  // Erişim noktası kipinde true.
  bool accessPointMode;
  // Kalıcı ayarlardaki son başarılı adres; yoksa 0. Arama ilk bu adresi dener.
  uint32_t rememberedAddress;
  // İstasyon kipinde sunucunun adresi ya da adı.
  const char* stationBrokerHost;
};

// Görevi başlatır. Görev oluşturulamazsa false döner.
bool brokerDiscoveryStart(const BrokerDiscoverySettings& settings);

// Bulunan ve MQTT için kullanılan sunucu adresi; yoksa 0. Durum satırında yazılır.
uint32_t brokerDiscoveryAddress();
