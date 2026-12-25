#pragma once

#include <stddef.h>
#include <stdint.h>

// I2C hattını (Wire) açar: SDA GPIO21, SCL GPIO22, 100 kHz. Wire.begin başarısız olursa false döner.
bool i2cBegin();

// 1 ile 126 arasındaki her adrese boş bir yazma gönderir. Cevap veren adresleri foundAddresses
// dizisine yazar ve kaç adres bulunduğunu döndürür. En fazla maxCount adres yazılır.
size_t i2cScan(uint8_t* foundAddresses, size_t maxCount);

// Adres bilinen bir cihaza aitse cihazın adını, değilse nullptr döndürür.
const char* i2cKnownDeviceName(uint8_t address);

// SDA ve SCL hatlarının, I2C kapalıyken okunan seviyesi.
struct I2cLineLevels {
  bool sdaHigh;
  bool sclHigh;
};

// SDA ve SCL hatlarında, I2C cihazının kartındaki yukarı çekme dirençlerinin ESP32'ye
// ulaşıp ulaşmadığını ölçer.
// I2C kapatılır, iki pin ESP32'nin iç aşağı çekme direnci açık olarak giriş yapılır ve okunur,
// sonra I2C yeniden açılır. İç aşağı çekme direnci yaklaşık 45 kΩ, GY-521 modülünün yukarı
// çekme direnci birkaç kΩ olduğu için modül bağlıysa pin HIGH, bağlı değilse LOW okunur.
I2cLineLevels i2cReadLineLevelsWithPullDown();

// SDA ile SCL pinleri yer değiştirilmiş olarak I2C'yi açar ve hattı bir kez tarar. Kablolar
// ters takılmışsa cihaz bu taramada bulunur. Tarama bitince I2C doğru pinlerle yeniden açılır.
// Parametreler ve dönüş değeri i2cScan ile aynıdır.
size_t i2cScanWithSwappedPins(uint8_t* foundAddresses, size_t maxCount);

// I2C hattını kapatıp yeniden açar. Bir cihaz hattı meşgul bırakıp okuma art arda başarısız
// olduğunda kullanılır. Hattaki cihazların ayarları bu işlevle değişmez; gerekiyorsa çağıran
// yer cihazı yeniden ayarlamalıdır.
void i2cRecover();
