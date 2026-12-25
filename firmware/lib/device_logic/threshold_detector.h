#pragma once

#include <stdint.h>

// Tek bir ölçüm kanalının alarm kuralı. Sunucu tarafındaki simülatörün ThresholdDetector sınıfıyla
// aynı davranır:
// - Değer eşikten büyükse (eşitse değil) eşik aşılmış sayılır.
// - Art arda REQUIRED_CONSECUTIVE_SAMPLES ölçüm eşiği aşarsa alarm başlar.
// - Alarm sürerken art arda REQUIRED_CONSECUTIVE_SAMPLES ölçüm eşiği aşmazsa alarm biter.
// - Aşım sayacı artınca normal sayacı sıfırlanır; normal sayacı artınca aşım sayacı sıfırlanır.
// Tek bir sıçrama alarm başlatmaz, tek bir normal ölçüm de alarmı bitirmez.
constexpr uint32_t REQUIRED_CONSECUTIVE_SAMPLES = 3;

enum class DetectorEvent : uint8_t { None, Start, End };

class ThresholdDetector {
 public:
  // Yeni ölçümü işler. Alarm bu ölçümle başladıysa Start, bittiyse End, değişiklik yoksa None döner.
  DetectorEvent update(double value, double threshold);
  // Alarm başladı ve henüz bitmedi.
  bool isAlarmActive() const;
  // Son ölçüm eşiğin üstündeydi. Alarm henüz başlamadıysa cihaz durumu "warning" olur.
  bool isLastSampleAbove() const;
  // Sayaçları ve alarm durumunu sıfırlar. Yeniden kalibrasyonda kullanılır.
  void reset();

 private:
  uint32_t consecutiveAbove_ = 0;
  uint32_t consecutiveBelow_ = 0;
  bool alarmActive_ = false;
  bool lastSampleAbove_ = false;
};
