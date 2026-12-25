#pragma once

#include "common_texts.h"

// Fan ve akım sensörü testinin seri ekrana yazdığı metinler. Bütün testlerin ortak
// kullandığı metinler common_texts.h dosyasındadır.
//
// İki tür metin vardır:
// TEXT_ ve CHECK_ ile başlayanlar logLine ya da snprintf'e biçim olarak verilir. Bunların
// içinde yüzde işareti yazdırmak için %% kullanılır.
// STEP_, LABEL_ ve HINT_ ile başlayanlar düz metindir ve biçimdeki bir %s yerine konur.
// Bunların içinde yüzde işareti tek % olarak yazılır.

// ---- Başlık ----
constexpr char TEXT_TITLE[] = "IoT26proje02 fan ve akım sensörü doğrulama testi";
constexpr char TEXT_PINS[] = "Pinler: fan INA GPIO%u, fan INB GPIO%u, akım sensörü OUT GPIO%u";
constexpr char TEXT_SENSOR_BEGIN_FAILED[] =
    "Akım sensörü başlatılamadı: GPIO%u bir ADC kanalına bağlı değil. Test yapılmadı.";
constexpr char TEXT_TEST_PLAN[] =
    "Test kendiliğinden ilerler ve yaklaşık 20 saniye sürer. "
    "\"Gözle kontrol\" satırı çıkınca fana bakın.";

// ---- Adım başlıkları ----
constexpr char STEP_TITLE_ZERO[] = "Fan kapalı, akım sensörünün sıfır noktası";
constexpr char STEP_VISUAL_ZERO[] = "fan dönmüyor olmalı.";
constexpr char STEP_TITLE_NOISE[] = "Fan kapalı, gürültü ölçümü";
constexpr char STEP_VISUAL_NOISE[] = "fan dönmüyor olmalı.";
constexpr char STEP_TITLE_FORWARD_40[] = "İleri %40, yumuşak kalkışla";
constexpr char STEP_VISUAL_FORWARD_40[] =
    "fan ileri yönde dönmeye başlamalı. Küçük motorlar %40'ta kalkamayabilir, bu normaldir.";
constexpr char STEP_TITLE_FORWARD_70[] = "İleri %70";
constexpr char STEP_VISUAL_FORWARD_70[] = "fan aynı yönde, bir önceki adımdan hızlı dönmeli.";
constexpr char STEP_TITLE_FORWARD_100[] = "İleri %100";
constexpr char STEP_VISUAL_FORWARD_100[] = "fan aynı yönde, en hızlı dönmeli.";
constexpr char STEP_TITLE_STOP[] = "Dur";
constexpr char STEP_VISUAL_STOP[] = "fan yavaşlayıp durmalı.";
constexpr char STEP_TITLE_REVERSE_70[] = "Geri %70, yumuşak kalkışla";
constexpr char STEP_VISUAL_REVERSE_70[] = "fan ters yönde dönmeli.";
constexpr char STEP_TITLE_FINAL_STOP[] = "Dur, test sonu";
constexpr char STEP_VISUAL_FINAL_STOP[] = "fan durmalı.";

// ---- Beklemeler ----
constexpr char TEXT_WAIT_STOP[] = "  Motorun tamamen durması için %lu ms bekleniyor.";
constexpr char TEXT_WAIT_SETTLE[] = "  Hızın oturması için %lu ms bekleniyor.";

// ---- Ham örnekler ----
constexpr char TEXT_RAW_HEADER[] =
    "  Ham örnekler: %lu örnek, %lu µs arayla. Her değer \"ADC sayısı/mV\" biçimindedir.";
constexpr char TEXT_RAW_ROW_START[] = "    %03lu:";
constexpr char TEXT_RAW_ROW_SAMPLE[] = " %4u/%4u";
constexpr char TEXT_RAW_TIMING[] =
    "  Örnekleme: ilk örnekten son örneğe %lu µs, iki örnek arası en uzun süre %lu µs.";
constexpr char TEXT_RAW_SUMMARY[] =
    "  Ham blok özeti: ADC %u-%u, gerilim %.0f-%.0f mV, ortalama %.1f mV, standart sapma %.1f mV.";
constexpr char TEXT_RAW_SPREAD[] =
    "  Bloktaki en büyük ve en küçük gerilimin farkı %.0f mV. Bu fark %.0f mA akım farkına karşılık gelir.";

// ---- Ortalama ölçümler ----
constexpr char TEXT_ZERO_AVERAGE[] =
    "  Ortalama (%lu örnek, %lu µs arayla): %.1f mV, en küçük %.0f mV, en büyük %.0f mV. "
    "Bu değer sıfır noktası olarak kaydedildi.";
constexpr char TEXT_AVERAGE[] =
    "  Ortalama (%lu örnek, %lu µs arayla): %.1f mV, en küçük %.0f mV, en büyük %.0f mV, "
    "akım %+.0f mA.";

// ---- Gürültü ----
constexpr char TEXT_NOISE_ROW[] = "  Ölçüm %2lu: %.1f mV, akım %+.1f mA";
constexpr char TEXT_NOISE_SUMMARY[] =
    "  Akım: en küçük %+.1f mA, en büyük %+.1f mA, standart sapma %.1f mA.";
constexpr char TEXT_THRESHOLD[] =
    "  Akım var sayılma eşiği: %.0f mA. Fan kapalıyken görülen en büyük sapma %.1f mA; "
    "bunun %.0f katı alınır, en az %.0f mA.";

// ---- Yumuşak kalkış ----
constexpr char TEXT_SOFT_START_PREFIX[] = "  Kalkış sırasında akım (yüzde:mA):";
constexpr char TEXT_SOFT_START_POINT[] = " %d:%+.0f";
constexpr char TEXT_SOFT_START_PEAK[] = "  Kalkış sırasında en büyük akım: %+.0f mA.";

// ---- Denetim sonuçları ----
constexpr char LABEL_FORWARD_40[] = "İleri %40";
constexpr char LABEL_FORWARD_70[] = "İleri %70";
constexpr char LABEL_FORWARD_100[] = "İleri %100";
constexpr char LABEL_REVERSE_70[] = "Geri %70";
constexpr char LABEL_STOP[] = "Dur";
constexpr char LABEL_FINAL_STOP[] = "Test sonu";

constexpr char HINT_LOW_POWER[] =
    "Fan dönmüyorsa bu normaldir; küçük motorlar düşük güçte kalkamaz. "
    "Fan dönüyorsa akım sensörünün fan hattına seri bağlı olduğunu kontrol edin.";
constexpr char HINT_FORWARD[] =
    "Fan dönmüyorsa INA (GPIO16), ortak GND ve fan beslemesini kontrol edin. "
    "Fan dönüyorsa akım sensörünün fan hattına seri bağlı olduğunu kontrol edin.";
constexpr char HINT_REVERSE[] =
    "Fan dönmüyorsa INB (GPIO17) bağlantısını kontrol edin. "
    "Fan dönüyorsa akım sensörünün fan hattına seri bağlı olduğunu kontrol edin.";

constexpr char CHECK_QUIET_PASSED[] =
    "Fan kapalıyken ham örneklerin standart sapması %.1f mV, sınır %.0f mV.";
constexpr char CHECK_QUIET_WARNING[] =
    "Fan kapalıyken ham örneklerin standart sapması %.1f mV, sınır %.0f mV. "
    "OUT ucu boşta olabilir ya da beslemede gürültü var.";
constexpr char CHECK_ZERO_PASSED[] = "Sıfır noktası %.1f mV, beklenen aralık %.0f-%.0f mV.";
constexpr char CHECK_ZERO_FAILED[] =
    "Sıfır noktası %.1f mV, beklenen aralık %.0f-%.0f mV dışında. ACS712 VCC (5 V), GND ve OUT "
    "bağlantısını kontrol edin. Bundan sonraki akım değerleri güvenilir değil.";
constexpr char CHECK_NOISE_PASSED[] =
    "Fan kapalıyken %lu ölçümde akımın en büyük sapması %.1f mA, sınır %.0f mA.";
constexpr char CHECK_NOISE_WARNING[] =
    "Fan kapalıyken %lu ölçümde akımın en büyük sapması %.1f mA, sınır %.0f mA. "
    "Akım eşiği buna göre yükseltildi; küçük akımlar ayırt edilemeyebilir.";
constexpr char CHECK_FLOWING_PASSED[] = "%s: fan akım çekiyor, %+.0f mA, eşik %.0f mA.";
constexpr char CHECK_FLOWING_MISSING[] = "%s: akım eşiğin altında, %+.0f mA, eşik %.0f mA. %s";
constexpr char CHECK_ORDER_PASSED[] =
    "Akım hızla birlikte arttı: %%40'ta %+.0f mA, %%70'te %+.0f mA, %%100'de %+.0f mA.";
constexpr char CHECK_ORDER_WARNING[] =
    "Akım hızla birlikte artmadı: %%40'ta %+.0f mA, %%70'te %+.0f mA, %%100'de %+.0f mA.";
constexpr char CHECK_SIGN_PASSED[] = "İleri yönde akımın işareti artı.";
constexpr char CHECK_SIGN_WARNING[] =
    "İleri yönde akım eksi çıktı. ACS712'nin IP+ ve IP- uçları ters bağlı olabilir. "
    "Akımın büyüklüğü yine doğru ölçülür.";
constexpr char CHECK_STOPPED_PASSED[] = "%s: akım sıfıra döndü, %+.0f mA, eşik %.0f mA.";
constexpr char CHECK_STOPPED_FAILED[] =
    "%s: akım sıfıra dönmedi, %+.0f mA, eşik %.0f mA. "
    "Fan durmamış olabilir ya da sensörün sıfır noktası kaymış olabilir.";
constexpr char CHECK_ADC_RANGE_PASSED[] =
    "ADC hiçbir ölçümde sınıra dayanmadı: en küçük %u, en büyük %u.";
constexpr char CHECK_ADC_CEILING_FAILED[] =
    "ADC en büyük değere (%u) ulaştı, yani OUT gerilimi yaklaşık 3,1 V'u geçti. GPIO34'e "
    "3,3 V'tan yüksek gerilim gelmemeli. OUT bağlantısını ayırıp gerilimi multimetreyle ölçün.";
constexpr char CHECK_ADC_FLOOR_FAILED[] =
    "ADC sıfır okudu. OUT ucu bağlı değil ya da GND'ye değiyor.";

// ---- Bilgi notları ----
constexpr char TEXT_INFO_SIGN_SAME[] =
    "  Not: Akım ileri ve geri yönde aynı işaretli. Sensör fan modülünün besleme hattına bağlı.";
constexpr char TEXT_INFO_SIGN_CHANGED[] =
    "  Not: Akımın işareti yönle birlikte değişti. Sensör L9110 çıkışı ile motor arasına bağlı.";

// ---- Sonuç ----
constexpr char TEXT_VISUAL_TITLE[] = "Gözle doğrulanacaklar:";
constexpr char TEXT_VISUAL_DIRECTION[] =
    "  - İleri adımlarında fan hep aynı yönde döndü ve hızı %%40, %%70, %%100 sırasıyla arttı.";
constexpr char TEXT_VISUAL_REVERSE[] = "  - Geri adımında fan ters yönde döndü.";
constexpr char TEXT_VISUAL_STOP[] = "  - Dur adımlarında fan durdu.";
constexpr char TEXT_TEST_END[] =
    "Test bitti, fan kapalı. Testi yeniden çalıştırmak için RST düğmesine basın.";
constexpr char TEXT_MONITOR_START[] =
    "Bundan sonra her %lu ms'de fan kapalıyken akım sensörü okunup yazdırılır.";
constexpr char TEXT_MONITOR_LINE[] =
    "İzleme: ortalama %.1f mV (en küçük %.0f, en büyük %.0f), akım %+.0f mA";
