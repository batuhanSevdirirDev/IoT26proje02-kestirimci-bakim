#pragma once

#include "common_texts.h"

// Fan ve titreşim testinin seri ekrana yazdığı metinler. Bütün testlerin ortak kullandığı
// metinler common_texts.h dosyasındadır.
//
// İki tür metin vardır:
// TEXT_ ve CHECK_ ile başlayanlar logLine ya da snprintf'e biçim olarak verilir. Bunların
// içinde yüzde işareti yazdırmak için %% kullanılır.
// STEP_ ve MODEL_ ile başlayanlar düz metindir ve biçimdeki bir %s yerine konur. Bunların
// içinde yüzde işareti tek % olarak yazılır.

// ---- Başlık ----
constexpr char TEXT_TITLE[] = "IoT26proje02 fan ve titreşim testi";
constexpr char TEXT_PINS[] =
    "Pinler: fan INA GPIO%u, fan INB GPIO%u, MPU SDA GPIO%u, MPU SCL GPIO%u";
constexpr char TEXT_TEST_PLAN[] =
    "Fan sırayla kapalı, %%40, %%70, %%100 ve yeniden kapalı konumda çalışır. Her kademede ham "
    "ivme örnekleri ve 1 saniyelik %lu titreşim ölçümü yazdırılır. Test yaklaşık 45 saniye sürer. "
    "Bu sürede breadboard'a ve masaya dokunmayın.";
constexpr char TEXT_I2C_BEGIN_FAILED[] = "I2C hattı açılamadı (Wire.begin başarısız). Test yapılmadı.";
constexpr char TEXT_TEST_STOPPED[] =
    "MPU-6050'ye ulaşılamadığı için test burada durdu; fan çalıştırılmadı. Bağlantıyı mpu_test "
    "hedefiyle denetleyip RST düğmesine basın.";

// ---- Adım başlıkları ----
constexpr char STEP_TITLE_MPU[] = "MPU bağlantısı ve ayarlar";
constexpr char STEP_TITLE_OFF_BEFORE[] = "Fan kapalı";
constexpr char STEP_TITLE_OFF_AFTER[] = "Fan yeniden kapalı";
constexpr char TEXT_STEP_TITLE_RUNNING[] = "Fan ileri %%%d";

// ---- MPU ----
constexpr char MODEL_MPU6050[] = "MPU-6050";
constexpr char MODEL_MPU6500_FAMILY[] = "MPU-6500 ailesi";
constexpr char MODEL_UNKNOWN[] = "bilinmeyen çip";
constexpr char CHECK_MPU_READY[] =
    "MPU bulundu ve ayarlandı: %s, ±4 g, ivme filtresi 184 Hz.";
constexpr char CHECK_MPU_FAILED[] =
    "MPU ayarlanamadı: kimlik okunamadı ya da register yazılamadı.";

// ---- Kademe ölçümü ----
constexpr char TEXT_SOFT_START[] = "  Fan duruştan kalktığı için güç 5'er yüzde artırılarak açıldı.";
constexpr char TEXT_WAIT_SETTLE[] = "  Titreşimin oturması için %lu ms bekleniyor.";
constexpr char TEXT_RAW_HEADER[] =
    "  Ham ivme örnekleri: %lu örnek, %lu µs arayla. Her değer (X Y Z) ham sayıdır; 8192 = 1 g.";
constexpr char TEXT_RAW_ROW_START[] = "    %03lu:";
constexpr char TEXT_RAW_ROW_SAMPLE[] = " (%6d %6d %6d)";
constexpr char TEXT_RAW_ROW_FAILED[] = " (okuma hatası)";
constexpr char TEXT_RAW_DURATION[] = "  Ham örnekler %lu µs'de alındı (beklenen %lu µs).";
constexpr char TEXT_WINDOW_HEADER[] =
    "  Titreşim ölçümleri: %lu ölçüm, her biri 1 saniye, 500 örnek.";
constexpr char TEXT_WINDOW_ROW[] =
    "    Ölçüm %lu: titreşim %.4f g | X %+.3f Y %+.3f Z %+.3f g | en büyük ivme büyüklüğü %.3f g | "
    "I2C hata %lu";
constexpr char TEXT_LEVEL_SUMMARY[] =
    "  Özet: titreşim ortalaması %.4f g, en küçük %.4f g, en büyük %.4f g, standart sapma %.4f g.";
constexpr char TEXT_LEVEL_THRESHOLD[] =
    "  Bu kademede kalibrasyon yapılsaydı şartnamedeki μ+3σ eşiği %.4f g olurdu.";
constexpr char TEXT_LEVEL_NO_DATA[] = "  Bu kademede hiç titreşim ölçülemedi.";

// ---- Karşılaştırma ----
constexpr char TEXT_COMPARE_TITLE[] = "\nKarşılaştırma (testin başındaki fan kapalı ölçümüne göre):";
constexpr char TEXT_COMPARE_OFF[] = "  Fan kapalı (başta) : %.4f g";
constexpr char TEXT_COMPARE_ROW[] = "  Fan %%%-3d          : %.4f g, %.1f kat";
constexpr char TEXT_COMPARE_OFF_AFTER[] = "  Fan kapalı (sonda) : %.4f g, %.1f kat";
constexpr char CHECK_I2C_ERRORS_NONE[] = "Testin hiçbir okumasında I2C hatası olmadı.";
constexpr char CHECK_I2C_ERRORS_SOME[] =
    "Test boyunca %lu okumada I2C hatası oldu. Fan titreşimi kabloları ya da lehimi oynatıyor olabilir.";
constexpr char CHECK_DETECTION_PASSED[] =
    "Fan %%100'de titreşim, fan kapalıykenkinin %.1f katı (en az %.0f kat beklenir). Fanın "
    "titreşimi sensöre ulaşıyor; sabitleme yeterli.";
constexpr char CHECK_DETECTION_WARNING[] =
    "Fan %%100'de titreşim, fan kapalıykenkinin %.1f katı (en az %.0f kat beklenir). Fanın "
    "titreşimi sensöre zayıf ulaşıyor. MPU'yu fana yaklaştırın ya da iki kartı daha sıkı bağlayın.";
constexpr char CHECK_FINAL_OFF_PASSED[] =
    "Fan durunca titreşim başlangıç düzeyine döndü: %.1f kat (en fazla %.0f kat).";
constexpr char CHECK_FINAL_OFF_WARNING[] =
    "Fan durunca titreşim başlangıç düzeyine dönmedi: %.1f kat (en fazla %.0f kat). Fan hâlâ "
    "dönüyor olabilir ya da bir kart gevşemiş olabilir.";
constexpr char CHECK_COMPARE_MISSING[] =
    "Fan kapalıyken titreşim ölçülemediği için karşılaştırma yapılamadı.";

// ---- Sonuç ----
constexpr char TEXT_TEST_END[] =
    "Test bitti, fan kapalı. Testi yeniden çalıştırmak için RST düğmesine basın.";
constexpr char TEXT_MONITOR_START[] =
    "Bundan sonra fan kapalıyken her saniye titreşim ölçülüp yazdırılır.";
constexpr char TEXT_MONITOR_LINE[] = "İzleme (fan kapalı): titreşim %.4f g | I2C hata %lu";
