#pragma once

#include <stddef.h>
#include <stdint.h>

#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "../../src/apps/device/comms/topics.h"
#include "../../src/apps/device/control/status_led.h"
#include "../../src/apps/device/sensors/sensor_types.h"

// Testlerin elle değiştirdiği sahte dünya: saat, üç sensör, MQTT bağlantısı.
// Uygulama kodu gerçek donanım işlevlerini çağırdığını sanır; o işlevler buradaki değerleri kullanır.

struct PublishedMessage {
  TopicKind topic;
  std::string payload;
};

struct FakeDevice {
  uint32_t nowMs = 0;

  // ---- Titreşim sensörü (MPU-6500), register düzeyinde ----
  bool mpuConnected = true;
  // Fanın gerçek titreşimi (g).
  double vibrationG = 0.05;
  uint8_t mpuRegisters[128] = {};

  // ---- Akım sensörü (ACS712) ----
  double currentMa = 150.0;
  // Akım yokken sensörün çıkışı (mV). 2300-2700 mV dışı, sensörün bağlı olmadığını gösterir.
  double currentZeroMillivolts = 2560.0;
  // false ise sensörün OUT kablosu çıkmıştır. Boşta kalan pin floatingPinMillivolts gerilimini okur; gerçekte
  // bu gerilim önceden bilinemez.
  bool currentWireConnected = true;
  double floatingPinMillivolts = 0.0;

  // ---- Sıcaklık sensörü (MAX31865 ve PT100) ----
  bool max31865Connected = true;
  // true ise çip cevap verir ama PT100'ün teli kopuktur.
  bool pt100WireBroken = false;
  double temperatureC = 25.0;
  // Bundan sonraki bu kadar okumada SPI haberleşmesi bozulur.
  uint32_t corruptedTemperatureReads = 0;
  uint32_t temperatureReadCount = 0;

  // ---- Bağlantı ----
  bool mqttConnected = true;
  uint32_t mqttConnectionCount = 1;
  // Ana döngü ölçüm beklerken bir kez çağrılır. Gerçekte bağlantı MQTT görevinde kurulur ve çoğu zaman bu
  // beklemeye denk gelir.
  std::function<void()> duringNextQueueWait;
  // false ise broker alarm olaylarını onaylamaz.
  bool brokerAcknowledges = true;
  // Saat alındıysa 0'dan farklıdır: nowMs = 0 anının Unix zamanı (ms).
  int64_t clockStartEpochMs = 1797788800000;

  // ---- Uygulamanın yaptıkları ----
  std::vector<PublishedMessage> published;
  std::vector<std::string> logLines;
  LedPattern ledPattern = LedPattern::Off;

  // Ana döngünün okuyacağı ölçümler.
  std::deque<Measurement> measurements;

  FakeDevice();
  // Çipin gücü kesilip geri gelmiş gibi bütün register'ları açılış değerlerine döndürür.
  void powerCycleMpu();
};

extern FakeDevice fake;
