#pragma once

#include <stddef.h>
#include <stdint.h>

// MPU-6050'yi ve aynı adreste çalışan MPU-6500 ailesini hazır kütüphane kullanmadan, register'larına
// doğrudan yazıp okuyarak kullanır.
// Sebep: "MPU-6050" diye satılan modüllerin bir kısmında başka bir çip vardır. Bu çipler WHO_AM_I
// register'ında 0x68'den farklı bir değer döndürür ve hazır kütüphaneler bu durumda çalışmayı
// reddeder. Ham okuma bu çiplerde de çalışır.
// İki çipte ivme ve dönü hızı register'ları ile ölçekleri aynıdır. Farklı olan üç şey vardır:
//   1. Kimlik değeri (WHO_AM_I).
//   2. İvme filtresi: MPU-6050'de CONFIG (0x1A) register'ındadır. MPU-6500 ailesinde CONFIG yalnız
//      dönü hızı ve sıcaklığı süzer; ivme filtresi ayrı bir register'dadır (ACCEL_CONFIG 2, 0x1D).
//   3. Sıcaklığı dereceye çevirme formülü.
// Bu yüzden mpuConfigure önce kimliği okur ve çip ailesini kaydeder. Sonraki işlevler bu kayda göre çalışır.
// Bütün okumalar I2C hattı Wire üzerinden yapılır; önce i2cBegin çağrılmış olmalıdır.
//
// Kaynaklar:
//   MPU-6050 değerleri: InvenSense PS-MPU-6000A sürüm 3.1 ve RM-MPU-6000A sürüm 4.0.
//   MPU-6500 ailesi değerleri: InvenSense RM-MPU-9250A sürüm 1.4. MPU-9250, içinde MPU-6500 bulunan
//   ve aynı register düzenini kullanan çiptir. MPU-6500'ün kendi belgeleri 2026-12-21'de üreticinin
//   sitesinden indirilemediği için ayrıca doğrulanamadı. Doğrulanamayan değerler aşağıda ayrıca belirtildi.

// AD0 ucu GND'deyken çipin I2C adresi. İki ailede de aynıdır.
constexpr uint8_t MPU6050_I2C_ADDRESS = 0x68;

// ---- Register adresleri ----
// MPU-6050'de ivme ve dönü hızı filtresi; MPU-6500 ailesinde yalnız dönü hızı ve sıcaklık filtresi.
constexpr uint8_t MPU6050_REGISTER_CONFIG = 0x1A;
// İvme ölçme aralığı ayarı.
constexpr uint8_t MPU6050_REGISTER_ACCEL_CONFIG = 0x1C;
// Yalnız MPU-6500 ailesinde var: ivme filtresi ayarı (ACCEL_CONFIG 2).
constexpr uint8_t MPU6500_REGISTER_ACCEL_CONFIG_2 = 0x1D;
// Ölçüm verisinin ilk register'ı (ACCEL_XOUT_H). Buradan başlayan 14 bayt sırasıyla
// ivme X, Y, Z, sıcaklık, dönü X, Y, Z değerleridir; her değer 2 bayt, önce yüksek bayt.
constexpr uint8_t MPU6050_REGISTER_DATA_START = 0x3B;
// Güç yönetimi. Çip açıldığında MPU-6050'de 0x40 (uyku), MPU-9250'de 0x01 okunur.
constexpr uint8_t MPU6050_REGISTER_PWR_MGMT_1 = 0x6B;
// Kimlik register'ı.
constexpr uint8_t MPU6050_REGISTER_WHO_AM_I = 0x75;

// ---- Kimlik değerleri ----
// Belgeden doğrulandı.
constexpr uint8_t MPU6050_WHO_AM_I_MPU6050 = 0x68;
// Belgeden doğrulanamadı; MPU-6500'ün bilinen kimlik değeri.
constexpr uint8_t MPU6050_WHO_AM_I_MPU6500 = 0x70;
// Belgeden doğrulandı (RM-MPU-9250A).
constexpr uint8_t MPU6050_WHO_AM_I_MPU9250 = 0x71;

// ---- Yazılan ayar değerleri ----
// Uykudan çıkar, saat kaynağı olarak iç osilatörü kullan.
constexpr uint8_t MPU6050_PWR_MGMT_1_AWAKE = 0x00;
// İvme ölçme aralığı ±4 g (bit 4:3 = 01). Bu aralıkta 1 g, 8192 ham birimdir.
constexpr uint8_t MPU6050_ACCEL_CONFIG_4G = 0x08;
// CONFIG register'ına yazılan filtre ayarı (DLPF_CFG = 1). MPU-6050'de ivme bant genişliği 184 Hz olur.
// MPU-6500 ailesinde bu değer dönü hızı filtresini 184 Hz yapar ve ivmeyi etkilemez.
constexpr uint8_t MPU6050_CONFIG_DLPF_184HZ = 0x01;
// Yalnız MPU-6500 ailesi: ACCEL_CONFIG 2 değeri. Bit 3 (accel_fchoice_b) 0, A_DLPF_CFG = 1.
// RM-MPU-9250A tablosuna göre ivme bant genişliği 184 Hz olur. Açılış değeri 0x00'dır ve
// bant genişliği 460 Hz'dir.
constexpr uint8_t MPU6500_ACCEL_CONFIG_2_DLPF_184HZ = 0x01;

// Çip uyanırken ilk ölçümün hazır olması için beklenen süre.
constexpr uint32_t MPU6050_WAKE_DELAY_MS = 50;

// ---- Ham değerden birime çevirme ----
constexpr float MPU6050_ACCEL_LSB_PER_G = 8192.0f;
// Dönü hızı aralığı değiştirilmedi; açılış ayarı ±250 °/s'dir ve bu aralıkta 1 °/s, 131 ham birimdir.
constexpr float MPU6050_GYRO_LSB_PER_DEGREES_PER_SECOND = 131.0f;

// Kimlik değerine göre çip ailesi.
enum class MpuModel : uint8_t {
  // Kimlik henüz okunmadı ya da okunamadı.
  NotDetected,
  // WHO_AM_I = 0x68.
  Mpu6050,
  // WHO_AM_I = 0x70 (MPU-6500) ya da 0x71 (MPU-9250).
  Mpu6500Family,
  // Bilinmeyen bir kimlik değeri. MPU-6050 gibi kullanılır.
  Unknown,
};

// Yalnız ivme örneği (6 bayt). Titreşim ölçümünde kullanılır; okuması daha kısa sürer.
struct MpuAccelSample {
  int16_t x;
  int16_t y;
  int16_t z;
};

// Bütün ölçüm verisi (14 bayt): ivme, sıcaklık ve dönü hızı. Değerler ham register değerleridir.
struct MpuFullSample {
  int16_t accelX;
  int16_t accelY;
  int16_t accelZ;
  int16_t temperature;
  int16_t gyroX;
  int16_t gyroY;
  int16_t gyroZ;
};

// Bir register'a bir bayt yazar. Çip yazmayı onaylarsa true döner.
bool mpuWriteRegister(uint8_t registerAddress, uint8_t value);

// firstRegister'dan başlayarak count bayt okur. count baytın hepsi gelirse true döner.
bool mpuReadRegisters(uint8_t firstRegister, uint8_t* buffer, size_t count);

// Kimlik değerinden çip ailesini bulur.
MpuModel mpuModelFromIdentity(uint8_t identity);

// Kimliği okur ve çip ailesini kaydeder. Sonra çipi uyandırır, ±4 g aralığını ve 184 Hz filtreyi
// yazar. MPU-6500 ailesinde ivme filtresi için ACCEL_CONFIG 2 register'ı da yazılır.
// Kimlik okunup bütün yazmalar başarılı olursa true döner.
bool mpuConfigure();

// İvme aralığı ayarını geri okur. Çipin gücü kesilip gelirse bütün ayarlar açılış değerine döner ve
// ivme ±2 g aralığında, yani iki katı büyük okunur; bu denetim o durumu yakalar.
// Ayar okunamazsa da false döner.
bool mpuSettingsIntact();

// mpuConfigure'ın kaydettiği çip ailesi.
MpuModel mpuDetectedModel();

bool mpuReadAccel(MpuAccelSample& sample);
bool mpuReadFull(MpuFullSample& sample);

float mpuAccelToG(int16_t raw);
float mpuGyroToDegreesPerSecond(int16_t raw);

// Sıcaklığı kaydedilmiş çip ailesine göre dereceye çevirir.
//   MPU-6050 (RM-MPU-6000A): °C = ham / 340 + 36,53.
//   MPU-6500 ailesi (RM-MPU-9250A): °C = (ham - RoomTemp_Offset) / Temp_Sensitivity + 21.
//   Belgede Temp_Sensitivity ve RoomTemp_Offset sayıları verilmiyor; bunlar çipin veri sayfasındadır.
//   Kodda kullanılan 333,87 ve 0 değerleri MPU-9250 veri sayfasının bilinen değerleridir ve bu
//   oturumda belgeden doğrulanamadı.
//   Çip ailesi bilinmiyorsa MPU-6050 formülü kullanılır.
float mpuTemperatureToCelsius(int16_t raw);
