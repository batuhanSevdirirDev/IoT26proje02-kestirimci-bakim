#pragma once

#include <stdint.h>

#include "signal_math.h"
#include "sources.h"

// Gerçek akım kaynağı: ACS712 30 A sensörünün OUT ucu, ESP32'nin ADC'siyle (GPIO34) okunur.
// Örnekleme görevi her 2 ms'de sampleTick'i çağırır; her çağrıda CURRENT_SAMPLES_PER_TICK gerilim
// örneği alınır. Pencere kapanınca akım şu sırayla hesaplanır:
//   1. akım = (ortalama gerilim - sıfır noktası) / 66 mV × 1000, birimi mA.
//   2. Sonuç CURRENT_SENSOR_POLARITY ile çarpılır. IP+ ve IP- uçları ters bağlıyken bu değer -1'dir.
//   3. -CURRENT_NEGATIVE_TOLERANCE_MA ile CURRENT_ZERO_DEADBAND_MA arasındaysa 0 olur. Fan dururken
//      sıfır noktasının kayması eksi değerler üretir ve sunucu eksi akımı reddeder.
//   4. Bundan daha eksi değer "aralık dışı" sayılır; sensör ters bağlanmış ya da OUT kablosu çıkmış
//      olabilir.
//   5. CURRENT_MAXIMUM_PLAUSIBLE_MA'dan büyük değer de "aralık dışı" sayılır; fan bu kadar akım
//      çekemez, OUT kablosu çıkmış olabilir.
// Pencerede beklenen örneklerin (500 × 2) MINIMUM_VALID_SAMPLE_RATIO oranından azı alınabildiyse
// değer "okuma hatası" sayılır.
// Örnekler 2 ms'lik adımlarda alındığı için fanın PWM frekansı adımla kilitlenmeyecek biçimde
// seçildi (FAN_PWM_FREQUENCY_HZ = 1050). 1000 Hz'te örnekler her adımda PWM'in aynı anına düşer ve
// ortalama yanlış çıkar.
class AdcCurrentSource : public WindowedSource {
 public:
  // ADC'yi ayarlar ve fan dururken sıfır noktasını ölçer. Bu yüzden fan çalıştırılmadan önce
  // çağrılmalıdır. Sıfır noktası beklenen aralıkta değilse kaynak yine başlar, ama fan
  // durdurulup sıfır yeniden ölçülene kadar her pencerede OutOfRange verir. ADC pini kullanılamıyorsa false döner.
  bool begin() override;
  void sampleTick() override;
  SensorReading finishWindow(uint32_t elapsedMs) override;
  const char* name() const override;

 private:
  void resetWindow();
  // Yalnız açılıştaki sıfır noktası geçersizse kullanılır. Fan bu pencere boyunca ve ondan önceki
  // FAN_STOP_WAIT_MS süresince duruyorsa ve ortalama beklenen aralıktaysa sıfır noktası yapılır.
  // Geçerli bir sıfır noktası çalışma boyunca hiç değişmez.
  bool retryZero(double meanMillivolts);

  bool started_ = false;
  bool zeroValid_ = false;
  float zeroMillivolts_ = 0.0f;
  // Fanın gücünün 0 olduğu art arda uyanış sayısı.
  uint32_t stoppedTicks_ = 0;
  RunningStats millivolts_;
  // Uyarılar açılış başına bir kez yazılır; her pencerede yazılırsa seri ekranı doldurur.
  bool negativeWarningLogged_ = false;
  bool saturationWarningLogged_ = false;
  bool implausibleWarningLogged_ = false;
};
