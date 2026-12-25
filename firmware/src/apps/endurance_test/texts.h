#pragma once

#include "common_texts.h"

// Uzun süreli testin seri ekrana yazdığı metinler. Bütün testlerin ortak kullandığı metinler
// common_texts.h dosyasındadır.
//
// İki tür metin vardır:
// TEXT_ ve CHECK_ ile başlayanlar logLine'a biçim olarak verilir. Bunların içinde yüzde işareti
// yazdırmak için %% kullanılır.
// STEP_, PHASE_, CHANNEL_ ve MODEL_ ile başlayanlar düz metindir ve biçimdeki bir %s yerine konur.

// ---- Başlık ----
constexpr char TEXT_TITLE[] = "IoT26proje02 uzun süreli test (akım, titreşim ve sıcaklık)";
constexpr char TEXT_PLAN_1[] =
    "Plan: ısınma %lu sn (%%%d), kalibrasyon %lu pencere, normal çalışma %lu sn (%%%d), "
    "%lu anomali denemesi (%lu sn %%%d, sonra %lu sn %%%d).";
constexpr char TEXT_PLAN_TEMPERATURE[] =
    "Sıcaklık için: başta fan kapalı %lu sn, anomali denemelerinden sonra %%%d'te %lu sn, en sonda "
    "fan kapalı %lu sn.";
constexpr char TEXT_PLAN_2[] =
    "Eşik kuralı ürünle aynı: titreşim μ+%.0fσ (en az pay ortalamanın %%%.0f'u), akım μ+%.0fσ (en az pay %.0f mA); "
    "art arda %lu pencere eşiği aşarsa alarm başlar, %lu pencere aşmazsa biter.";
constexpr char TEXT_PWM_FREQUENCY[] =
    "Fanın PWM frekansı %lu Hz (ürünle aynı). Akım örnekleri bu frekansta PWM'e kilitlenmez.";
constexpr char TEXT_PLAN_3[] =
    "Toplam süre yaklaşık %lu dakika. Bu sürede breadboard'a ve masaya dokunmayın.";
constexpr char TEXT_DATA_FORMAT[] =
    "Her saniye bir VERI satırı yazılır. Sütunlar (; ile ayrılmış): VERI; saniye; faz; pwm; "
    "akim_mA; titresim_g; akim_esik_ustu; titresim_esik_ustu; akim_alarm; titresim_alarm; i2c_hata";
constexpr char TEXT_DATA_FORMAT_TEMPERATURE[] = "Son iki sütun: sicaklik_C; pt100_ariza (0: arıza yok)";
constexpr char TEXT_I2C_BEGIN_FAILED[] = "I2C hattı açılamadı (Wire.begin başarısız). Test yapılmadı.";
constexpr char TEXT_SENSOR_BEGIN_FAILED[] = "Akım sensörü başlatılamadı. Test yapılmadı.";
constexpr char TEXT_TEST_STOPPED[] = "Test burada durdu ve fan kapatıldı. Sebebi yukarıdaki KALDI satırında.";

// ---- Adım başlıkları ----
constexpr char STEP_TITLE_MPU[] = "MPU bağlantısı ve ayarlar";
constexpr char STEP_TITLE_PT100[] = "MAX31865 ve PT100 bağlantısı";
constexpr char STEP_TITLE_ZERO[] = "Akım sensörünün sıfır noktası (fan kapalı)";
constexpr char STEP_TITLE_REST[] = "Başlangıç sıcaklığı (fan kapalı)";
constexpr char STEP_TITLE_WARMUP[] = "Isınma (fan normal güçte)";
constexpr char STEP_TITLE_CALIBRATION[] = "Kalibrasyon (fan normal güçte)";
constexpr char STEP_TITLE_NORMAL[] = "Normal çalışma (alarm çıkmamalı)";
constexpr char STEP_TITLE_ANOMALY[] = "Anomali denemeleri (alarm çalmalı, sonra kapanmalı)";
constexpr char STEP_TITLE_FULL_POWER[] = "Sürekli yüksek güç (ısınma)";
constexpr char STEP_TITLE_COOLDOWN[] = "Soğuma (fan kapalı)";

// ---- Faz adları (VERI satırlarında) ----
constexpr char PHASE_REST[] = "baslangic";
constexpr char PHASE_WARMUP[] = "isinma";
constexpr char PHASE_CALIBRATION[] = "kalibrasyon";
constexpr char PHASE_NORMAL[] = "normal";
constexpr char PHASE_ANOMALY[] = "anomali";
constexpr char PHASE_RECOVERY[] = "donus";
constexpr char PHASE_FULL_POWER[] = "tam_guc";
constexpr char PHASE_COOLDOWN[] = "soguma";

constexpr char CHANNEL_CURRENT[] = "akım";
constexpr char CHANNEL_VIBRATION[] = "titreşim";

// ---- MPU ve sıfır noktası ----
constexpr char MODEL_MPU6050[] = "MPU-6050";
constexpr char MODEL_MPU6500_FAMILY[] = "MPU-6500 ailesi";
constexpr char MODEL_UNKNOWN[] = "bilinmeyen çip";
constexpr char CHECK_MPU_READY[] = "MPU bulundu ve ayarlandı: %s.";
constexpr char CHECK_MPU_FAILED[] = "MPU ayarlanamadı: kimlik okunamadı ya da register yazılamadı.";
constexpr char CHECK_PT100_READY[] = "PT100 okunuyor: %.2f °C.";
constexpr char CHECK_PT100_FAILED[] =
    "PT100 okunamadı (arıza 0x%02X). Bağlantıyı pt100_test ile denetleyin.";
constexpr char TEXT_WAIT_STOP[] = "  Fanın tamamen durması için %lu ms bekleniyor.";
constexpr char CHECK_ZERO_PASSED[] = "Akım sıfır noktası %.1f mV, beklenen aralık %.0f-%.0f mV.";
constexpr char CHECK_ZERO_FAILED[] =
    "Akım sıfır noktası %.1f mV, beklenen aralık %.0f-%.0f mV dışında. ACS712 bağlantısını kontrol edin.";

// ---- Satırlar ----
constexpr char TEXT_DATA_LINE[] = "VERI;%lu;%s;%d;%.1f;%.4f;%d;%d;%d;%d;%lu;%s;%u";
// Penceredeki ivme örneklerinin yeterince okunamadığı durum: titreşim sütununa "gecersiz" yazılır.
constexpr char TEXT_DATA_LINE_NO_VIBRATION[] = "VERI;%lu;%s;%d;%.1f;gecersiz;%d;%d;%d;%d;%lu;%s;%u";
// Sıcaklık sütunu: geçerli okumada sayı, geçersiz okumada "gecersiz".
constexpr char TEXT_TEMPERATURE_VALUE[] = "%.2f";
constexpr char TEXT_TEMPERATURE_INVALID[] = "gecersiz";
constexpr size_t TEMPERATURE_TEXT_BUFFER_SIZE = 16;
constexpr char TEXT_MINUTE_TEMPERATURE[] =
    "ÖZET %s, %lu. dakika: sıcaklık ort %.2f °C (%.2f-%.2f), geçerli okuma %lu";
constexpr char TEXT_MINUTE_SUMMARY[] =
    "ÖZET %s, %lu. dakika: akım ort %.1f mA (%.1f-%.1f) | titreşim ort %.4f g (%.4f-%.4f) | "
    "eşik üstü pencere: akım %lu, titreşim %lu | geçersiz pencere %lu";
constexpr char TEXT_MINUTE_SUMMARY_NO_THRESHOLD[] =
    "ÖZET %s, %lu. dakika: akım ort %.1f mA (%.1f-%.1f) | titreşim ort %.4f g (%.4f-%.4f) | "
    "geçersiz pencere %lu";
constexpr char TEXT_ALARM_START[] = "ALARM BAŞLADI: %s, saniye %lu, değer %.4f, eşik %.4f";
constexpr char TEXT_ALARM_END[] = "ALARM BİTTİ: %s, saniye %lu, değer %.4f, eşik %.4f";

// ---- Kalibrasyon ----
constexpr char TEXT_CALIBRATION_RESULT[] =
    "  %s: ortalama %.4f, standart sapma %.4f, 3σ = %.4f, en küçük pay %.4f; eşik %.4f (%s)";
constexpr char TEXT_THRESHOLD_FROM_SIGMA[] = "3σ belirledi";
constexpr char TEXT_THRESHOLD_FROM_MARGIN[] = "en küçük pay belirledi";
constexpr char CHECK_CALIBRATION_PASSED[] =
    "Kalibrasyon %lu geçerli pencereyle tamamlandı (%lu pencere denendi).";
constexpr char CHECK_CALIBRATION_FAILED[] =
    "Kalibrasyon için %lu pencerede yalnız %lu geçerli pencere toplandı (%lu gerekli).";

// ---- Anomali denemeleri ----
constexpr char TEXT_CYCLE_HEADER[] = "  Deneme %lu/%lu: fan %%%d'e çıkarıldı (saniye %lu).";
constexpr char TEXT_CYCLE_RECOVERY[] = "  Deneme %lu/%lu: fan %%%d'e döndürüldü (saniye %lu).";
constexpr char TEXT_CYCLE_RESULT[] =
    "  Deneme %lu sonucu: akım alarmı %s, titreşim alarmı %s.";
constexpr char TEXT_LATENCY_START[] = "%lu sn'de başladı";
constexpr char TEXT_LATENCY_START_AND_END[] = "%lu sn'de başladı, dönüşten %lu sn sonra bitti";
constexpr char TEXT_LATENCY_STARTED_NOT_ENDED[] = "%lu sn'de başladı, dönüş süresinde bitmedi";
constexpr char TEXT_LATENCY_NONE[] = "başlamadı";
constexpr size_t LATENCY_TEXT_BUFFER_SIZE = 72;

// ---- Sonuç denetimleri ----
constexpr char TEXT_RESULTS_TITLE[] = "  Normal çalışmanın değerlendirmesi:";
constexpr char TEXT_NORMAL_EXTREMES[] =
    "  Normal çalışmada en yüksek akım %.1f mA (eşik %.1f, kalan pay %.1f mA); en yüksek titreşim "
    "%.4f g (eşik %.4f, kalan pay %.4f g).";
constexpr char TEXT_NORMAL_DRIFT[] =
    "  Normal çalışmada ilk dakika ile son dakika arasındaki fark: akım %+.1f mA, titreşim %+.4f g.";
constexpr char CHECK_FALSE_ALARM_NONE[] =
    "Normal çalışmada (%lu sn) %s için yanlış alarm çıkmadı. Eşiği aşan tek pencere sayısı: %lu.";
constexpr char CHECK_FALSE_ALARM_SOME[] =
    "Normal çalışmada (%lu sn) %s için %lu yanlış alarm çıktı. Eşiği aşan pencere sayısı: %lu. "
    "Eşik ya da pay yetersiz.";
constexpr char CHECK_DRIFT_PASSED[] =
    "Akım normal çalışma boyunca %+.1f mA kaydı; en küçük pay %.0f mA'den küçük.";
constexpr char CHECK_DRIFT_WARNING[] =
    "Akım normal çalışma boyunca %+.1f mA kaydı; bu, en küçük payın (%.0f mA) yarısından büyük. "
    "Daha uzun çalışmada yanlış alarm çıkabilir.";
constexpr char CHECK_DETECTION_ALL[] =
    "%s alarmı %lu anomali denemesinin hepsinde çaldı; en geç %lu sn'de.";
constexpr char CHECK_DETECTION_MISSED[] =
    "%s alarmı %lu anomali denemesinin yalnız %lu tanesinde çaldı.";
constexpr char CHECK_CLEAR_ALL[] =
    "%s alarmı, çaldığı her denemede fan normale dönünce kapandı; en geç %lu sn'de.";
constexpr char CHECK_CLEAR_MISSED[] =
    "%s alarmı, çaldığı %lu denemenin %lu tanesinde dönüş süresi içinde kapanmadı.";
constexpr char CHECK_WINDOWS_CLEAN[] =
    "%lu pencerenin hepsi geçerli ve zamanında: I2C hatası %lu, geçersiz pencere 0, yavaş pencere %lu.";
constexpr char CHECK_WINDOWS_PROBLEM[] =
    "%lu pencerenin %lu tanesi geçersiz, %lu tanesi yavaş; toplam I2C hatası %lu.";

// ---- Sıcaklık ----
constexpr char TEXT_FULL_POWER_CURRENT[] =
    "  Sürekli %%%d güçte akım: ilk dakika %.1f mA, son dakika %.1f mA (fark %+.1f mA).";
constexpr char TEXT_TEMPERATURE_TITLE[] =
    "  Sıcaklığın değerlendirmesi (her fazın son dakikasının ortalaması; fark başlangıca göre):";
constexpr char TEXT_TEMPERATURE_REST[] = "  Başlangıç, fan kapalı: %.2f °C";
constexpr char TEXT_TEMPERATURE_FAN[] = "  Fan %%%d, faz sonu: %.2f °C (%+.2f)";
constexpr char TEXT_TEMPERATURE_COOLDOWN[] = "  Soğuma sonu, fan kapalı: %.2f °C (%+.2f)";
constexpr char TEXT_TEMPERATURE_NOISE[] =
    "  Sıcaklık okumasının gürültüsü: fan kapalıyken %.3f °C, fan %%%d'teyken %.3f °C.";
constexpr char TEXT_TEMPERATURE_NOTE[] =
    "  Not: oda sıcaklığı ayrıca ölçülmedi; 1 °C civarındaki farklar odadan kaynaklanabilir.";
constexpr char CHECK_TEMPERATURE_READS_PASSED[] = "%lu sıcaklık okumasının hepsi geçerli.";
constexpr char CHECK_TEMPERATURE_READS_FAILED[] =
    "%lu sıcaklık okumasının %lu tanesi geçersiz. VERI satırlarının son sütununa bakın.";
constexpr char CHECK_TEMPERATURE_STEP_PASSED[] =
    "Sıcaklıkta sıçrama yok: art arda iki okuma arasındaki en büyük fark %.2f °C (sınır %.1f).";
constexpr char CHECK_TEMPERATURE_STEP_FAILED[] =
    "Sıcaklıkta sıçrama var: art arda iki okuma arasındaki en büyük fark %.2f °C (sınır %.1f). "
    "Gevşek uç ya da motorun gürültüsü olabilir.";
constexpr char CHECK_TEMPERATURE_LIMIT_PASSED[] =
    "En yüksek sıcaklık %.2f °C; %.0f °C'lik alarm eşiğinin altında.";
constexpr char CHECK_TEMPERATURE_LIMIT_FAILED[] =
    "En yüksek sıcaklık %.2f °C; %.0f °C'lik alarm eşiğine ulaştı.";

// ---- Sonuç ----
constexpr char TEXT_TEST_END[] =
    "Test bitti, fan kapalı. Log dosyasındaki VERI satırları elektronik tabloya aktarılabilir.";
