#pragma once

// MPU-6050 doğrulama testi.
//
// Test sırası:
//   1. I2C taraması: hattaki cihazlar listelenir, MPU-6050 0x68 adresinde aranır. Bulunamazsa
//      tarama yarım saniyede bir tekrarlanır; cihaz art arda 3 taramada bulununca test devam eder.
//   2. WHO_AM_I register'ı okunur: MPU-6050'de 0x68, MPU-6500 ailesinde 0x70 ya da 0x71.
//   3. Ayarlar yazılır (uyanık, ±4 g, ivme filtresi 184 Hz) ve geri okunup karşılaştırılır.
//      MPU-6500 ailesinde ivme filtresi ayrı bir register'a (ACCEL_CONFIG 2) yazılır.
//   4. 20 ham örnek yazdırılır: ivme, sıcaklık ve dönü hızı register değerleri.
//   5. Kart dururken 1 saniye, 500 Hz ölçüm: I2C hataları, örnekleme süresi ve titreşim.
//      Kartın konumu önemli değildir; titreşim hesabı her eksenin ortalamasını çıkardığı için
//      yerçekimi ve kartın yönü sonuca girmez. Ölçümden önce 5 saniye geri sayılır.
//   6. Vurma testi: 10 saniyelik geri sayımdan sonra kullanıcı yüzeye vururken titreşim
//      değerinin arttığı denetlenir.
// Test hiçbir adımda tuş beklemez.
//
// MPU-6050'nin kimlik register'ı okunabildiyse true döner; o durumda ana döngüde printMpuMonitorLine çağrılabilir.
// i2cBegin bu işlevden önce çağrılmış olmalıdır.
bool runMpuValidationTest();

// 1 saniye boyunca 500 örnekle titreşimi ölçer ve tek satır yazdırır.
void printMpuMonitorLine();
