#pragma once

#include <stddef.h>
#include <stdint.h>

#include "calibration_math.h"
#include "device_state.h"

// Giden MQTT mesajlarının JSON'a çevrilmesi. Alan adları sunucudaki Iot26.Contracts/Payloads.cs ile
// aynıdır. Sayılar simülatörle aynı ondalık sayısına yuvarlanır: titreşim 4, akım 1, sıcaklık 2.
// Hiçbir sayı NaN ya da sonsuz olarak yazılmaz; sunucu böyle bir değeri eksik alan sayar ve
// mesajı tümüyle reddeder.
//
// Sensör geçersiz okuma verdiğinde telemetri yine gönderilir. O sensörün değer alanı mesaja yazılmaz
// ve adı sensor_faults listesine eklenir. Sunucu yalnızca bu listede adı olan sensörün değeri
// olmadan mesajı kabul eder. Örnek:
// {"seq":7,"ts":1797788891605,"current_ma":187.5,"temp_c":31.62,"pwm":60,"state":"normal","sensor_faults":["vibration"]}

// Bir telemetri kaydı. Hem doğrudan gönderilen hem de bağlantı yokken saklanan telemetri bu yapıdadır.
struct TelemetryRecord {
  // Açılıştan beri üretilen telemetri sayısı.
  uint32_t seq;
  // Pencerenin bitiş anı (Unix zamanı, ms). Saat alınmadıysa 0.
  int64_t ts;
  // Üç ölçüm. sensorFaultBits içinde biti 1 olan kanalın değeri geçersizdir ve hiçbir yerde kullanılmaz.
  float vibrationRmsG;
  float currentMa;
  float temperatureC;
  uint8_t pwmPercent;
  DeviceState state;
  // Bu ölçümde geçersiz okunan kanalların bitleri. Bit sırası SensorChannel sırasıdır:
  // bit 0 titreşim, bit 1 akım, bit 2 sıcaklık.
  uint8_t sensorFaultBits;
};

// Bir alarm olayı.
struct AlarmMessage {
  // Olayın oluştuğu pencerenin bitiş anı (Unix zamanı, ms). Saat alınmadıysa 0; saat alınınca
  // AlarmOutbox gerçek zamanı yazar.
  int64_t ts;
  SensorChannel channel;
  // true ise "start", false ise "end".
  bool isStart;
  double value;
  double threshold;
};

// JSON metnini buffer'a yazar ve uzunluğunu döndürür. Yazılması gereken bir sayı sonlu değilse ya da
// metin buffer'a sığmıyorsa 0 döndürür; bu durumda mesaj gönderilmemelidir.
size_t buildTelemetryJson(const TelemetryRecord& record, char* buffer, size_t size);
size_t buildAlarmJson(const AlarmMessage& message, char* buffer, size_t size);
size_t buildCalibJson(int64_t ts, const CalibrationSet& calibration, double temperatureThresholdC,
                      char* buffer, size_t size);
