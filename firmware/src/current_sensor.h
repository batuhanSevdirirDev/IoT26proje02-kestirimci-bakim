#pragma once

#include <stddef.h>
#include <stdint.h>

#include "signal_math.h"

// ACS712 akım sensörünü ESP32'nin ADC'siyle okur.
// Ölçüm işlevleri örnek sayısını ve örnekler arası süreyi parametre olarak alır. Böylece
// ölçümün ne kadar süreceği çağıran yerde bellidir ve ileride ana döngüde kısa ölçümler yapılabilir.

// Bir ham bloğun en fazla örnek sayısı.
constexpr size_t CURRENT_RAW_BLOCK_MAX_SAMPLES = 200;

// Tek bir ham örnek.
struct CurrentSample {
  // ADC'nin verdiği sayı (0-4095). Hiçbir düzeltme uygulanmamıştır.
  uint16_t adcRaw;
  // analogReadMilliVolts'un verdiği gerilim. Çip üretilirken yazılan ayar değerleriyle düzeltilmiştir.
  uint16_t millivolts;
  // Örneğin bloğun başından itibaren alındığı an (µs).
  uint32_t timeUs;
};

// Ham örnek bloğu ve bloğun özeti.
struct CurrentRawBlock {
  CurrentSample samples[CURRENT_RAW_BLOCK_MAX_SAMPLES];
  size_t count;
  // İlk örnekten son örneğe geçen süre (µs).
  uint32_t durationUs;
  // Art arda iki örnek arasında görülen en uzun süre (µs).
  // İstenen aralıktan çok uzunsa okuma istenen hızda yapılamamıştır.
  uint32_t longestGapUs;
  uint16_t adcRawMinimum;
  uint16_t adcRawMaximum;
  RunningStats millivoltStats;
};

// ADC'yi ayarlar: 12 bit çözünürlük ve 11 dB zayıflatma. 11 dB ile ADC yaklaşık 3,1 V'a
// kadar okuyabilir; ACS712'nin akım yokken verdiği 2,5 V bu aralıktadır.
// Pin bir ADC kanalına bağlı değilse false döner.
bool currentSensorBegin();

// sampleCount kadar örneği intervalUs arayla okur ve block içine yazar.
// Her örnekte önce analogRead, hemen ardından analogReadMilliVolts çağrılır. Bu iki ayrı
// dönüşümdür; aralarında birkaç on µs vardır.
// sampleCount, CURRENT_RAW_BLOCK_MAX_SAMPLES'tan büyükse CURRENT_RAW_BLOCK_MAX_SAMPLES kullanılır.
void currentSensorReadBlock(CurrentRawBlock& block, size_t sampleCount, uint32_t intervalUs);

// sampleCount kadar gerilim örneğini (mV) intervalUs arayla okur ve stats içinde toplar.
// stats önce sıfırlanır.
void currentSensorMeasureMillivolts(RunningStats& stats, uint32_t sampleCount, uint32_t intervalUs);

// Akım yokken ölçülen çıkış gerilimini kaydeder. Akım hesabı bu değere göre yapılır.
void currentSensorSetZeroMillivolts(float zeroMillivolts);

// Çıkış gerilimini akıma (mA) çevirir. Sıfır noktası kaydedilmemişse NAN döner.
float currentSensorToMilliamps(float outputMillivolts);
