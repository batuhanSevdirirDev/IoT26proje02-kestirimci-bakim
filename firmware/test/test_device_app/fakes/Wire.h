#pragma once

// Bilgisayarda çalışan testlerde I2C kütüphanesinin yerine geçer. Hatta tek bir çip vardır: register
// değerleri fake.mpuRegisters dizisinde duran MPU-6500. src/mpu6050_raw.cpp bu sınıfla, hiç
// değiştirilmeden çalışır.

#include <stddef.h>
#include <stdint.h>

class FakeWire {
 public:
  void beginTransmission(uint8_t address);
  size_t write(uint8_t value);
  // 0: çip cevap verdi. 2: çip cevap vermedi. sendStop false iken gerçek kütüphane hiçbir şey
  // göndermeden 0 döndürür; burada da öyledir.
  uint8_t endTransmission(bool sendStop = true);
  // Okunan bayt sayısını döndürür. Çip cevap vermezse 0'dır.
  uint8_t requestFrom(int address, int count);
  int read();

 private:
  uint8_t registerAddress_ = 0;
  uint8_t writtenValue_ = 0;
  uint8_t writtenCount_ = 0;
  uint8_t readBuffer_[16] = {};
  uint8_t readIndex_ = 0;
};

extern FakeWire Wire;
