#pragma once

#include <stdint.h>

#include "config.h"

// MAX31865 RTD çeviricisinin kütüphanesiz sürücüsü (SPI).

// ---- Register adresleri ve ayar bitleri ----
constexpr uint8_t MAX31865_REGISTER_CONFIG = 0x00;
constexpr uint8_t MAX31865_REGISTER_RTD = 0x01;
constexpr uint8_t MAX31865_REGISTER_HIGH_THRESHOLD = 0x03;
constexpr uint8_t MAX31865_REGISTER_LOW_THRESHOLD = 0x05;
constexpr uint8_t MAX31865_REGISTER_FAULT = 0x07;

constexpr uint8_t MAX31865_CONFIG_BIAS_ON = 0x80;
constexpr uint8_t MAX31865_CONFIG_ONE_SHOT = 0x20;
constexpr uint8_t MAX31865_CONFIG_THREE_WIRE = 0x10;
constexpr uint8_t MAX31865_CONFIG_FAULT_CYCLE_MASK = 0x0C;
constexpr uint8_t MAX31865_CONFIG_FAULT_CYCLE_AUTOMATIC = 0x04;
constexpr uint8_t MAX31865_CONFIG_FAULT_CLEAR = 0x02;
constexpr uint8_t MAX31865_CONFIG_FILTER_50HZ = 0x01;
// Her yazmada aynı kalan ayarlar. Şebeke frekansı 50 Hz olduğu için 50 Hz süzgeci açıktır.
constexpr uint8_t MAX31865_CONFIG_BASE = MAX31865_CONFIG_FILTER_50HZ | (PT100_THREE_WIRE ? MAX31865_CONFIG_THREE_WIRE : 0);

// Çip en fazla 5 MHz destekler. Uzun bağlantı kabloları için 1 MHz seçildi.
constexpr uint32_t MAX31865_DEFAULT_CLOCK_HZ = 1000000;

// Arıza register'ının (0x07) bitleri.
constexpr uint8_t MAX31865_FAULT_HIGH_THRESHOLD = 0x80;
constexpr uint8_t MAX31865_FAULT_LOW_THRESHOLD = 0x40;
constexpr uint8_t MAX31865_FAULT_REFIN_HIGH = 0x20;
constexpr uint8_t MAX31865_FAULT_REFIN_LOW = 0x10;
constexpr uint8_t MAX31865_FAULT_RTDIN_LOW = 0x08;
constexpr uint8_t MAX31865_FAULT_VOLTAGE = 0x04;

// Ham değerin üst sınırı. PT100 devresi açıksa ham değer bu sınıra dayanır.
constexpr uint16_t MAX31865_CODE_MAXIMUM = 32767;

struct Max31865Sample {
  // 15 bitlik ham değer: PT100 direncinin RREF'e oranı × 32768.
  uint16_t code;
  // Arıza register'ı. 0 ise çip arıza görmemiştir.
  uint8_t faults;
  // Arıza denetimi süresi içinde bitmediyse false olur; çip cevap vermiyor demektir.
  bool faultCheckCompleted;
  // Ölçümden sonra geri okunan ayar ve eşikler yazılanla aynıysa ve ham değer art arda iki okumada
  // aynı geldiyse true. false ise SPI haberleşmesi bozulmuştur ve değer kullanılmamalıdır.
  bool settingsIntact;
};

// Yazılan ve geri okunan iki sınama değeri.
struct Max31865LinkResult {
  uint16_t written[2];
  uint16_t readBack[2];
  bool ok;
};

// SPI hattını açar ve CS pinini çıkış yapar.
void max31865Begin();

// Alt eşik register'larına iki farklı değer yazıp geri okur, sonra açılış değerini (0) geri yazar.
// İki değer de aynı geliyorsa SPI'ın iki yönü de çalışıyordur.
Max31865LinkResult max31865CheckLink();

// Çipin kendi arıza denetimini çalıştırır, sonra tek bir ölçüm yapar. Yaklaşık 90 ms bekler.
// PT100'den yalnız ölçüm sırasında akım geçirilir; böylece akımın probu ısıtması azalır.
Max31865Sample max31865Read();

// ---- Tek tek register erişimi ----
// Ölçüm için max31865Read kullanılır. Bunlar teşhis testinin çipin iç durumuna bakması içindir.
uint8_t max31865Read8(uint8_t address);
uint16_t max31865Read16(uint8_t address);
void max31865Write8(uint8_t address, uint8_t value);
void max31865Write16(uint8_t address, uint16_t value);
void max31865SetClockHz(uint32_t clockHz);
