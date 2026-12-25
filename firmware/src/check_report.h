#pragma once

#include <stdint.h>

// Doğrulama testlerinin denetim sonuçlarını kaydeder ve en sonda toplu olarak yazdırır.
// Bütün test programları aynı biçimde sonuç yazsın diye ortak tutulur.

enum class CheckResult : uint8_t { Passed, Warning, Failed, Count };

// Kayıtlı bütün sonuçları siler. Test başlarken çağrılır.
void checkReportReset();

// Bir denetim sonucunu kaydeder ve hemen "[GEÇTİ] açıklama" biçiminde yazdırır.
// Açıklama printf biçimiyle oluşturulur. Kayıt yeri dolarsa sonuç yalnız yazdırılır, kaydedilmez.
void addCheck(CheckResult result, const char* format, ...) __attribute__((format(printf, 2, 3)));

// "SONUÇ" başlığını, kayıtlı bütün sonuçları ve sonuçların sayısını yazdırır.
void printCheckSummary();
