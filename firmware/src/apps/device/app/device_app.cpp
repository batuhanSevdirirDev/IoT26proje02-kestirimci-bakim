#include "device_app.h"

#include <Arduino.h>
#include <stddef.h>

#include "../comms/broker_discovery.h"
#include "../comms/mqtt_link.h"
#include "../comms/network_link.h"
#include "../comms/payloads.h"
#include "../comms/server_clock.h"
#include "../control/fan_controller.h"
#include "../control/status_led.h"
#include "../device_config.h"
#include "../sensors/sampler_task.h"
#include "../sensors/scenario_clock.h"
#include "../sensors/sensor_types.h"
#include "../texts.h"
#include "alarm_outbox.h"
#include "calibration_runner.h"
#include "command_rules.h"
#include "device_state.h"
#include "log.h"
#include "settings_store.h"
#include "telemetry_backlog.h"
#include "threshold_detector.h"

namespace {

constexpr uint32_t MILLISECONDS_PER_SECOND = 1000;
constexpr size_t CHANNEL_COUNT = SENSOR_CHANNEL_COUNT;
constexpr char NO_COMMAND_ID[] = "-";

// Telemetrinin yayın görevine verilme sonucu.
enum class SubmitResult : uint8_t {
  // Yayın görevine verildi.
  Submitted,
  // Bağlantı yok ya da yayın kuyruğu dolu; kayıt daha sonra yeniden denenebilir.
  Deferred,
  // Kayıt JSON'a çevrilemedi; yeniden denemenin anlamı yok.
  Invalid
};

// Bir ölçüm kanalının ana döngüdeki durumu.
struct ChannelState {
  ThresholdDetector detector;
  // Son geçerli değer. Yeniden kalibrasyon süren bir alarmı kapatırken bitiş olayına bu değer yazılır.
  float lastValidValue = 0.0f;
  // Açılıştan beri en az bir geçerli değer geldi.
  bool hasValidValue = false;
  // Son okumanın geçerliliği. Değiştiğinde seri ekrana yazılır.
  SensorStatus lastStatus = SensorStatus::NotStarted;
};

struct AppState {
  QueueHandle_t measurementQueue = nullptr;
  ChannelState channels[CHANNEL_COUNT];
  CalibrationRunner calibration;
  FanController fan;
  AlarmOutbox outbox;
  TelemetryBacklog backlog;
  RecentCommandIds recentCommands;
  float temperatureThresholdC = DEFAULT_TEMPERATURE_THRESHOLD_C;
  DeviceState state = DeviceState::Calibrating;
  // Son ölçümde geçersiz okunan kanalların bitleri.
  uint8_t lastFaultBits = 0;
  uint32_t telemetrySeq = 0;
  // mqttLinkConnectionCount'un son görülen değeri. Değişirse yeni bir bağlantı kurulmuştur.
  uint32_t lastConnectionCount = 0;
  // Kalibrasyon mesajı gönderilmeyi bekliyor. Kalibrasyon bitince, sıcaklık eşiği değişince ve her
  // yeni bağlantıda kalkar.
  bool calibPublishPending = false;
  // Kalibrasyonun başladığı (fan oturduktan sonra ilk pencerenin alındığı) seri ekrana yazıldı.
  bool calibrationStartLogged = false;
  uint32_t lastBacklogSendMs = 0;
  uint32_t lastStatusLineMs = 0;
  uint32_t lastLinkLedRefreshMs = 0;
  uint32_t lastNoValidValueLogMs = 0;
  bool noValidValueLogged = false;
  // Sayaçlar, açılıştan beri.
  uint32_t telemetrySent = 0;
  uint32_t telemetryDroppedNoClock = 0;
  uint32_t telemetryInvalid = 0;
  uint32_t alarmEventsInvalid = 0;
};

AppState app;
// Giden mesaj 500 bayttan büyük olduğu için ana döngünün yığınında değil, burada bir kez ayrılır.
OutgoingMessage outgoing;

SensorChannel channelAt(size_t index) {
  return static_cast<SensorChannel>(index);
}

// Kanalın eşiği. Titreşim ve akım eşiği kalibrasyondan, sıcaklık eşiği ayardan gelir.
// Titreşim ve akım için yalnızca kalibrasyon varken çağrılır.
double channelThreshold(SensorChannel channel) {
  const CalibrationSet& calibration = app.calibration.calibration();
  switch (channel) {
    case SensorChannel::Vibration:
      return calibration.vibration.threshold;
    case SensorChannel::Current:
      return calibration.current.threshold;
    case SensorChannel::Temperature:
    case SensorChannel::Count:
      break;
  }
  return app.temperatureThresholdC;
}

// ---------------------------------------------------------------------------------------------
// Gönderim
// ---------------------------------------------------------------------------------------------

// Şimdiki bağlantıdan mesaj gönderilebilir mi. Bağlantı başka bir görevde, ana döngünün herhangi bir anında
// kurulabilir; çoğu zaman döngü ölçüm beklerken kurulur. handleConnectionChanges yeni bağlantıyı henüz
// işlemediyse hiçbir şey gönderilmez. Gönderilseydi sıradaki alarm olayı kalibrasyondan önce gider, bağlantı
// işlenince de ikinci kez gönderilirdi.
bool linkReady() {
  // Önce bağlantının açık olup olmadığı, sonra sayısı okunur. mqtt_link sayıyı daha önce artırdığı için açık
  // bir bağlantı gören kod onun sayısını da görür.
  return mqttLinkIsConnected() && mqttLinkConnectionCount() == app.lastConnectionCount;
}

SubmitResult submitTelemetry(const TelemetryRecord& record) {
  if (!linkReady()) return SubmitResult::Deferred;

  size_t length = buildTelemetryJson(record, outgoing.payload, sizeof(outgoing.payload));
  if (length == 0) {
    app.telemetryInvalid++;
    logLine(TEXT_TELEMETRY_INVALID, static_cast<unsigned long>(record.seq));
    return SubmitResult::Invalid;
  }
  outgoing.topic = TopicKind::Telemetry;
  outgoing.qos = MQTT_QOS_AT_MOST_ONCE;
  outgoing.retain = false;
  outgoing.alarmEventId = 0;
  outgoing.length = static_cast<uint16_t>(length);
  if (!mqttLinkSubmit(outgoing)) return SubmitResult::Deferred;

  app.telemetrySent++;
  return SubmitResult::Submitted;
}

void sendCalibIfPending() {
  if (!app.calibPublishPending || !linkReady()) return;
  if (!app.calibration.hasCalibration()) {
    app.calibPublishPending = false;
    return;
  }

  size_t length = buildCalibJson(epochMillisOrZero(), app.calibration.calibration(),
                                 app.temperatureThresholdC, outgoing.payload, sizeof(outgoing.payload));
  if (length == 0) {
    app.calibPublishPending = false;
    logLine(TEXT_CALIB_INVALID);
    return;
  }
  // Kalibrasyon retain ile gönderilir: broker son kalibrasyonu saklar ve sonradan bağlanan sunucuya
  // da iletir.
  outgoing.topic = TopicKind::Calib;
  outgoing.qos = MQTT_QOS_AT_LEAST_ONCE;
  outgoing.retain = true;
  outgoing.alarmEventId = 0;
  outgoing.length = static_cast<uint16_t>(length);
  if (mqttLinkSubmit(outgoing)) app.calibPublishPending = false;
}

void sendAlarmEvents(uint32_t nowMs) {
  app.outbox.checkTimeouts(nowMs);
  // Saat alınmadan önce oluşan olaylara gerçek zamanları yazılır. Yazılmasaydı sunucu, alarmın başlangıcı
  // olarak mesajı aldığı anı kaydederdi.
  int64_t nowEpochMs = epochMillisOrZero();
  if (nowEpochMs != 0) app.outbox.stampUntimedEvents(nowMs, nowEpochMs);
  // Yeni bağlantıda kalibrasyon mesajı alarm olaylarından önce gider.
  if (!linkReady() || app.calibPublishPending) return;

  const AlarmEvent* event = app.outbox.nextToSend();
  if (event == nullptr) return;

  size_t length = buildAlarmJson(event->message, outgoing.payload, sizeof(outgoing.payload));
  if (length == 0) {
    app.alarmEventsInvalid++;
    logLine(TEXT_ALARM_INVALID);
    app.outbox.removeFirst();
    return;
  }
  uint32_t eventId = event->eventId;
  outgoing.topic = TopicKind::Alarm;
  outgoing.qos = MQTT_QOS_AT_LEAST_ONCE;
  outgoing.retain = false;
  outgoing.alarmEventId = eventId;
  outgoing.length = static_cast<uint16_t>(length);
  if (mqttLinkSubmit(outgoing)) app.outbox.markSubmitted(eventId, nowMs);
}

void sendBacklog(uint32_t nowMs) {
  if (app.backlog.empty() || !linkReady()) return;
  // Bağlanınca önce kalibrasyon ve bekleyen alarm olayları gider, saklanmış telemetri sonra.
  if (app.calibPublishPending || !app.outbox.empty()) return;
  // Saniyede en fazla TELEMETRY_BACKLOG_SEND_PER_SECOND kayıt gönderilir. Sınır olmasaydı yüzlerce
  // kayıt aynı anda gönderilir, yayın kuyruğu dolar ve panel bir anda yüzlerce olay alırdı.
  if (nowMs - app.lastBacklogSendMs < TELEMETRY_BACKLOG_SEND_INTERVAL_MS) return;

  TelemetryRecord record;
  if (!app.backlog.peekOldest(record)) return;
  if (submitTelemetry(record) == SubmitResult::Deferred) return;
  // QoS 0 kayıt yayın görevine verildiği anda kuyruktan silinir; broker QoS 0'da onay göndermez.
  // Bağlantı tam bu sırada koparsa birkaç kayıt kaybolabilir.
  app.backlog.removeOldest();
  app.lastBacklogSendMs = nowMs;
}

void handlePublishFeedback() {
  // Önce yayın görevinin sonuçları, sonra broker onayları işlenir. Bir olayın onayı sonucundan önce
  // gelirse alarm kuyruğu onu saklar ve sonuç gelince eşleştirir.
  PublishResult result;
  while (mqttLinkReceivePublishResult(result)) app.outbox.onPublishResult(result.alarmEventId, result.messageId);
  int messageId = 0;
  while (mqttLinkReceiveAcknowledged(messageId)) app.outbox.onAcknowledged(messageId);
}

// ---------------------------------------------------------------------------------------------
// Bağlantı
// ---------------------------------------------------------------------------------------------

void handleConnectionChanges(uint32_t nowMs) {
  uint32_t connectionCount = mqttLinkConnectionCount();
  if (connectionCount == app.lastConnectionCount) return;
  app.lastConnectionCount = connectionCount;

#if MOCK_SCENARIO_CLOCK_START == CLOCK_START_FIRST_MQTT_CONNECT
  // Senaryo saati ilk bağlantıda başlar. Açılışta başlasaydı, bilgisayarın ağa bağlanması ve
  // sunucunun bulunması uzun sürerse alarm bağlantıdan önceye denk gelebilirdi.
  if (!scenarioClockStarted()) {
    scenarioClockStart(nowMs);
    logLine(TEXT_SCENARIO_CLOCK_STARTED);
  }
#else
  (void)nowMs;
#endif

  // Bu bağlantıdaki gönderim sırası: "online" (MQTT olay işleyicisi), kalibrasyon, bekleyen alarm
  // olayları, saklanmış telemetri, canlı telemetri. Önceki bağlantıda onayı gelmemiş alarm olayları
  // yeniden gönderilir.
  app.outbox.onNewConnection();
  app.calibPublishPending = app.calibration.hasCalibration();
  if (!app.outbox.empty() || !app.backlog.empty()) {
    logLine(TEXT_RECONNECT_PENDING, static_cast<unsigned>(app.outbox.size()),
            static_cast<unsigned>(app.backlog.size()));
  }
}

// ---------------------------------------------------------------------------------------------
// Ölçüm, kalibrasyon ve eşik denetimi
// ---------------------------------------------------------------------------------------------

void queueAlarmEvent(SensorChannel channel, bool isStart, double value, double threshold, int64_t ts) {
  AlarmMessage message;
  message.ts = ts;
  message.channel = channel;
  message.isStart = isStart;
  message.value = value;
  message.threshold = threshold;
  if (!app.outbox.add(message, millis())) logLine(TEXT_ALARM_OUTBOX_FULL);

  const char* channelName = CHANNEL_DISPLAY_NAMES[static_cast<size_t>(channel)];
  logLine(isStart ? TEXT_ALARM_STARTED : TEXT_ALARM_ENDED, channelName, value, threshold);
}

void resetDetectors() {
  for (ChannelState& channel : app.channels) channel.detector.reset();
}

// Yeniden kalibrasyon: süren her alarm için "end" olayı üretilir, dedektörler sıfırlanır ve toplama
// baştan başlar. "end" üretilmeseydi sunucuda bitişi hiç gelmeyen açık alarmlar kalırdı.
void restartCalibration() {
  int64_t ts = epochMillisOrZero();
  for (size_t i = 0; i < CHANNEL_COUNT; i++) {
    ChannelState& channel = app.channels[i];
    if (!channel.detector.isAlarmActive()) continue;
    queueAlarmEvent(channelAt(i), false, channel.lastValidValue, channelThreshold(channelAt(i)), ts);
  }
  resetDetectors();
  app.calibration.start();
  app.calibrationStartLogged = false;
}

void handleCalibrationWindow(const Measurement& measurement) {
  if (!app.calibrationStartLogged) {
    logLine(TEXT_CALIBRATION_STARTED, static_cast<unsigned long>(CALIBRATION_WINDOW_COUNT));
    app.calibrationStartLogged = true;
  }

  CalibrationStep step = app.calibration.addWindow(measurement);
  if (step == CalibrationStep::Finished) {
    const CalibrationSet& calibration = app.calibration.calibration();
    logLine(TEXT_CALIBRATION_FINISHED, calibration.vibration.threshold, calibration.current.threshold,
            static_cast<double>(app.temperatureThresholdC), static_cast<unsigned>(calibration.pwmPercent));
    settingsSaveCalibration(calibration);
    resetDetectors();
    app.calibPublishPending = true;
    return;
  }

  if (step == CalibrationStep::Failed) {
    unsigned long total = CALIBRATION_MAX_WINDOWS;
    unsigned long valid = app.calibration.failedValidWindowCount();
    if (app.calibration.phase() == CalibrationPhase::Ready) {
      logLine(TEXT_CALIBRATION_FAILED_KEEP_OLD, total, valid);
    } else {
      logLine(TEXT_CALIBRATION_FAILED_RETRY, total, valid);
      app.calibrationStartLogged = false;
    }
  }
}

void runDetectors(const SensorReading* readings, int64_t windowEndEpochMs) {
  for (size_t i = 0; i < CHANNEL_COUNT; i++) {
    // Geçersiz ölçüm dedektöre verilmez; sayaçlar değişmez, ölçüm ne aşım ne normal sayılır.
    if (readings[i].status != SensorStatus::Ok) continue;

    SensorChannel channel = channelAt(i);
    double threshold = channelThreshold(channel);
    DetectorEvent event = app.channels[i].detector.update(readings[i].value, threshold);
    if (event == DetectorEvent::None) continue;
    queueAlarmEvent(channel, event == DetectorEvent::Start, readings[i].value, threshold, windowEndEpochMs);
  }
}

void updateDeviceState() {
  bool anyAlarmActive = false;
  bool anyLastSampleAbove = false;
  for (const ChannelState& channel : app.channels) {
    anyAlarmActive = anyAlarmActive || channel.detector.isAlarmActive();
    // Sensör koptuğunda dedektörde kopmadan önceki son ölçüm kalır. O ölçüm eşiğin üstündeyse cihaz,
    // sensör geri gelene kadar "warning" durumunda kalırdı. Bu yüzden yalnız geçerli son ölçüme bakılır.
    bool lastSampleValid = channel.lastStatus == SensorStatus::Ok;
    anyLastSampleAbove = anyLastSampleAbove || (lastSampleValid && channel.detector.isLastSampleAbove());
  }
  bool calibrating = app.calibration.phase() == CalibrationPhase::Collecting;
  app.state = determineDeviceState(calibrating, anyAlarmActive, anyLastSampleAbove);
}

// Açılıştan beri hiç geçerli değer vermeyen sensörleri NO_VALID_VALUE_LOG_INTERVAL_MS aralıkla seri
// ekrana yazar. Bu sensörlerin durumu hiç değişmediği için handleMeasurement onlar için satır yazmaz.
void logChannelsWithoutValidValue(uint32_t nowMs) {
  if (app.noValidValueLogged && nowMs - app.lastNoValidValueLogMs < NO_VALID_VALUE_LOG_INTERVAL_MS) return;
  for (size_t i = 0; i < CHANNEL_COUNT; i++) {
    if (app.channels[i].hasValidValue) continue;
    logLine(TEXT_CHANNEL_NO_VALID_VALUE, CHANNEL_DISPLAY_NAMES[i]);
    app.lastNoValidValueLogMs = nowMs;
    app.noValidValueLogged = true;
  }
}

// Her pencerede bir telemetri kaydı üretir. Bir sensör, hatta üçü birden ölçüm vermese de kayıt
// gönderilir; arızalı sensörler faultBits ile bildirilir. Kayıt gönderilmeseydi sunucu 10 saniye sonra
// cihazı çevrimdışı sayar ve çalışan sensörlerin ölçümleri de panele ulaşmazdı.
void produceTelemetry(const Measurement& measurement, uint8_t faultBits) {
  TelemetryRecord record;
  record.seq = app.telemetrySeq++;
  record.ts = measurement.windowEndEpochMs;
  record.vibrationRmsG = measurement.vibrationRmsG.value;
  record.currentMa = measurement.currentMa.value;
  record.temperatureC = measurement.temperatureC.value;
  record.pwmPercent = measurement.pwmPercent;
  record.state = app.state;
  record.sensorFaultBits = faultBits;

  // Bağlıysa ve saklanmış kayıt yoksa kayıt doğrudan gönderilir. Saklanmış kayıt varken canlı kayıt
  // da kuyruğun sonuna eklenir; böylece gönderim sırası ve seq sırası korunur. Sıra bozulsaydı sunucu
  // düşen seq değerini "cihaz yeniden başladı" diye loglardı.
  if (app.backlog.empty() && submitTelemetry(record) != SubmitResult::Deferred) return;

  // Saat alınmadıysa kayıt saklanmaz; zaman damgası olmadan sonradan gönderilen kayıtlar grafikte
  // tek bir noktaya yığılırdı.
  if (record.ts == 0) {
    app.telemetryDroppedNoClock++;
    return;
  }
  app.backlog.add(record);
}

void handleMeasurement(const Measurement& measurement, uint32_t nowMs) {
  SensorReading readings[CHANNEL_COUNT] = {measurement.vibrationRmsG, measurement.currentMa,
                                           measurement.temperatureC};
  uint8_t faultBits = 0;
  for (size_t i = 0; i < CHANNEL_COUNT; i++) {
    ChannelState& channel = app.channels[i];
    const SensorReading& reading = readings[i];
    if (reading.status != channel.lastStatus) {
      logLine(TEXT_SENSOR_STATUS_CHANGED, CHANNEL_DISPLAY_NAMES[i],
              SENSOR_STATUS_NAMES[static_cast<size_t>(reading.status)]);
      channel.lastStatus = reading.status;
    }
    if (reading.status == SensorStatus::Ok) {
      channel.lastValidValue = reading.value;
      channel.hasValidValue = true;
    } else {
      faultBits = static_cast<uint8_t>(faultBits | (1u << i));
    }
  }
  app.lastFaultBits = faultBits;

  if (app.calibration.phase() == CalibrationPhase::Collecting) {
    // Fanın hızı değişirken ölçülen akım kalibrasyonu bozar; fan hedef güce ulaşıp oturana kadar
    // pencereler kalibrasyona verilmez.
    if (app.fan.isSettled(nowMs)) handleCalibrationWindow(measurement);
  } else if (app.calibration.hasCalibration()) {
    runDetectors(readings, measurement.windowEndEpochMs);
  }

  updateDeviceState();
  logChannelsWithoutValidValue(nowMs);
  produceTelemetry(measurement, faultBits);
}

// ---------------------------------------------------------------------------------------------
// Komutlar
// ---------------------------------------------------------------------------------------------

void processCommand(const CommandMessage& message) {
  Command command;
  CommandRejectReason reason = CommandRejectReason::None;
  bool valid = parseCommand(message.payload, message.length, command, reason);
  const char* id = command.id[0] != '\0' ? command.id : NO_COMMAND_ID;
  if (!valid) {
    logLine(TEXT_COMMAND_REJECTED, id, COMMAND_REJECT_REASON_TEXTS[static_cast<size_t>(reason)]);
    return;
  }

  if (app.recentCommands.contains(command.id)) {
    logLine(TEXT_COMMAND_DUPLICATE, id);
    return;
  }
  app.recentCommands.remember(command.id);

  switch (command.type) {
    case CommandType::Calibrate:
      logLine(TEXT_COMMAND_CALIBRATE, id);
      restartCalibration();
      break;

    case CommandType::SetThreshold:
      app.temperatureThresholdC = static_cast<float>(command.temperatureThresholdC);
      settingsSaveTemperatureThreshold(app.temperatureThresholdC);
      // Sıcaklık eşiği kalibrasyon mesajının parçasıdır; mesaj yeni eşikle yeniden gönderilir.
      app.calibPublishPending = app.calibration.hasCalibration();
      logLine(TEXT_COMMAND_SET_THRESHOLD, id, command.temperatureThresholdC);
      break;

    case CommandType::SetPwm:
      // Kalibrasyon fanın o anki hızında yapılmıştır. Hız değişince akım eşiği eski hıza göre kalır;
      // akım alarmı başlayabilir. Yeni hızda yeniden kalibrasyon yapılmalıdır.
      app.fan.setTarget(command.pwmPercent);
      settingsSavePwm(command.pwmPercent);
      logLine(TEXT_COMMAND_SET_PWM, id, static_cast<unsigned>(command.pwmPercent));
      break;

    case CommandType::Count:
      break;
  }
}

void handleCommands() {
  CommandMessage message;
  while (mqttLinkReceiveCommand(message)) processCommand(message);
}

// ---------------------------------------------------------------------------------------------
// LED'ler ve durum satırı
// ---------------------------------------------------------------------------------------------

void updateLeds(uint32_t nowMs) {
  LedPattern devicePattern = LedPattern::Off;
  if (app.calibration.phase() == CalibrationPhase::Collecting) {
    devicePattern = LedPattern::SlowBlink;
  } else if (app.state == DeviceState::Alarm) {
    devicePattern = LedPattern::On;
  } else if (app.state == DeviceState::Warning) {
    devicePattern = LedPattern::FastBlink;
  } else if (app.lastFaultBits != 0) {
    devicePattern = LedPattern::DoubleBlink;
  }
  statusLedSetDevicePattern(devicePattern);

  // Bağlı cihaz sayısını okumak Wi-Fi sürücüsüne bir çağrıdır; her turda değil, aralıkla bakılır.
  if (nowMs - app.lastLinkLedRefreshMs >= LINK_LED_REFRESH_MS) {
    app.lastLinkLedRefreshMs = nowMs;
    LedPattern linkPattern = LedPattern::Off;
    if (mqttLinkIsConnected()) {
      linkPattern = LedPattern::On;
    } else if (networkLinkStationCount() > 0) {
      linkPattern = LedPattern::LinkBlink;
    }
    statusLedSetLinkPattern(linkPattern);
  }
  statusLedUpdate(nowMs);
}

void printStatusLine(uint32_t nowMs) {
  if (nowMs - app.lastStatusLineMs < STATUS_LINE_INTERVAL_MS) return;
  app.lastStatusLineMs = nowMs;

  char brokerText[IPV4_TEXT_SIZE] = "-";
  uint32_t brokerAddress = brokerDiscoveryAddress();
  if (brokerAddress != 0) formatIpv4(brokerAddress, brokerText, sizeof(brokerText));

  logLine(TEXT_STATUS_NETWORK, static_cast<unsigned long>(nowMs / MILLISECONDS_PER_SECOND),
          static_cast<unsigned long>(networkLinkStationCount()), brokerText,
          mqttLinkIsConnected() ? TEXT_CONNECTED : TEXT_NOT_CONNECTED,
          serverClockIsSynced() ? TEXT_CLOCK_STATE_SYNCED : TEXT_CLOCK_STATE_MISSING,
          static_cast<long>(serverClockLastCorrectionMs()));

  logLine(TEXT_STATUS_DEVICE, CALIBRATION_PHASE_NAMES[static_cast<size_t>(app.calibration.phase())],
          deviceStateWireName(app.state), static_cast<unsigned>(app.fan.targetPercent()),
          static_cast<unsigned>(fanAppliedPercent()), static_cast<double>(app.temperatureThresholdC));

  logLine(TEXT_STATUS_TELEMETRY, static_cast<unsigned long>(app.telemetrySeq),
          static_cast<unsigned long>(app.telemetrySent), static_cast<unsigned long>(app.backlog.storedCount()),
          static_cast<unsigned>(app.backlog.size()), static_cast<unsigned long>(app.backlog.droppedCount()),
          static_cast<unsigned long>(app.telemetryDroppedNoClock),
          static_cast<unsigned long>(app.telemetryInvalid));

  logLine(TEXT_STATUS_ALARMS, static_cast<unsigned>(app.outbox.size()),
          static_cast<unsigned long>(app.outbox.droppedCount()),
          static_cast<unsigned long>(app.alarmEventsInvalid));

  MqttLinkCounters counters = mqttLinkCounters();
  logLine(TEXT_STATUS_QUEUES, static_cast<unsigned long>(samplerLateTickCount()),
          static_cast<unsigned long>(samplerTakeLongestTickIntervalUs()),
          static_cast<unsigned long>(samplerDroppedMeasurementCount()),
          static_cast<unsigned long>(counters.commandsDropped + counters.commandsTooLong),
          static_cast<unsigned long>(counters.submitRejected),
          static_cast<unsigned long>(counters.publishFailed),
          static_cast<unsigned long>(counters.acknowledgementsDropped));

  logLine(TEXT_STATUS_MEMORY, static_cast<unsigned long>(ESP.getFreeHeap()),
          static_cast<unsigned long>(ESP.getMinFreeHeap()));
}

}  // namespace

void deviceAppBegin(const BootSettings& settings, QueueHandle_t measurementQueue) {
  uint32_t nowMs = millis();
  app.measurementQueue = measurementQueue;
  app.temperatureThresholdC = settings.temperatureThresholdC;
  app.lastStatusLineMs = nowMs;
  app.lastConnectionCount = mqttLinkConnectionCount();

  // Fan durmuş olarak başlar ve ana döngüde yumuşak kalkışla hedef güce çıkar.
  app.fan.begin(settings.pwmPercent, nowMs);

  if (settings.hasStoredCalibration) {
    // Kalıcı ayarlardaki kalibrasyon kullanılır; açılışta kalibrasyon yapılmaz. Böylece her elektrik
    // kesintisinden sonra 10 saniye eşik denetimsiz kalınmaz. Kalibrasyon ilk bağlantıda yayınlanır.
    app.calibration.loadStored(settings.storedCalibration);
    const CalibrationSet& calibration = settings.storedCalibration;
    logLine(TEXT_CALIBRATION_LOADED, calibration.vibration.threshold, calibration.current.threshold,
            static_cast<unsigned>(calibration.pwmPercent));
  } else {
    app.calibration.start();
    logLine(TEXT_CALIBRATION_WAITING_FOR_FAN, static_cast<unsigned long>(FAN_SETTLE_MS));
  }

  updateLeds(nowMs);
}

void deviceAppLoopOnce() {
  handleConnectionChanges(millis());

  // Ölçüm kuyruğu en fazla LOOP_IDLE_WAIT_MS beklenerek okunur. Bekleme sırasında işlemci diğer
  // görevlere geçer; bu süre LED ve fanın zamanlaması için yeterince kısadır.
  Measurement measurement;
  if (xQueueReceive(app.measurementQueue, &measurement, pdMS_TO_TICKS(LOOP_IDLE_WAIT_MS)) == pdTRUE) {
    handleMeasurement(measurement, millis());
    while (xQueueReceive(app.measurementQueue, &measurement, 0) == pdTRUE) {
      handleMeasurement(measurement, millis());
    }
  }

  uint32_t nowMs = millis();
  handleCommands();
  handlePublishFeedback();
  sendCalibIfPending();
  sendAlarmEvents(nowMs);
  sendBacklog(nowMs);
  app.fan.update(nowMs);
  updateLeds(nowMs);
  printStatusLine(nowMs);
}
