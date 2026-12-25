#pragma once

// Fan modülü (L9110) ile akım sensörünü (ACS712) birlikte sınayan doğrulama testi.
//
// Test sırası:
//   1. Fan kapalı: ham örnekler okunur, sensörün sıfır noktası ölçülüp kaydedilir.
//   2. Fan kapalı: 10 ölçümle gürültü bulunur ve akım var sayılma eşiği hesaplanır.
//   3. İleri %40, yumuşak kalkışla.
//   4. İleri %70.
//   5. İleri %100.
//   6. Dur.
//   7. Geri %70, yumuşak kalkışla.
//   8. Dur.
// Her adımda ham örnekler, ortalama gerilim ve akım yazdırılır, ardından adımın denetimi yapılır.
// En sonda bütün denetimlerin sonucu ve gözle doğrulanacak maddeler yazdırılır.
//
// Test yaklaşık 20 saniye sürer ve bu sürede işlemciyi meşgul eder. Bu yüzden yalnız
// açılışta çağrılmalıdır. currentSensorBegin ve fanBegin bu işlevden önce çağrılmış olmalıdır.
void runValidationTest();

// Fan kapalıyken akım sensörünü bir kez ölçer ve tek satır yazdırır.
// Ölçüm 50 ms sürer. Test bittikten sonra ana döngüde çağrılır.
void printMonitorLine();
