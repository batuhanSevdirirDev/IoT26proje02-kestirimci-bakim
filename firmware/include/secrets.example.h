#pragma once

#include <stdint.h>

// Şablon. Bu dosyayı aynı klasöre secrets.h adıyla kopyalayın ve değerleri doldurun.
// secrets.h depoya girmez (.gitignore). Bu şablon depoya girer; içine gerçek şifre yazmayın.
// Değerler açılışta denetlenir. Kurala uymayan bir değer varsa cihaz çalışmaya başlamaz,
// kart üstü LED çok hızlı yanıp söner ve sebebi 5 saniyede bir seri ekrana yazılır.

// ESP32'nin kurduğu Wi-Fi ağı (erişim noktası kipi).
// Şifre en az 8, en fazla 63 karakter olmalı. Ağ adı en fazla 32 karakter olmalı.
constexpr char AP_SSID[] = "IoT26-esp32-01";
constexpr char AP_PASSWORD[] = "";
// Kanal 1 ile 13 arasında olmalı. 2,4 GHz'te birbirine karışmayan kanallar 1, 6 ve 11'dir.
constexpr uint8_t AP_CHANNEL = 6;
// Ağa aynı anda bağlanabilecek en fazla cihaz sayısı. Bilgisayarın iki Wi-Fi bağdaştırıcısına yeter.
constexpr uint8_t AP_MAX_CONNECTIONS = 2;

// İstasyon kipi (isteğe bağlı): ESP32'nin bağlanacağı yönlendirici ve sunucunun adresi.
// Yalnızca NETWORK_MODE_STATION ile derlenen hedeflerde kullanılır; erişim noktası kipinde boş kalabilir.
constexpr char STATION_SSID[] = "";
constexpr char STATION_PASSWORD[] = "";
// Sunucunun IPv4 adresi (örnek "192.168.1.20") ya da ağdaki adı.
constexpr char STATION_BROKER_HOST[] = "";

// MQTT kimliği. Şifre, ana klasördeki .env dosyasındaki MQTT_ESP32_PASS değeridir.
constexpr char MQTT_USERNAME[] = "esp32";
constexpr char MQTT_PASSWORD[] = "";
// Cihaz kimliği: yalnızca küçük harf, rakam ve tire; 3 ile 32 karakter arası.
constexpr char DEVICE_ID[] = "esp32-01";
