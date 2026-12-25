#pragma once

#include <stddef.h>
#include <stdint.h>

// Bütün pinler bu dosyadadır. Pin değiştirilecekse yalnız burası değişir.

// Kartın kendi kullandığı pinler. Bunlar başka işe verilmez.
// Röleler HIGH ile çeker. Açılışta çıkış yapılıp LOW tutulurlar.
constexpr uint8_t RELAY_PINS[] = {32, 33, 25, 26};
constexpr size_t RELAY_COUNT = sizeof(RELAY_PINS) / sizeof(RELAY_PINS[0]);

// Kartın üstündeki programlanabilir LED. Bu testte kullanılmıyor, ileride uyarı LED'i olacak.
constexpr uint8_t PIN_WARNING_LED = 23;

// L9110 fan modülünün giriş pinleri. INA'ya PWM verilince fan ileri, INB'ye verilince geri döner.
constexpr uint8_t PIN_FAN_INA = 16;
constexpr uint8_t PIN_FAN_INB = 17;

// I2C hattı (Wire). MPU-6050 bu hatta bağlıdır; ADS1115 gelince o da buraya bağlanacak.
constexpr uint8_t PIN_I2C_SDA = 21;
constexpr uint8_t PIN_I2C_SCL = 22;

// ACS712 akım sensörünün OUT ucu. GPIO34 yalnız giriş olabilen bir pindir ve ADC1'e bağlıdır.
// ADC1, Wi-Fi açıkken de okunabilir. ADC2 pinleri Wi-Fi açıkken okunamaz.
constexpr uint8_t PIN_ACS712_OUT = 34;

// MAX31865 sıcaklık modülü (SPI). ESP32'nin varsayılan MOSI pini GPIO23'tür; o pinde kartın LED'i
// olduğu için MOSI olarak GPIO13 kullanılır.
constexpr uint8_t PIN_MAX31865_SCK = 18;
constexpr uint8_t PIN_MAX31865_MISO = 19;
constexpr uint8_t PIN_MAX31865_MOSI = 13;
constexpr uint8_t PIN_MAX31865_CS = 5;
