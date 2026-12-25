#pragma once

#include <stdint.h>

// Bir ölçümün geçerliliği. Sıra, texts.h içindeki SENSOR_STATUS_NAMES tablosuyla aynı tutulur.
enum class SensorStatus : uint8_t {
  // Değer geçerli.
  Ok,
  // Kaynak hiç başlatılamadı (örneğin I2C hattında cihaz yok).
  NotStarted,
  // Pencere içinde yeterli örnek alınamadı ya da okuma hatası oldu.
  ReadError,
  // Değer fiziksel olarak anlamsız (örneğin ADC tam ölçekte ya da sıcaklık aralık dışında).
  OutOfRange,
  // Sensörün kendisi arıza bildirdi.
  SensorFault,
  Count
};

struct SensorReading {
  // Birimi kaynağa göre g, mA ya da °C'dir. status Ok değilse değer kullanılmaz.
  float value;
  SensorStatus status;
};

// Bir saniyelik pencerenin sonucu. Örnekleme görevi üretir, ana döngü tüketir.
struct Measurement {
  // Açılıştan beri kaçıncı pencere.
  uint32_t windowIndex;
  // Pencerenin bitiş anı (Unix zamanı, ms). Saat henüz alınmadıysa 0.
  int64_t windowEndEpochMs;
  SensorReading vibrationRmsG;
  SensorReading currentMa;
  SensorReading temperatureC;
  // Pencere bitince fana verilen güç (yüzde).
  uint8_t pwmPercent;
  // Pencere içinde bir öncekinden 2,5 ms'den geç gelen uyanış sayısı.
  uint16_t lateTickCount;
};
