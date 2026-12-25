#pragma once

// Bütün test programlarının ortak kullandığı seri ekran metinleri.
// TEXT_ ile başlayanlar biçim olarak kullanılır; içlerinde yüzde işareti %% yazılır.

constexpr char TEXT_SEPARATOR_MAJOR[] = "\n==================================================";
constexpr char TEXT_SEPARATOR_MINOR[] = "\n--------------------------------------------------";
constexpr char TEXT_STEP_HEADER[] = "ADIM %lu/%lu: %s";
constexpr char TEXT_STEP_VISUAL[] = "  Gözle kontrol: %s";
constexpr char TEXT_STEP_ACTION[] = "  Yapılacak: %s";
constexpr char TEXT_CORE_VERSION[] = "Arduino çekirdeği: %d.%d.%d";
constexpr char TEXT_RELAYS_OFF[] = "Röleler kapatıldı: %u röle pini LOW yapıldı.";

// ---- Denetim sonuçları ----
constexpr char TEXT_CHECK_LINE[] = "  [%s] %s";
constexpr char TEXT_RESULT_PASSED[] = "GEÇTİ";
constexpr char TEXT_RESULT_WARNING[] = "UYARI";
constexpr char TEXT_RESULT_FAILED[] = "KALDI";
constexpr char TEXT_SUMMARY_TITLE[] = "SONUÇ";
constexpr char TEXT_SUMMARY_COUNTS[] = "Toplam: %u geçti, %u uyarı, %u kaldı.";
constexpr char TEXT_CHECK_LIST_FULL[] =
    "  Denetim listesi doldu; bundan sonraki sonuçlar özete girmeyecek.";
