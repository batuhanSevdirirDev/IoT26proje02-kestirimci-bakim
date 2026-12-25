#pragma once

#include "common_texts.h"

// PWM ve akım örnekleme deneyinin seri ekrana yazdığı metinler.
// TEXT_ ile başlayanlar logLine'a biçim olarak verilir; içlerinde yüzde işareti %% yazılır.
// METHOD_NAME_ ile başlayanlar düz metindir ve bir %s yerine konur.

constexpr char TEXT_TITLE[] = "IoT26proje02 PWM ve akım örnekleme deneyi (A, B, C, D, E)";
constexpr char TEXT_PURPOSE[] =
    "Soru: Akım, PWM ile aynı saate bağlı olarak (her 2 ms'de) örneklenince ortalama yanlış mı çıkıyor? "
    "Hangi örnekleme yöntemi doğru ortalamayı veriyor?";
constexpr char TEXT_METHODS_1[] =
    "Yöntem A (eşzamanlı, ürünle aynı): her %lu µs'de art arda %lu örnek, %lu adım.";
constexpr char TEXT_METHODS_2[] =
    "Yöntem B (rastgele kaydırmalı): A ile aynı, ama her adımda örneklerden önce 0-%lu µs rastgele bekleme.";
constexpr char TEXT_METHODS_3[] =
    "Yöntem C (serbest, referans): %lu µs boyunca hiç beklemeden art arda örnek. Örnekler PWM'e bağlı değildir.";
constexpr char TEXT_METHODS_4[] =
    "Yöntem D (açık kısımda): faz taramasından PWM'in açık kısmının ortası bulunur; her adımda tek örnek "
    "o anda alınır (açık kısım akımı). Ortalama = açık kısım akımı x doluluk (PWM değeri / 256).";
constexpr char TEXT_METHODS_5[] =
    "Yöntem E (uyumsuz frekans): PWM %lu Hz'e alınır, örnekleme A ile aynıdır. Her adımda faz periyodun "
    "onda biri kadar ilerler; pencerede periyodun 10 noktası eşit sayıda örneklenir.";
constexpr char TEXT_TIMEBASE[] =
    "A, D ve faz taraması her kademede bir kez kurulan tek bir 2 ms'lik zaman çizelgesine bağlıdır; "
    "böylece PWM'e göre faz ölçümler arasında korunur.";
constexpr char TEXT_PWM_INFO[] =
    "PWM: analogWrite, 8 bit (0-255). Her kademenin 1. bloğu %lu Hz'te, 2. bloğu (E) %lu Hz'te.";
constexpr char TEXT_PLAN[] =
    "Kademeler: %%0, %%40, %%70, %%100. Toplam süre yaklaşık 3,5 dakika. Bu sürede düzeneğe dokunmayın.";
constexpr char TEXT_SENSOR_BEGIN_FAILED[] = "Akım sensörü başlatılamadı. Deney yapılmadı.";
constexpr char TEXT_ZERO[] =
    "Akım sıfır noktası (fan kapalı, %lu ms beklendikten sonra): %.1f mV.";
constexpr char TEXT_ZERO_OUT_OF_RANGE[] =
    "Sıfır noktası %.0f-%.0f mV aralığında değil; ACS712 bağlantısını kontrol edin. Deney durdu.";

// ---- Kademe ----
constexpr char TEXT_LEVEL_HEADER[] = "KADEME: fan %%%d (PWM değeri %d / 256, doluluk %.4f)";
constexpr char TEXT_WAIT_SETTLE[] = "  Hızın oturması için %lu ms bekleniyor.";
constexpr char TEXT_BLOCK_DEFAULT[] = "  1. blok: PWM %lu Hz (zamanlayıcının bildirdiği frekans %lu Hz).";
constexpr char TEXT_BLOCK_E[] =
    "  2. blok: PWM %lu Hz'e alındı (zamanlayıcının bildirdiği frekans %lu Hz). %lu ms bekleniyor.";

// ---- Faz taraması ----
constexpr char TEXT_PHASE_HEADER_BEFORE[] =
    "  Faz taraması (tekrarlardan önce): tek örnek, 2 ms'lik adımın başından bu kadar sonra (%lu adım).";
constexpr char TEXT_PHASE_HEADER_AFTER[] =
    "  Faz taraması (tekrarlardan sonra, fazın kayıp kaymadığını görmek için, %lu adım):";
constexpr char TEXT_PHASE_ROW[] = "    %4lu µs: %+7.1f mA%s";
constexpr char TEXT_PHASE_MARK_HIGH[] = "   (açık)";
constexpr char TEXT_PHASE_MARK_LOW[] = "";
constexpr char TEXT_PHASE_SUMMARY[] =
    "  Faz taramasında en düşük %+.1f mA, en yüksek %+.1f mA, fark %.1f mA, ortalama %+.1f mA.";
constexpr char TEXT_ON_CENTER[] =
    "  Açık kısım: %lu nokta, yaklaşık %lu µs (doluluktan beklenen %.0f µs). Ortası %lu µs. "
    "D yöntemi örnekleri adımın başından %lu µs sonra alacak.";
constexpr char TEXT_ON_NONE[] =
    "  Açık ve kapalı kısım ayırt edilemedi (fark %.1f mA, sınır %.0f mA). "
    "D yöntemi bu kademede doluluk çarpanı olmadan doğrudan ortalama kullanır.";
constexpr char TEXT_PHASE_DRIFT[] =
    "  Faz kayması: açık kısmın ortası tekrarlardan önce %lu µs, sonra %lu µs (fark %+ld µs, arada yaklaşık %lu sn).";
constexpr char TEXT_PHASE_DRIFT_UNKNOWN[] =
    "  Faz kayması ölçülemedi: taramalardan birinde açık kısım ayırt edilemedi.";

// ---- Tekrarlar ----
constexpr char TEXT_REPETITION[] =
    "  Tekrar %lu: A %+7.1f | B %+7.1f | C %+7.1f | D %+7.1f mA  (D'nin açık kısım akımı %+7.1f, C'de %lu örnek)";
constexpr char TEXT_REPETITION_E[] =
    "  Tekrar %lu: E %+7.1f | C (%lu Hz) %+7.1f mA";
constexpr char TEXT_METHOD_SUMMARY[] =
    "  %s: ortalama %+7.1f mA, tekrarlar arası standart sapma %5.1f mA";
constexpr char METHOD_NAME_A[] = "A eşzamanlı    ";
constexpr char METHOD_NAME_B[] = "B rastgele     ";
constexpr char METHOD_NAME_C[] = "C serbest      ";
constexpr char METHOD_NAME_D[] = "D açık kısım   ";
constexpr char METHOD_NAME_E[] = "E 1050 Hz      ";
constexpr char METHOD_NAME_C_E[] = "C 1050 Hz'te   ";
constexpr char TEXT_DIFFERENCES[] =
    "  1. blokta referansa (C) göre farklar: A %+.1f mA, B %+.1f mA, D %+.1f mA";
constexpr char TEXT_DIFFERENCE_E[] =
    "  2. blokta E - C (aynı frekansta) = %+.1f mA. İki frekanstaki C farkı = %+.1f mA.";

// ---- Sonuç ----
constexpr char TEXT_RESULT_TITLE[] = "\nSONUÇ (değerler mA; parantez içinde aynı bloktaki C'ye göre fark)";
constexpr char TEXT_RESULT_COLUMNS[] =
    "  Kademe |   C   | A (fark, sapma) | B (fark, sapma) | D (fark, sapma) | E (fark, sapma)";
constexpr char TEXT_RESULT_LEVEL[] =
    "  %%%3d | %+6.1f | %+6.1f (%+5.1f, %4.1f) | %+6.1f (%+5.1f, %4.1f) | %+6.1f (%+5.1f, %4.1f) | %+6.1f (%+5.1f, %4.1f)";
constexpr char TEXT_VERDICT_A_CONFIRMED[] =
    "A: Faz kilidi DOĞRULANDI (fan %%%d). Aynı zaman çizelgesinde eşzamanlı örnekleme referanstan "
    "%+.1f mA sapıyor (sınır %.0f). Ürünün akım örneklemesi düzeltilmeli.";
constexpr char TEXT_VERDICT_A_NOT_CONFIRMED[] =
    "A: Faz kilidi bu çalıştırmada GÖRÜLMEDİ (fan %%%d). A - C = %+.1f mA (sınır %.0f). "
    "Faz, açık kısımla kapalı kısmın sınırına denk gelmiş olabilir; faz taramasına bakın.";
constexpr char TEXT_VERDICT_METHOD_AGREES[] =
    "%s: referansla UYUŞUYOR (fan %%%d). Fark %+.1f mA (sınır ±%.0f), tekrarlar arası sapma %.1f mA.";
constexpr char TEXT_VERDICT_METHOD_DIFFERS[] =
    "%s: referansla UYUŞMUYOR (fan %%%d). Fark %+.1f mA (sınır ±%.0f), tekrarlar arası sapma %.1f mA.";
constexpr char METHOD_LABEL_B[] = "B (rastgele kaydırmalı)";
constexpr char METHOD_LABEL_D[] = "D (açık kısımda)";
constexpr char METHOD_LABEL_E[] = "E (1050 Hz)";
constexpr char TEXT_EXPERIMENT_END[] = "Deney bitti, fan kapalı, PWM ürünün frekansında (%lu Hz).";
