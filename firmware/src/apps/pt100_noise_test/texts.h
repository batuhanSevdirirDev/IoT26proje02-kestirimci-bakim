#pragma once

#include "common_texts.h"

// PT100 teşhis testinin seri ekran metinleri. TEXT_ ile başlayanlar logLine'a biçim olarak verilir.
// CAUSE_ ile başlayanlar düz metindir.

constexpr char TEXT_TITLE[] = "IoT26proje02 PT100 teşhis testi (fan dönerken okuma hataları)";
constexpr char TEXT_WARNING[] = "DİKKAT: fan birazdan kendiliğinden dönecek. Test yaklaşık 1 dakika sürer.";
constexpr char TEXT_LEVEL[] = "KADEME %lu/%lu: fan %%%d";
constexpr char TEXT_LINK[] =
    "  SPI %4lu kHz: %lu deneme | yazma bozuk %lu | okuma bozuk %lu | çip sıfırlandı %lu";
constexpr char TEXT_READS[] =
    "  Sıcaklık: %lu okuma, %lu bozuk | SPI %lu | sıfırlanma %lu | prob girişi %lu";
constexpr char TEXT_VALID_MEAN[] = "  Geçerli okumaların ortalaması %.2f °C, standart sapması %.3f °C";
constexpr char TEXT_DETAIL_HEADER[] =
    "  Bozuk okumalar (beklenen: ayar1 %02X, ayar2 %02X, üst %04X, alt %04X):";
// ayar1: arıza denetiminden sonraki ayar register'ı. ayar2: ölçümden sonraki ayar register'ı.
constexpr char TEXT_DETAIL[] =
    "    %3lu | ham %5u, %5u | arıza %02X | ayar1 %02X | ayar2 %02X | üst %04X | alt %04X | %s";
constexpr char CAUSE_SPI[] = "SPI";
constexpr char CAUSE_RESET[] = "sıfırlanma";
constexpr char CAUSE_INPUT[] = "prob girişi";

constexpr char TEXT_VERDICT_TITLE[] = "SONUÇ";
constexpr char TEXT_VERDICT_TOTALS[] =
    "  Fan kapalı: %lu okumanın %lu tanesi bozuk. Fan dönerken: %lu okumanın %lu tanesi bozuk.";
constexpr char TEXT_VERDICT_CAUSES[] =
    "  Fan dönerken bozuk okumalar: SPI %lu, sıfırlanma %lu, prob girişi %lu.";
constexpr char TEXT_VERDICT_LINK[] =
    "  Fan dönerken SPI denemesinde hata: 1000 kHz'te %lu, 100 kHz'te %lu.";
constexpr char TEXT_VERDICT_BASELINE[] =
    "  Fan kapalıyken de hata var; sorun yalnız fandan gelmiyor. Önce bağlantıyı denetleyin.";
constexpr char TEXT_VERDICT_NONE[] = "  Fan dönerken bozuk okuma çıkmadı; sorun bu çalıştırmada görülmedi.";
constexpr char TEXT_VERDICT_SPI[] = "  Öne çıkan neden: SPI haberleşmesi bozuluyor.";
constexpr char TEXT_VERDICT_RESET[] = "  Öne çıkan neden: çip sıfırlanıyor (besleme ya da GND).";
constexpr char TEXT_VERDICT_INPUT[] =
    "  Öne çıkan neden: haberleşme sağlam, ölçüm prob girişinde bozuluyor.";
constexpr char TEXT_END[] = "Test bitti, fan kapalı. Yeniden çalıştırmak için RST düğmesine basın.";
