#pragma once

#include "common_texts.h"

// MPU-6050 testinin seri ekrana yazdığı metinler. Bütün testlerin ortak kullandığı metinler
// common_texts.h dosyasındadır.
//
// İki tür metin vardır:
// TEXT_ ve CHECK_ ile başlayanlar logLine'a biçim olarak verilir. Bunların içinde yüzde
// işareti yazdırmak için %% kullanılır.
// STEP_, MODEL_, REGISTER_NAME_ ve LEVEL_ ile başlayanlar düz metindir ve biçimdeki bir %s
// yerine konur. Bunların içinde yüzde işareti tek % olarak yazılır.

// ---- Başlık ----
constexpr char TEXT_TITLE[] = "IoT26proje02 MPU-6050 doğrulama testi";
constexpr char TEXT_PINS[] = "Pinler: SDA GPIO%u, SCL GPIO%u, I2C hızı %lu Hz, MPU-6050 adresi 0x%02X";
constexpr char TEXT_TEST_PLAN[] =
    "Test kendiliğinden ilerler. Kartın konumu önemli değil; titreşim ölçümü yerçekimini ve "
    "kartın yönünü sonuçtan çıkarır. \"Yapılacak\" satırlarında yazanı yapın.";
constexpr char TEXT_I2C_BEGIN_FAILED[] = "I2C hattı açılamadı (Wire.begin başarısız). Test yapılmadı.";
constexpr char TEXT_TEST_STOPPED[] =
    "MPU-6050'ye ulaşılamadığı için test burada durdu. Bağlantıyı düzeltip RST düğmesine basın.";

// ---- Adım başlıkları ----
constexpr char STEP_TITLE_SCAN[] = "I2C taraması";
constexpr char STEP_TITLE_IDENTITY[] = "Kimlik register'ı (WHO_AM_I)";
constexpr char STEP_TITLE_CONFIGURE[] = "Ayarları yazma ve geri okuma";
constexpr char STEP_TITLE_RAW[] = "Ham örnekler";
constexpr char STEP_TITLE_REST[] = "Kart dururken ölçüm";
constexpr char STEP_ACTION_REST[] =
    "kartı herhangi bir konumda bir yere bırakın ve geri sayım bitince dokunmayın.";
constexpr char STEP_TITLE_TAP[] = "Vurma testi";
constexpr char STEP_ACTION_TAP[] =
    "geri sayım bitince 5 saniye boyunca kartın durduğu yüzeye parmağınızla hafifçe vurun.";

// ---- I2C taraması ----
constexpr char TEXT_SCAN_FOUND_KNOWN[] = "  Cihaz bulundu: 0x%02X (%s)";
constexpr char TEXT_SCAN_FOUND_UNKNOWN[] = "  Cihaz bulundu: 0x%02X";
constexpr char TEXT_SCAN_COUNT[] = "  Toplam %u cihaz bulundu.";
constexpr char CHECK_SCAN_PASSED[] = "MPU-6050 0x%02X adresinde ilk taramada cevap verdi.";
constexpr char CHECK_SCAN_FOUND_LATE[] =
    "MPU-6050 0x%02X adresinde ilk taramada bulunamadı, %lu. taramada bulundu. Bağlantı kararsız "
    "olabilir; pinler lehimli değilse kart çevrilirken temas kopabilir.";
constexpr char TEXT_SCAN_PROBLEM_WRONG_ADDRESS[] =
    "  MPU-6050 0x69 adresinde. AD0 ucu 3,3 V'a bağlı ya da boşta kalınca 3,3 V'a çekiliyor. "
    "AD0 ucunu GND'ye bağlayın.";
constexpr char TEXT_SCAN_PROBLEM_NOTHING[] =
    "  I2C hattında hiç cihaz yok. SDA (GPIO21), SCL (GPIO22), VCC (3,3 V) ve GND bağlantılarını "
    "kontrol edin. SDA ile SCL'nin yer değiştirmediğinden emin olun.";
constexpr char TEXT_SCAN_PROBLEM_MISSING[] =
    "  I2C hattında cihaz var ama 0x%02X adresinde cevap yok. Bulunan adreslere bakın.";

// ---- Hat seviyesi teşhisi ----
constexpr char LEVEL_HIGH[] = "HIGH";
constexpr char LEVEL_LOW[] = "LOW";
constexpr char TEXT_LINE_LEVELS[] =
    "  Hat seviyeleri (I2C kapalıyken, ESP32'nin iç aşağı çekme direnci açıkken): SDA %s, SCL %s";
constexpr char TEXT_LINE_LEVELS_METHOD[] =
    "  Modülün üstündeki yukarı çekme dirençleri ESP32'nin pinine ulaşıyorsa hat HIGH, "
    "ulaşmıyorsa LOW okunur.";
constexpr char TEXT_LINES_BOTH_HIGH[] =
    "  İki hat da HIGH: modüle güç geliyor ve SDA ile SCL hatları modüle kadar bağlı. "
    "Buna rağmen cevap gelmiyorsa SDA ile SCL yer değiştirmiş olabilir ya da çip bozuk olabilir.";
constexpr char TEXT_LINES_BOTH_LOW[] =
    "  İki hat da LOW: modülün dirençleri ESP32'ye ulaşmıyor. LED yandığına göre modüle güç "
    "geliyor; SDA ve SCL hatlarının ikisi de modüle ulaşmıyor olmalı. Pinlerin modüle temasını "
    "ve kartta doğru pinlere (GPIO21, GPIO22) takıldığını kontrol edin.";
constexpr char TEXT_LINE_SDA_LOW[] =
    "  SDA LOW, SCL HIGH: SDA hattı modüle ulaşmıyor. GPIO21 ile modülün SDA pini arasındaki "
    "teması kontrol edin.";
constexpr char TEXT_LINE_SCL_LOW[] =
    "  SDA HIGH, SCL LOW: SCL hattı modüle ulaşmıyor. GPIO22 ile modülün SCL pini arasındaki "
    "teması kontrol edin.";

// ---- Ters pin taraması ----
constexpr char TEXT_SWAPPED_SCAN_START[] =
    "  Pinler ters çevrilerek bir tarama daha yapılıyor: SDA GPIO22, SCL GPIO21.";
constexpr char TEXT_SWAPPED_SCAN_FOUND[] =
    "  Ters pinlerle %u cihaz bulundu. SDA ve SCL kabloları yer değiştirmiş: modülün SDA pini "
    "GPIO21'e, SCL pini GPIO22'ye gitmeli. Kabloları değiştirince test kendiliğinden devam eder.";
constexpr char TEXT_SWAPPED_SCAN_NOTHING[] =
    "  Ters pinlerle de cihaz bulunamadı. Kablolar ters takılmamış.";

// ---- Sürekli tarama ----
constexpr char TEXT_CONTINUOUS_SCAN_START[] =
    "  Tarama %lu ms'de bir tekrarlanacak. MPU-6050 art arda %lu taramada bulununca test devam "
    "eder. Bu sırada modülü bastırıp oynatarak temasın ne zaman kurulduğunu görebilirsiniz.";
constexpr char TEXT_CONTINUOUS_SCAN_MISSING[] =
    "  Tarama %lu: MPU-6050 bulunamadı (hatta %u cihaz var) | SDA %s, SCL %s";
constexpr char TEXT_CONTINUOUS_SCAN_FOUND[] =
    "  Tarama %lu: MPU-6050 bulundu (art arda %lu/%lu) | SDA %s, SCL %s";

// ---- Kimlik ----
constexpr char TEXT_IDENTITY_VALUE[] = "  WHO_AM_I = 0x%02X: %s";
constexpr char MODEL_MPU6050[] = "MPU-6050";
constexpr char MODEL_MPU6500_FAMILY[] = "MPU-6500 ailesi (0x70 MPU-6500, 0x71 MPU-9250)";
constexpr char MODEL_UNKNOWN[] = "bilinmeyen çip";
constexpr char CHECK_IDENTITY_MPU6050[] = "WHO_AM_I 0x%02X: MPU-6050.";
constexpr char CHECK_IDENTITY_MPU6500[] =
    "WHO_AM_I 0x%02X: modül MPU-6050 diye satılmış ama üstünde MPU-6500 ailesinden bir çip var. "
    "Bu çip aynı adreste ve aynı ivme register'larıyla çalışır; kod ivme filtresini ve sıcaklık "
    "formülünü bu çipe göre ayarladı.";
constexpr char CHECK_IDENTITY_UNKNOWN[] =
    "WHO_AM_I 0x%02X bilinen bir değer değil (MPU-6050'de 0x68, MPU-6500'de 0x70, MPU-9250'de 0x71). "
    "Çip MPU-6050 gibi kullanılacak; ölçümler sonraki adımlarda doğrulanır.";
constexpr char CHECK_IDENTITY_READ_FAILED[] = "WHO_AM_I okunamadı. Çip adresine cevap verdi ama okumada hata oluştu.";

// ---- Ayarlar ----
constexpr char TEXT_POWER_BEFORE[] =
    "  Ayar yazılmadan önce PWR_MGMT_1 = 0x%02X. Çipe yeni güç verildiyse MPU-6050'de 0x40 (uyku), "
    "MPU-6500 ailesinde 0x01 okunur. Modül güçte kalıp yalnız ESP32 yeniden başladıysa önceki "
    "ayar olan 0x00 okunur.";
constexpr char TEXT_POWER_BEFORE_FAILED[] = "  Ayar yazılmadan önce PWR_MGMT_1 okunamadı.";
constexpr char TEXT_REGISTER_READBACK[] = "  %s (0x%02X): yazılan 0x%02X, okunan 0x%02X";
constexpr char TEXT_REGISTER_READBACK_FAILED[] = "  %s (0x%02X): yazılan 0x%02X, okunamadı";
constexpr char REGISTER_NAME_PWR_MGMT_1[] = "PWR_MGMT_1";
constexpr char REGISTER_NAME_ACCEL_CONFIG[] = "ACCEL_CONFIG";
constexpr char REGISTER_NAME_CONFIG[] = "CONFIG";
constexpr char REGISTER_NAME_ACCEL_CONFIG_2[] = "ACCEL_CONFIG 2";
constexpr char TEXT_FILTER_MPU6050[] =
    "  İvme filtresi CONFIG register'ında: 184 Hz.";
constexpr char TEXT_FILTER_MPU6500[] =
    "  MPU-6500 ailesinde CONFIG yalnız dönü hızını süzer. İvme filtresi ACCEL_CONFIG 2 register'ında: "
    "184 Hz. Yazılmasaydı açılış değeriyle 460 Hz kalırdı.";
constexpr char CHECK_CONFIGURE_PASSED[] =
    "Ayarlar yazıldı ve geri okununca aynı çıktı: uyanık, ±4 g, ivme filtresi 184 Hz.";
constexpr char CHECK_CONFIGURE_FAILED[] =
    "Ayarlar yazılamadı ya da geri okunan değer farklı. I2C yazma çalışmıyor olabilir.";

// ---- Ham örnekler ----
constexpr char TEXT_RAW_HEADER[] =
    "  %lu örnek, %lu ms arayla. Değerler çipin register'larından okunan ham sayılardır.";
constexpr char TEXT_RAW_COLUMNS[] =
    "         ivme X  ivme Y  ivme Z | sıcaklık | dönü X  dönü Y  dönü Z";
constexpr char TEXT_RAW_ROW[] = "    %02lu: %6d  %6d  %6d | %8d | %6d  %6d  %6d";
constexpr char TEXT_RAW_ROW_FAILED[] = "    %02lu: okuma hatası";
constexpr char TEXT_RAW_UNITS[] = "  Birime çevirme: ivme / 8192 = g, dönü / 131 = °/s, %s.";
constexpr char TEXT_TEMPERATURE_FORMULA_MPU6050[] = "sıcaklık / 340 + 36,53 = °C (MPU-6050)";
constexpr char TEXT_TEMPERATURE_FORMULA_MPU6500[] =
    "sıcaklık / 333,87 + 21 = °C (MPU-6500 ailesi)";
constexpr char TEXT_RAW_AVERAGE_ACCEL[] =
    "  Ortalama ivme: X %+.3f g, Y %+.3f g, Z %+.3f g, büyüklük %.3f g";
constexpr char TEXT_RAW_AVERAGE_OTHER[] =
    "  Ortalama sıcaklık %.1f °C; ortalama dönü X %+.2f °/s, Y %+.2f °/s, Z %+.2f °/s";
constexpr char TEXT_RAW_GYRO_NOTE[] =
    "  Dönü hızı bu projede kullanılmıyor; değerler yalnız bilgi için yazıldı. Kart dururken "
    "her eksende birkaç °/s okunması normaldir.";
constexpr char CHECK_RAW_READ_FAILED[] = "Ham örneklerin hiçbiri okunamadı.";
constexpr char CHECK_RAW_STUCK[] =
    "%lu ham örneğin ivme değerleri birbirinin aynı. Çip ölçüm yapmıyor; uykuda kalmış olabilir.";
constexpr char CHECK_RAW_CHANGING[] =
    "Ham ivme değerleri örnekten örneğe değişiyor; çip ölçüm yapıyor. Okunamayan örnek: %lu.";
constexpr char CHECK_TEMPERATURE_PASSED[] = "Çip sıcaklığı %.1f °C, makul aralık %.0f-%.0f °C.";
constexpr char CHECK_TEMPERATURE_WARNING[] =
    "Çip sıcaklığı %.1f °C, makul aralık %.0f-%.0f °C dışında. Sıcaklık register'ı yanlış okunuyor olabilir.";

// ---- Geri sayım ----
constexpr char TEXT_COUNTDOWN[] = "  %lu...";

// ---- Dururken ölçüm ----
constexpr char TEXT_VIBRATION_TIMING[] =
    "  Örnekleme: %lu örnek okundu, %lu okuma hatası, I2C %lu kez yeniden açıldı. İlk okumadan "
    "son okumaya %lu µs (beklenen %lu µs), iki okuma arası en uzun süre %lu µs.";
constexpr char TEXT_VIBRATION_AXES[] =
    "  Eksenler: X ortalama %+.4f g (sapma %.4f), Y ortalama %+.4f g (sapma %.4f), "
    "Z ortalama %+.4f g (sapma %.4f)";
constexpr char TEXT_VIBRATION_RESULT[] =
    "  İvmenin büyüklüğü ortalama %.4f g (en küçük %.4f, en büyük %.4f); titreşim %.4f g";
constexpr char CHECK_I2C_ERRORS_NONE[] = "%lu okumanın hiçbirinde I2C hatası olmadı.";
constexpr char CHECK_I2C_ERRORS_SOME[] =
    "%lu okumanın %lu tanesinde I2C hatası oldu. Kablolar uzun ya da gevşek olabilir.";
constexpr char CHECK_I2C_ERRORS_MANY[] =
    "%lu okumanın %lu tanesinde I2C hatası oldu; ölçüm güvenilir değil. Kabloları kontrol edin.";
constexpr char CHECK_TIMING_PASSED[] =
    "Örnekleme istenen hızda: 500 Hz için ölçüm %lu µs sürdü, en uzun aralık %lu µs.";
constexpr char CHECK_TIMING_WARNING[] =
    "Örnekleme istenen hızda değil: ölçüm %lu µs sürdü (beklenen %lu µs), en uzun aralık %lu µs. "
    "Titreşim değeri yine hesaplanır ama örnekler eşit aralıklı değil.";
constexpr char TEXT_GRAVITY_NOTE[] =
    "  Bilgi: ivmenin büyüklüğü %.3f g. Kart dururken bu değer 1 g'ye yakın olmalıdır; farkı "
    "eksenlerin sıfır noktası kaymasından gelir. Titreşim ölçümü ortalamayı çıkardığı için bu "
    "fark titreşimi etkilemez, bu yüzden denetlenmez.";
constexpr char CHECK_REST_VIBRATION_PASSED[] = "Kart dururken titreşim %.4f g, sınır %.3f g.";
constexpr char CHECK_REST_VIBRATION_WARNING[] =
    "Kart dururken titreşim %.4f g, sınır %.3f g. Kart hareket etmiş, masa titriyor ya da "
    "sensörün gürültüsü yüksek.";

// ---- Vurma testi ----
constexpr char TEXT_TAP_START[] = "  Şimdi vurun.";
constexpr char TEXT_TAP_ROW[] = "  Ölçüm %lu: titreşim %.4f g, en büyük ivme büyüklüğü %.3f g";
constexpr char TEXT_TAP_END[] = "  Vurmayı bırakabilirsiniz.";
constexpr char CHECK_TAP_PASSED[] =
    "Vurma algılandı: en büyük titreşim %.4f g, dururken %.4f g, %.1f kat.";
constexpr char CHECK_TAP_WARNING[] =
    "Vurma algılanmadı: en büyük titreşim %.4f g, dururken %.4f g, %.1f kat (en az %.0f kat "
    "beklenir). Masaya vurmadıysanız bu normaldir.";

// ---- Sonuç ----
constexpr char TEXT_TEST_END[] = "Test bitti. Testi yeniden çalıştırmak için RST düğmesine basın.";
constexpr char TEXT_MONITOR_START[] =
    "Bundan sonra her saniye 500 örnekle titreşim ölçülüp yazdırılır. Kartı sallayarak ya da "
    "masaya vurarak değişimi görebilirsiniz.";
constexpr char TEXT_MONITOR_LINE[] =
    "İzleme: titreşim %.4f g | X %+.3f Y %+.3f Z %+.3f g | büyüklük %.3f g | I2C hata %lu";
