#pragma once

#include <stdint.h>

// Fanı yumuşak kalkışla, ana döngüyü bekletmeden sürer.
// Mevcut fanSoftStart işlevi her adımda delay ile bekler; %100'e çıkarken ana döngü yaklaşık
// 600 ms dururdu. Bu sınıf aynı adımları update çağrılarıyla atar: son adımdan bu yana
// FAN_SOFT_START_STEP_DELAY_MS geçtiyse güç FAN_SOFT_START_STEP_PERCENT kadar hedefe yaklaşır.
// Güç azalırken de aynı adımlar kullanılır. Yön her zaman ileridir.
// FAN_OUTPUT_NONE ile derlenince pinlere hiçbir şey yazılmaz; yalnızca fanAppliedPercent değişir
// ve sahte akım buna göre hesaplanır.
// Yalnızca ana döngüden kullanılır.
class FanController {
 public:
  // Fan durmuş olarak başlar ve update çağrılarıyla targetPercent'e çıkar. fanBegin daha önce
  // çağrılmış olmalıdır.
  void begin(uint8_t targetPercent, uint32_t nowMs);
  void setTarget(uint8_t targetPercent);
  // Ana döngü her turda çağırır.
  void update(uint32_t nowMs);
  uint8_t targetPercent() const;
  // Güç hedefe ulaşalı en az FAN_SETTLE_MS geçtiyse true döner. Kalibrasyon bu andan sonra başlar,
  // çünkü hız değişirken ölçülen akım kalibrasyonu bozar.
  bool isSettled(uint32_t nowMs) const;

 private:
  void apply(uint8_t percent);

  uint8_t target_ = 0;
  uint8_t applied_ = 0;
  uint32_t lastStepMs_ = 0;
  uint32_t reachedTargetMs_ = 0;
  bool atTarget_ = true;
};

// Fana o an verilen güç (yüzde). Örnekleme görevi ve sahte akım kaynağı okur.
// Birden fazla görevden çağrılabilir.
uint8_t fanAppliedPercent();
