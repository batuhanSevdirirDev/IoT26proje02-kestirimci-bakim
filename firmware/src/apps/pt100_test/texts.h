#pragma once

#include "common_texts.h"

// PT100 testinin seri ekrana yazdığı metinler. TEXT_ ve CHECK_ ile başlayanlar logLine'a biçim
// olarak verilir. STEP_ ve FAULT_ ile başlayanlar düz metindir.

constexpr char TEXT_TITLE[] = "IoT26proje02 MAX31865 ve PT100 doğrulama testi";
constexpr char TEXT_PINS[] = "Pinler: SCK GPIO%u, MISO (SDO) GPIO%u, MOSI (SDI) GPIO%u, CS GPIO%u";
constexpr char TEXT_WIRING[] = "PT100 bağlantı ayarı: %s (config.h, PT100_THREE_WIRE)";
constexpr char WIRING_THREE[] = "3 telli";
constexpr char WIRING_TWO_OR_FOUR[] = "2 ya da 4 telli";
constexpr char TEXT_COUNTDOWN[] = "  %lu...";
constexpr char TEXT_TEST_STOPPED[] = "Test burada durdu. Bağlantıyı düzeltip RST düğmesine basın.";
constexpr char TEXT_TEST_END[] = "Test bitti. Testi yeniden çalıştırmak için RST düğmesine basın.";

// ---- Adımlar ----
constexpr char STEP_TITLE_LINK[] = "SPI bağlantısı (yazma ve geri okuma)";
constexpr char STEP_TITLE_FAULT[] = "Çipin arıza denetimi";
constexpr char STEP_TITLE_RAW[] = "Ham örnekler ve referans direnci";
constexpr char STEP_TITLE_ROOM[] = "Oda sıcaklığı";
constexpr char STEP_ACTION_ROOM[] =
    "proba dokunmayın. Yanında bir termometre varsa sonucu onunla karşılaştırın.";
constexpr char STEP_TITLE_HEAT[] = "Isıtma";
constexpr char STEP_ACTION_HEAT[] =
    "geri sayım bitince probun metal ucunu avucunuzda sıkıca tutun.";

// ---- SPI ----
constexpr char TEXT_LINK_ROW[] =
    "  Deneme %lu: yazılan 0x%04X, okunan 0x%04X | yazılan 0x%04X, okunan 0x%04X";
constexpr char TEXT_LINK_HINT_ZERO[] =
    "  Okunan değerlerin hepsi 0x0000: modüle güç gelmiyor ya da SDO (GPIO19) teması yok olabilir.";
constexpr char TEXT_LINK_HINT_ONES[] =
    "  Okunan değerlerin hepsi 0xFFFF: SDO (GPIO19) ya da CS (GPIO5) teması yok olabilir.";
constexpr char TEXT_LINK_HINT_OTHER[] =
    "  Okunan değerler yanlış: CLK (GPIO18) ve SDI (GPIO13) uçlarını kontrol edin.";
constexpr char TEXT_LINK_RETRY[] = "  Çip bulunana kadar yarım saniyede bir denenecek.";
constexpr char CHECK_LINK_PASSED[] = "MAX31865 ilk denemede cevap verdi; yazılan değerler aynen okundu.";
constexpr char CHECK_LINK_LATE[] =
    "MAX31865 ancak %lu. denemede cevap verdi. Bağlantı kararsız olabilir; lehimleri kontrol edin.";

// ---- Arıza ----
constexpr char TEXT_FAULT_REGISTER[] = "  Arıza register'ı: 0x%02X";
constexpr char TEXT_FAULT_BIT[] = "    %s";
constexpr char FAULT_HIGH_THRESHOLD[] = "Ölçülen direnç üst sınırda. PT100 ucu kopuk olabilir.";
constexpr char FAULT_LOW_THRESHOLD[] = "Ölçülen direnç alt sınırda. PT100 uçları kısa devre olabilir.";
constexpr char FAULT_REFIN_HIGH[] = "REFIN- gerilimi yüksek. PT100 devresi açık olabilir.";
constexpr char FAULT_REFIN_LOW[] = "REFIN- gerilimi düşük. F- ucu bağlı olmayabilir.";
constexpr char FAULT_RTDIN_LOW[] = "RTDIN- gerilimi düşük. F- ucu bağlı olmayabilir.";
constexpr char FAULT_VOLTAGE[] = "Girişlerden birinde izin verilenden yüksek ya da düşük gerilim var.";
constexpr char CHECK_FAULT_PASSED[] = "Çip PT100 bağlantısında arıza görmedi.";
constexpr char CHECK_FAULT_FAILED[] =
    "Çip arıza bildirdi (0x%02X). PT100 uçlarını ve modülün 2/3/4 tel köprülerini kontrol edin.";
constexpr char CHECK_FAULT_TIMEOUT[] = "Arıza denetimi bitmedi; çip cevap vermeyi kesmiş olabilir.";

// ---- Ham örnekler ----
constexpr char TEXT_RAW_ROW[] =
    "  %2lu | ham %5u | RREF 430 ise %7.2f ohm | RREF 4300 ise %7.2f ohm | arıza 0x%02X";
constexpr char CHECK_REFERENCE_PASSED[] =
    "Referans direnci %.0f ohm olarak bulundu; PT100 direnci %.2f ohm.";
constexpr char TEXT_REFERENCE_NOTE[] =
    "  Not: 4300 ohm'luk modüle PT1000 takılıysa da 430 sonucu çıkar. Modüldeki büyük direncin "
    "üstünde 430 ohm için 4300 ya da 431, 4300 ohm için 4301 ya da 432 yazar.";
constexpr char CHECK_REFERENCE_FAILED[] =
    "Ham ortalama %.0f, iki RREF değeriyle de PT100'e uymuyor. PT100 uçlarını ve köprüleri kontrol edin.";

// ---- Oda sıcaklığı ----
constexpr char TEXT_ROOM_RESULT[] =
    "  %lu ölçüm: ortalama %.2f °C, en düşük %.2f, en yüksek %.2f, standart sapma %.3f °C";
constexpr char TEXT_LEAD_NOTE[] =
    "  Not: 2 telli bağlantıda kablonun her 0,39 ohm'u sonucu yaklaşık 1 °C yüksek gösterir.";
constexpr char CHECK_SAMPLES_PASSED[] = "%lu ölçümün hepsi arızasız.";
constexpr char CHECK_SAMPLES_FAILED[] = "%lu ölçümün %lu tanesi arızalı. Bağlantı kararsız.";
constexpr char CHECK_ROOM_PASSED[] = "Sıcaklık %.2f °C; beklenen aralıkta (%.0f ile %.0f °C).";
constexpr char CHECK_ROOM_WARNING[] =
    "Sıcaklık %.2f °C; oda için beklenen aralığın (%.0f ile %.0f °C) dışında.";
constexpr char CHECK_NOISE_PASSED[] = "Ölçümlerin oynaması küçük: %.3f °C (sınır %.1f).";
constexpr char CHECK_NOISE_WARNING[] =
    "Ölçümlerin oynaması büyük: %.3f °C (sınır %.1f). Gevşek uç ya da gürültü olabilir.";

// ---- Isıtma ----
constexpr char TEXT_HEAT_START[] = "  Şimdi tutun.";
constexpr char TEXT_HEAT_ROW[] = "  %2lu. saniye: %.2f °C (başlangıca göre %+.2f)";
constexpr char TEXT_HEAT_FAULT[] = "  %2lu. saniye: ölçüm arızalı (0x%02X)";
constexpr char CHECK_HEAT_PASSED[] = "Prob ısınınca sıcaklık %.2f °C arttı.";
constexpr char CHECK_HEAT_WARNING[] =
    "Sıcaklık en fazla %.2f °C arttı; en az %.1f °C bekleniyordu. Prob tutulmadıysa testi tekrarlayın.";

// ---- İzleme ----
constexpr char TEXT_MONITOR_START[] =
    "Bundan sonra her saniye ölçüm yazılır. PT100'ün bir ucunu sökerseniz satırda arıza görünmeli; "
    "takınca ölçüm kendiliğinden geri gelmeli.";
constexpr char TEXT_MONITOR_LINE[] = "İzleme: %.2f °C | %.2f ohm | ham %u";
constexpr char TEXT_MONITOR_FAULT[] = "İzleme: ARIZA 0x%02X | ham %u";
constexpr char TEXT_MONITOR_NO_REPLY[] = "İzleme: MAX31865 cevap vermiyor";
