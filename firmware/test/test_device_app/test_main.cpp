// Asıl uygulamanın bilgisayarda çalışan testleri.
// Çalıştırma: pio test -e native_app
//
// Çalışan kod kartta çalışan kodun aynısıdır: ana döngü (device_app.cpp), üç sensör kaynağı, MPU
// sürücüsü, kalibrasyon, alarm kuyruğu ve JSON üretimi. Yalnız donanım, ağ ve saat işlevlerinin yerine
// fake_device.cpp içindeki sahteleri geçer.
// Zaman gerçekte geçmez; runSeconds(10) on saniyelik çalışmayı bir anda yapar.

#include <ArduinoJson.h>
#include <math.h>
#include <unity.h>

#include <functional>
#include <string>
#include <vector>

#include "../../src/apps/device/sensors/adc_current_source.h"
#include "../../src/apps/device/sensors/max31865_temperature_source.h"
#include "../../src/apps/device/sensors/mpu_vibration_source.h"
#include "fake_device.h"

// device_app.cpp derlenecek dosyalar arasında değil, burada doğrudan eklenir. Uygulamanın bütün durumu bu
// dosyadaki "app" değişkenindedir ve başka bir dosyadan görülemez. Her testin temiz başlaması için
// setUp onu sıfırlar.
#include "../../src/apps/device/app/device_app.cpp"

namespace {

// Testlerde kalıcı ayarlardan yüklenen kalibrasyon. Fan %60'ta yapılmış gibi.
constexpr CalibrationSet STORED_CALIBRATION = {{0.05, 0.001, 0.10}, {150.0, 3.0, 250.0}, 60};
constexpr float STORED_TEMPERATURE_THRESHOLD_C = 50.0f;

// Sahte dünyadaki normal değerler (fake_device.h).
constexpr double NORMAL_VIBRATION_G = 0.05;
constexpr double NORMAL_CURRENT_MA = 150.0;
constexpr double NORMAL_TEMPERATURE_C = 25.0;

// ---------------------------------------------------------------------------------------------
// Cihazı çalıştırma
// ---------------------------------------------------------------------------------------------

struct RunningDevice {
  MpuVibrationSource vibration;
  AdcCurrentSource current;
  Max31865TemperatureSource temperature;
  // Her 2 ms'de, örnek alınmadan önce çağrılır. Testler bir olayı saniyenin ortasında başlatmak için
  // kullanır. Parametre, açılıştan beri kaçıncı uyanış olduğudur.
  std::function<void(uint32_t tick)> onTick;
  uint32_t tickCount = 0;

  // main.cpp içindeki setup'ın yaptığı iş: önce sensörler, sonra uygulama başlatılır.
  void boot(uint8_t pwmPercent = 0) {
    vibration.begin();
    current.begin();
    temperature.begin();
    BootSettings settings = {true, STORED_CALIBRATION, STORED_TEMPERATURE_THRESHOLD_C, pwmPercent};
    deviceAppBegin(settings, nullptr);
  }

  // Örnekleme görevinin, sıcaklık görevinin ve ana döngünün bir saniyede yaptığı iş.
  void runSecond() {
    SensorReading temperatureReading = temperature.read(0);
    for (uint32_t tick = 0; tick < TICKS_PER_WINDOW; tick++) {
      if (onTick) onTick(tickCount);
      tickCount++;
      fake.nowMs += SAMPLE_TICK_MS;
      vibration.sampleTick();
      current.sampleTick();
      // Ana döngü ölçüm beklerken LOOP_IDLE_WAIT_MS'de bir döner.
      if (tick % (LOOP_IDLE_WAIT_MS / SAMPLE_TICK_MS) == 0) deviceAppLoopOnce();
    }

    Measurement measurement = {};
    measurement.windowEndEpochMs = epochMillisOrZero();
    measurement.vibrationRmsG = vibration.finishWindow(0);
    measurement.currentMa = current.finishWindow(0);
    measurement.temperatureC = temperatureReading;
    measurement.pwmPercent = fanAppliedPercent();
    fake.measurements.push_back(measurement);
    deviceAppLoopOnce();
  }

  void runSeconds(uint32_t seconds) {
    for (uint32_t i = 0; i < seconds; i++) runSecond();
  }
};

// ---------------------------------------------------------------------------------------------
// Yayınlanan mesajları okuma
// ---------------------------------------------------------------------------------------------

struct Telemetry {
  uint32_t seq;
  int64_t ts;
  bool hasVibration;
  double vibrationG;
  bool hasCurrent;
  double currentMa;
  bool hasTemperature;
  double temperatureC;
  std::string state;
  // sensor_faults listesi, virgülle ayrılmış. Alan yoksa boştur.
  std::string faults;
};

Telemetry readTelemetry(const std::string& json) {
  JsonDocument document;
  TEST_ASSERT_TRUE_MESSAGE(deserializeJson(document, json) == DeserializationError::Ok, json.c_str());
  Telemetry telemetry;
  telemetry.seq = document["seq"].as<uint32_t>();
  telemetry.ts = document["ts"].as<int64_t>();
  telemetry.hasVibration = document["vib_rms_g"].is<double>();
  telemetry.vibrationG = document["vib_rms_g"].as<double>();
  telemetry.hasCurrent = document["current_ma"].is<double>();
  telemetry.currentMa = document["current_ma"].as<double>();
  telemetry.hasTemperature = document["temp_c"].is<double>();
  telemetry.temperatureC = document["temp_c"].as<double>();
  telemetry.state = document["state"].as<const char*>();
  for (JsonVariantConst fault : document["sensor_faults"].as<JsonArrayConst>()) {
    if (!telemetry.faults.empty()) telemetry.faults += ",";
    telemetry.faults += fault.as<const char*>();
  }
  return telemetry;
}

std::vector<Telemetry> publishedTelemetry() {
  std::vector<Telemetry> messages;
  for (const PublishedMessage& message : fake.published) {
    if (message.topic == TopicKind::Telemetry) messages.push_back(readTelemetry(message.payload));
  }
  return messages;
}

Telemetry lastTelemetry() {
  std::vector<Telemetry> messages = publishedTelemetry();
  TEST_ASSERT_FALSE_MESSAGE(messages.empty(), "Hiç telemetri yayınlanmadı");
  return messages.back();
}

// Yayınlanan alarm olayları, "vibration start" biçiminde.
std::vector<std::string> publishedAlarms() {
  std::vector<std::string> alarms;
  for (const PublishedMessage& message : fake.published) {
    if (message.topic != TopicKind::Alarm) continue;
    JsonDocument document;
    deserializeJson(document, message.payload);
    alarms.push_back(std::string(document["type"].as<const char*>()) + " " +
                     document["event"].as<const char*>());
  }
  return alarms;
}

// Yayınlanan alarm olaylarının zaman damgaları, sırayla.
std::vector<int64_t> publishedAlarmTimes() {
  std::vector<int64_t> times;
  for (const PublishedMessage& message : fake.published) {
    if (message.topic != TopicKind::Alarm) continue;
    JsonDocument document;
    deserializeJson(document, message.payload);
    times.push_back(document["ts"].as<int64_t>());
  }
  return times;
}

// Yayınlanan mesajların konuları, sırayla. C: kalibrasyon, A: alarm, T: telemetri.
std::string publishedTopics() {
  std::string topics;
  for (const PublishedMessage& message : fake.published) {
    topics += message.topic == TopicKind::Calib ? 'C' : message.topic == TopicKind::Alarm ? 'A' : 'T';
  }
  return topics;
}

// Kart yeni açılmış gibi: bağlantı yok, saat bilinmiyor.
void startWithoutConnection() {
  fake.mqttConnected = false;
  fake.mqttConnectionCount = 0;
  fake.clockStartEpochMs = 0;
}

constexpr int64_t CLOCK_START_EPOCH_MS = 1798080000000;

// Saat alınır ve bağlantı kurulur. Gerçekte saat bağlantıdan hemen önce alınır.
void connectWithClock() {
  fake.clockStartEpochMs = CLOCK_START_EPOCH_MS;
  fake.mqttConnectionCount++;
  fake.mqttConnected = true;
}

// Üç sensörün de çalıştığı bir mesaj: üç değer de var ve arıza listesi yok.
void assertAllSensorsWork(const Telemetry& telemetry) {
  TEST_ASSERT_EQUAL_STRING("", telemetry.faults.c_str());
  TEST_ASSERT_TRUE(telemetry.hasVibration);
  TEST_ASSERT_TRUE(telemetry.hasCurrent);
  TEST_ASSERT_TRUE(telemetry.hasTemperature);
  TEST_ASSERT_DOUBLE_WITHIN(0.001, NORMAL_VIBRATION_G, telemetry.vibrationG);
  TEST_ASSERT_DOUBLE_WITHIN(1.0, NORMAL_CURRENT_MA, telemetry.currentMa);
  TEST_ASSERT_DOUBLE_WITHIN(0.1, NORMAL_TEMPERATURE_C, telemetry.temperatureC);
}

void assertVibrationMissingButOthersWork(const Telemetry& telemetry) {
  TEST_ASSERT_EQUAL_STRING("vibration", telemetry.faults.c_str());
  TEST_ASSERT_FALSE(telemetry.hasVibration);
  TEST_ASSERT_DOUBLE_WITHIN(1.0, NORMAL_CURRENT_MA, telemetry.currentMa);
  TEST_ASSERT_DOUBLE_WITHIN(0.1, NORMAL_TEMPERATURE_C, telemetry.temperatureC);
}

}  // namespace

void setUp() {
  fake = FakeDevice();
  app = AppState();
}

void tearDown() {}

// ---------------------------------------------------------------------------------------------
// Telemetri metni
// Beklenen üç metin sunucunun testinde de vardır (PayloadValidatorTests,
// Telemetry_MessagesProducedByDeviceFirmware_AreAccepted). Biri değişirse diğeri de değiştirilmelidir.
// ---------------------------------------------------------------------------------------------

namespace {

TelemetryRecord exampleRecord() {
  TelemetryRecord record;
  record.seq = 7;
  record.ts = 1797788891605;
  record.vibrationRmsG = 0.04213f;
  record.currentMa = 187.46f;
  record.temperatureC = 31.618f;
  record.pwmPercent = 60;
  record.state = DeviceState::Normal;
  record.sensorFaultBits = 0;
  return record;
}

std::string telemetryJson(const TelemetryRecord& record, size_t bufferSize = PAYLOAD_BUFFER_SIZE) {
  std::vector<char> buffer(bufferSize);
  size_t length = buildTelemetryJson(record, buffer.data(), buffer.size());
  return std::string(buffer.data(), length);
}

}  // namespace

void test_json_with_all_sensors() {
  TEST_ASSERT_EQUAL_STRING(
      "{\"seq\":7,\"ts\":1797788891605,\"vib_rms_g\":0.0421,\"current_ma\":187.5,\"temp_c\":31.62,"
      "\"pwm\":60,\"state\":\"normal\"}",
      telemetryJson(exampleRecord()).c_str());
}

void test_json_without_faulty_sensor_value() {
  TelemetryRecord record = exampleRecord();
  record.sensorFaultBits = 0b001;
  // Arızalı sensörün değeri ne olursa olsun mesaja girmemeli.
  record.vibrationRmsG = NAN;
  const char* expected =
      "{\"seq\":7,\"ts\":1797788891605,\"current_ma\":187.5,\"temp_c\":31.62,\"pwm\":60,"
      "\"state\":\"normal\",\"sensor_faults\":[\"vibration\"]}";
  TEST_ASSERT_EQUAL_STRING(expected, telemetryJson(record).c_str());
  record.vibrationRmsG = 0.9f;
  TEST_ASSERT_EQUAL_STRING(expected, telemetryJson(record).c_str());
}

void test_json_with_all_sensors_faulty() {
  TelemetryRecord record = exampleRecord();
  record.sensorFaultBits = 0b111;
  TEST_ASSERT_EQUAL_STRING(
      "{\"seq\":7,\"ts\":1797788891605,\"pwm\":60,\"state\":\"normal\","
      "\"sensor_faults\":[\"vibration\",\"current\",\"temperature\"]}",
      telemetryJson(record).c_str());
}

void test_json_is_not_built_when_working_sensor_has_no_number() {
  // Çalışan sensörün değeri sayı değilse sunucu mesajı reddederdi; böyle bir mesaj hiç üretilmemeli.
  // Başka bir sensörün arızalı olması bunu değiştirmez.
  TelemetryRecord record = exampleRecord();
  record.temperatureC = NAN;
  TEST_ASSERT_EQUAL_STRING("", telemetryJson(record).c_str());
  record.sensorFaultBits = 0b001;
  TEST_ASSERT_EQUAL_STRING("", telemetryJson(record).c_str());
}

void test_json_is_not_cut_when_buffer_is_small() {
  TelemetryRecord record = exampleRecord();
  record.sensorFaultBits = 0b111;
  size_t fullLength = telemetryJson(record).size();
  TEST_ASSERT_EQUAL_STRING("", telemetryJson(record, fullLength).c_str());
  TEST_ASSERT_EQUAL_UINT32(fullLength, telemetryJson(record, fullLength + 1).size());
}

// ---------------------------------------------------------------------------------------------
// Açılışta başlamayan sensör
// ---------------------------------------------------------------------------------------------

void test_all_sensors_working() {
  RunningDevice device;
  device.boot();
  device.runSeconds(10);

  std::vector<Telemetry> messages = publishedTelemetry();
  TEST_ASSERT_EQUAL_UINT32(10, messages.size());
  for (size_t i = 0; i < messages.size(); i++) {
    TEST_ASSERT_EQUAL_UINT32(i, messages[i].seq);
    TEST_ASSERT_EQUAL_STRING("normal", messages[i].state.c_str());
    assertAllSensorsWork(messages[i]);
  }
  TEST_ASSERT_EQUAL(LedPattern::Off, fake.ledPattern);
}

void test_vibration_sensor_missing_at_boot_does_not_stop_telemetry() {
  fake.mpuConnected = false;
  RunningDevice device;
  device.boot();
  device.runSeconds(20);

  // Her saniye bir mesaj gider; akım ve sıcaklık vardır, titreşim arızalı bildirilir.
  std::vector<Telemetry> messages = publishedTelemetry();
  TEST_ASSERT_EQUAL_UINT32(20, messages.size());
  for (size_t i = 0; i < messages.size(); i++) {
    TEST_ASSERT_EQUAL_UINT32(i, messages[i].seq);
    assertVibrationMissingButOthersWork(messages[i]);
  }
  TEST_ASSERT_EQUAL(LedPattern::DoubleBlink, fake.ledPattern);
}

void test_vibration_sensor_connected_later_joins_without_reset() {
  fake.mpuConnected = false;
  RunningDevice device;
  device.boot();
  device.runSeconds(12);

  fake.mpuConnected = true;
  uint32_t secondsUntilValue = 0;
  while (!lastTelemetry().hasVibration && secondsUntilValue < 30) {
    device.runSecond();
    secondsUntilValue++;
  }

  // En fazla 5 saniye yeniden deneme aralığı, sonra tam bir ölçüm penceresi.
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(7, secondsUntilValue);
  assertAllSensorsWork(lastTelemetry());
  TEST_ASSERT_EQUAL(LedPattern::Off, fake.ledPattern);
}

void test_temperature_sensor_missing_at_boot_then_connected() {
  fake.max31865Connected = false;
  RunningDevice device;
  device.boot();
  device.runSeconds(5);

  std::vector<Telemetry> messages = publishedTelemetry();
  TEST_ASSERT_EQUAL_UINT32(5, messages.size());
  for (const Telemetry& telemetry : messages) {
    TEST_ASSERT_EQUAL_STRING("temperature", telemetry.faults.c_str());
    TEST_ASSERT_FALSE(telemetry.hasTemperature);
    TEST_ASSERT_DOUBLE_WITHIN(0.001, NORMAL_VIBRATION_G, telemetry.vibrationG);
  }

  fake.max31865Connected = true;
  device.runSeconds(2);
  assertAllSensorsWork(lastTelemetry());
}

void test_no_sensor_works_but_device_still_reports() {
  fake.mpuConnected = false;
  fake.max31865Connected = false;
  fake.currentZeroMillivolts = 0;
  RunningDevice device;
  device.boot();
  device.runSeconds(5);

  std::vector<Telemetry> messages = publishedTelemetry();
  TEST_ASSERT_EQUAL_UINT32(5, messages.size());
  for (const Telemetry& telemetry : messages) {
    TEST_ASSERT_EQUAL_STRING("vibration,current,temperature", telemetry.faults.c_str());
    TEST_ASSERT_FALSE(telemetry.hasVibration || telemetry.hasCurrent || telemetry.hasTemperature);
  }
}

void test_missing_sensor_is_written_to_serial_at_intervals() {
  fake.mpuConnected = false;
  RunningDevice device;
  device.boot();
  device.runSeconds(25);

  // NO_VALID_VALUE_LOG_INTERVAL_MS 10 saniyedir: 1., 11. ve 21. saniyede birer satır beklenir.
  size_t lineCount = 0;
  for (const std::string& line : fake.logLines) {
    if (line.find("titreşim sensöründen geçerli değer gelmedi") != std::string::npos) lineCount++;
  }
  TEST_ASSERT_EQUAL_UINT32(3, lineCount);
}

// ---------------------------------------------------------------------------------------------
// Çalışırken kopan sensör
// ---------------------------------------------------------------------------------------------

void test_lost_sensor_does_not_keep_sending_its_last_value() {
  RunningDevice device;
  device.boot();
  device.runSeconds(5);
  assertAllSensorsWork(lastTelemetry());

  fake.mpuConnected = false;
  device.runSeconds(5);
  std::vector<Telemetry> messages = publishedTelemetry();
  TEST_ASSERT_EQUAL_UINT32(10, messages.size());
  for (size_t i = 5; i < 10; i++) assertVibrationMissingButOthersWork(messages[i]);
  TEST_ASSERT_EQUAL(LedPattern::DoubleBlink, fake.ledPattern);

  fake.mpuConnected = true;
  device.runSeconds(3);
  assertAllSensorsWork(lastTelemetry());
}

void test_vibration_sensor_power_loss_never_doubles_the_value() {
  // Gücü kesilip gelen çip ±2 g aralığına döner ve ivmeyi iki kat büyük gösterir. Kesinti saniyenin
  // hangi anında başlarsa başlasın ve ne kadar sürerse sürsün, yanlış değer hiç gönderilmemeli.
  for (uint32_t cutLengthTicks : {1u, 3u, 10u, 120u, 700u}) {
    for (uint32_t offsetTicks = 0; offsetTicks < TICKS_PER_WINDOW; offsetTicks += 45) {
      setUp();
      RunningDevice device;
      device.boot();
      uint32_t cutStart = 3 * TICKS_PER_WINDOW + offsetTicks;
      device.onTick = [&](uint32_t tick) {
        if (tick == cutStart) {
          fake.mpuConnected = false;
          fake.powerCycleMpu();
        }
        if (tick == cutStart + cutLengthTicks) fake.mpuConnected = true;
      };
      device.runSeconds(9);

      uint32_t missingCount = 0;
      for (const Telemetry& telemetry : publishedTelemetry()) {
        if (telemetry.hasVibration) {
          TEST_ASSERT_DOUBLE_WITHIN(0.001, NORMAL_VIBRATION_G, telemetry.vibrationG);
        } else {
          missingCount++;
        }
      }
      // Kesinti en az bir pencereyi geçersiz kılar ve sensör test bitmeden geri gelir.
      TEST_ASSERT_GREATER_OR_EQUAL_UINT32(1, missingCount);
      assertAllSensorsWork(lastTelemetry());
    }
  }
}

void test_broken_pt100_wire_is_a_fault_and_is_not_read_twice() {
  RunningDevice device;
  device.boot();
  device.runSeconds(2);

  fake.pt100WireBroken = true;
  uint32_t readsBefore = fake.temperatureReadCount;
  device.runSecond();
  TEST_ASSERT_EQUAL_STRING("temperature", lastTelemetry().faults.c_str());
  TEST_ASSERT_FALSE(lastTelemetry().hasTemperature);
  // Haberleşme sağlam olduğu için ikinci okuma sonucu değiştirmezdi.
  TEST_ASSERT_EQUAL_UINT32(readsBefore + 1, fake.temperatureReadCount);

  fake.pt100WireBroken = false;
  device.runSecond();
  assertAllSensorsWork(lastTelemetry());
}

void test_corrupted_temperature_read_is_repeated_in_the_same_second() {
  RunningDevice device;
  device.boot();
  device.runSeconds(2);

  fake.corruptedTemperatureReads = 1;
  uint32_t readsBefore = fake.temperatureReadCount;
  device.runSecond();
  assertAllSensorsWork(lastTelemetry());
  TEST_ASSERT_EQUAL_UINT32(readsBefore + 2, fake.temperatureReadCount);
}

void test_temperature_is_a_fault_when_the_repeated_read_is_corrupted_too() {
  RunningDevice device;
  device.boot();
  device.runSeconds(2);

  fake.corruptedTemperatureReads = 2;
  device.runSecond();
  TEST_ASSERT_EQUAL_STRING("temperature", lastTelemetry().faults.c_str());
  device.runSecond();
  assertAllSensorsWork(lastTelemetry());
}

// ---------------------------------------------------------------------------------------------
// Arızalı sensör ve alarmlar
// ---------------------------------------------------------------------------------------------

void test_other_alarms_work_while_a_sensor_is_missing() {
  fake.mpuConnected = false;
  RunningDevice device;
  device.boot();
  device.runSeconds(3);

  fake.temperatureC = STORED_TEMPERATURE_THRESHOLD_C + 5;
  device.runSeconds(5);

  std::vector<std::string> alarms = publishedAlarms();
  TEST_ASSERT_EQUAL_UINT32(1, alarms.size());
  TEST_ASSERT_EQUAL_STRING("temperature start", alarms[0].c_str());
  TEST_ASSERT_EQUAL_STRING("alarm", lastTelemetry().state.c_str());
}

void test_alarm_stays_open_until_the_lost_sensor_measures_again() {
  RunningDevice device;
  device.boot();
  device.runSeconds(2);
  fake.vibrationG = 0.3;
  device.runSeconds(5);
  TEST_ASSERT_EQUAL_UINT32(1, publishedAlarms().size());
  TEST_ASSERT_EQUAL_STRING("vibration start", publishedAlarms()[0].c_str());

  // Sensör alarm sürerken koptu. Titreşimin düştüğü ölçülmediği için alarm bitti denemez.
  fake.mpuConnected = false;
  device.runSeconds(10);
  TEST_ASSERT_EQUAL_UINT32(1, publishedAlarms().size());
  TEST_ASSERT_EQUAL_STRING("alarm", lastTelemetry().state.c_str());
  TEST_ASSERT_EQUAL_STRING("vibration", lastTelemetry().faults.c_str());

  // Sensör geri geldi ve titreşim normal: alarm kapanır.
  fake.vibrationG = NORMAL_VIBRATION_G;
  fake.mpuConnected = true;
  device.runSeconds(8);
  TEST_ASSERT_EQUAL_UINT32(2, publishedAlarms().size());
  TEST_ASSERT_EQUAL_STRING("vibration end", publishedAlarms()[1].c_str());
  TEST_ASSERT_EQUAL_STRING("normal", lastTelemetry().state.c_str());
}

void test_warning_does_not_remain_after_its_sensor_is_lost() {
  // Kablo çekilirken sensör sarsılır: son ölçüm eşiğin üstünde kalır, hemen ardından sensör kopar.
  RunningDevice device;
  device.boot();
  device.runSeconds(2);
  fake.vibrationG = 0.3;
  device.runSecond();
  TEST_ASSERT_EQUAL_STRING("warning", lastTelemetry().state.c_str());

  fake.mpuConnected = false;
  device.runSeconds(2);
  TEST_ASSERT_EQUAL_STRING("normal", lastTelemetry().state.c_str());
  TEST_ASSERT_EQUAL_STRING("vibration", lastTelemetry().faults.c_str());
  TEST_ASSERT_EQUAL(LedPattern::DoubleBlink, fake.ledPattern);
}

// ---------------------------------------------------------------------------------------------
// Bağlantı yokken saklanan telemetri
// ---------------------------------------------------------------------------------------------

void test_stored_telemetry_keeps_the_fault_of_its_own_second() {
  RunningDevice device;
  device.boot();
  device.runSeconds(3);  // seq 0-2

  fake.mqttConnected = false;
  device.runSeconds(2);  // seq 3-4: bağlantı yok, sensörler çalışıyor
  fake.pt100WireBroken = true;
  device.runSeconds(3);  // seq 5-7: bağlantı yok, sıcaklık sensörü arızalı
  fake.pt100WireBroken = false;
  device.runSeconds(2);  // seq 8-9
  TEST_ASSERT_EQUAL_UINT32(3, publishedTelemetry().size());

  fake.mqttConnected = true;
  fake.mqttConnectionCount++;
  device.runSeconds(3);  // seq 10-12

  std::vector<Telemetry> messages = publishedTelemetry();
  TEST_ASSERT_EQUAL_UINT32(13, messages.size());
  for (size_t i = 0; i < messages.size(); i++) {
    TEST_ASSERT_EQUAL_UINT32(i, messages[i].seq);
    bool temperatureWasFaulty = i >= 5 && i <= 7;
    TEST_ASSERT_EQUAL_STRING(temperatureWasFaulty ? "temperature" : "", messages[i].faults.c_str());
    TEST_ASSERT_EQUAL(!temperatureWasFaulty, messages[i].hasTemperature);
    if (i > 0) TEST_ASSERT_INT64_WITHIN(100, messages[i - 1].ts + 1000, messages[i].ts);
  }
}

// ---------------------------------------------------------------------------------------------
// Bağlantıdan önce oluşan alarmlar
// ---------------------------------------------------------------------------------------------

void test_alarm_is_sent_once_when_the_connection_is_made_during_the_queue_wait() {
  // 24 Aralık 2026'da kartta görülen hata: bağlantı ana döngü beklerken kurulunca alarm önce kalibrasyondan
  // önce, sonra bir kez daha gönderiliyordu.
  startWithoutConnection();
  fake.vibrationG = 0.28;
  RunningDevice device;
  device.boot(60);
  device.runSeconds(6);
  TEST_ASSERT_EQUAL_STRING("", publishedTopics().c_str());

  fake.duringNextQueueWait = connectWithClock;
  device.runSeconds(2);
  TEST_ASSERT_EQUAL_STRING("CATT", publishedTopics().c_str());
  TEST_ASSERT_EQUAL_STRING("vibration start", publishedAlarms()[0].c_str());
}

void test_reconnection_during_the_queue_wait_keeps_the_sending_order() {
  RunningDevice device;
  device.boot(60);
  device.runSeconds(2);
  fake.mqttConnected = false;
  fake.vibrationG = 0.28;
  device.runSeconds(4);  // üçüncü saniyede alarm başlar
  fake.published.clear();

  // Önce kalibrasyon, sonra alarm, sonra saklanan dört ölçüm, en son yeni ölçümler.
  fake.duringNextQueueWait = connectWithClock;
  device.runSeconds(2);
  TEST_ASSERT_EQUAL_STRING("CATTTTTT", publishedTopics().c_str());
  std::vector<Telemetry> messages = publishedTelemetry();
  for (size_t i = 0; i < messages.size(); i++) TEST_ASSERT_EQUAL_UINT32(2 + i, messages[i].seq);
}

void test_stored_telemetry_waits_until_the_new_connection_is_handled() {
  RunningDevice device;
  device.boot(60);
  device.runSeconds(2);
  fake.mqttConnected = false;
  device.runSeconds(3);
  fake.published.clear();

  // Bekleyen alarm yok. Kalibrasyon yine de saklanan ölçümlerden önce gitmeli.
  fake.duringNextQueueWait = connectWithClock;
  device.runSeconds(1);
  TEST_ASSERT_EQUAL_STRING("CTTTT", publishedTopics().c_str());
}

void test_live_telemetry_waits_until_the_new_connection_is_handled() {
  RunningDevice device;
  device.boot(60);
  device.runSeconds(2);
  fake.published.clear();

  // Bağlantı, saniyenin ölçümünün okunduğu turda kopup yeniden kurulur. Saklanmış ölçüm yoktur.
  device.onTick = [](uint32_t tick) {
    if (tick % TICKS_PER_WINDOW == TICKS_PER_WINDOW - 1) {
      fake.duringNextQueueWait = [] { fake.mqttConnectionCount++; };
    }
  };
  device.runSecond();
  device.onTick = nullptr;
  device.runSecond();
  TEST_ASSERT_EQUAL_STRING("CTT", publishedTopics().c_str());
}

void test_alarm_before_the_clock_gets_its_own_time() {
  // Alarm bağlantıdan önce başlar ve biter. İki olay da oluştuğu anı taşımalı; bağlantı anını değil.
  startWithoutConnection();
  RunningDevice device;
  device.boot(60);
  device.runSeconds(2);
  fake.vibrationG = 0.28;
  device.runSeconds(3);
  int64_t startedAt = CLOCK_START_EPOCH_MS + fake.nowMs;
  device.runSeconds(4);
  fake.vibrationG = NORMAL_VIBRATION_G;
  device.runSeconds(3);
  int64_t endedAt = CLOCK_START_EPOCH_MS + fake.nowMs;
  device.runSeconds(5);

  connectWithClock();
  device.runSeconds(1);
  std::vector<int64_t> times = publishedAlarmTimes();
  TEST_ASSERT_EQUAL_UINT32(2, times.size());
  TEST_ASSERT_INT64_WITHIN(10, startedAt, times[0]);
  TEST_ASSERT_INT64_WITHIN(10, endedAt, times[1]);
}

void test_alarm_is_sent_without_time_when_the_clock_is_never_set() {
  startWithoutConnection();
  fake.vibrationG = 0.28;
  RunningDevice device;
  device.boot(60);
  device.runSeconds(4);
  fake.mqttConnectionCount++;
  fake.mqttConnected = true;
  device.runSeconds(1);
  TEST_ASSERT_EQUAL_UINT32(1, publishedAlarmTimes().size());
  TEST_ASSERT_EQUAL_INT64(0, publishedAlarmTimes()[0]);
}

void test_unacknowledged_alarm_is_repeated_unchanged() {
  // Sunucu tekrarı, mesajın bir öncekiyle birebir aynı olmasından anlar. Saat arada düzeltilse de olayın
  // zamanı değişmemeli.
  startWithoutConnection();
  fake.vibrationG = 0.28;
  fake.brokerAcknowledges = false;
  RunningDevice device;
  device.boot(60);
  device.runSeconds(4);
  connectWithClock();
  device.runSeconds(1);

  fake.mqttConnected = false;
  device.runSeconds(2);
  fake.clockStartEpochMs += 700;
  fake.mqttConnectionCount++;
  fake.mqttConnected = true;
  fake.brokerAcknowledges = true;
  device.runSeconds(2);

  std::vector<std::string> alarmPayloads;
  for (const PublishedMessage& message : fake.published) {
    if (message.topic == TopicKind::Alarm) alarmPayloads.push_back(message.payload);
  }
  TEST_ASSERT_EQUAL_UINT32(2, alarmPayloads.size());
  TEST_ASSERT_EQUAL_STRING(alarmPayloads[0].c_str(), alarmPayloads[1].c_str());
}

// ---------------------------------------------------------------------------------------------
// Akım sensörünün sıfır noktası
// ---------------------------------------------------------------------------------------------

void test_invalid_current_zero_is_measured_again_only_when_the_fan_stops() {
  // Kart açılırken akım sensörü bağlı değildi.
  fake.currentZeroMillivolts = 100;
  RunningDevice device;
  device.boot(60);
  device.runSeconds(3);
  TEST_ASSERT_EQUAL_STRING("current", lastTelemetry().faults.c_str());

  // Sensör takıldı ama fan dönüyor; akım geçerken sıfır noktası ölçülemez.
  fake.currentZeroMillivolts = 2560;
  device.runSeconds(5);
  TEST_ASSERT_EQUAL_STRING("current", lastTelemetry().faults.c_str());

  app.fan.setTarget(0);
  fake.currentMa = 0;
  device.runSeconds(6);
  TEST_ASSERT_EQUAL_STRING("", lastTelemetry().faults.c_str());
  TEST_ASSERT_DOUBLE_WITHIN(0.1, 0.0, lastTelemetry().currentMa);

  app.fan.setTarget(60);
  fake.currentMa = NORMAL_CURRENT_MA;
  device.runSeconds(3);
  TEST_ASSERT_DOUBLE_WITHIN(1.0, NORMAL_CURRENT_MA, lastTelemetry().currentMa);
}

void test_valid_current_zero_never_changes() {
  RunningDevice device;
  device.boot(60);
  device.runSeconds(3);
  TEST_ASSERT_DOUBLE_WITHIN(1.0, NORMAL_CURRENT_MA, lastTelemetry().currentMa);

  // Sensörün sıfırı 50 mA kaydı ve fan durdu. Sıfır noktası yenilenseydi kayma gizlenirdi.
  constexpr double DRIFT_MA = 50.0;
  fake.currentZeroMillivolts += DRIFT_MA * ACS712_MILLIVOLTS_PER_AMP / 1000.0;
  app.fan.setTarget(0);
  fake.currentMa = 0;
  device.runSeconds(10);
  TEST_ASSERT_DOUBLE_WITHIN(0.1, 0.0, lastTelemetry().currentMa);

  app.fan.setTarget(60);
  fake.currentMa = NORMAL_CURRENT_MA;
  device.runSeconds(3);
  TEST_ASSERT_DOUBLE_WITHIN(1.0, NORMAL_CURRENT_MA - DRIFT_MA, lastTelemetry().currentMa);
}

void test_small_negative_current_is_zero_and_large_one_is_a_fault() {
  RunningDevice device;
  device.boot();
  // Uzun testlerde fan dururken görülen en düşük değer.
  fake.currentMa = -69;
  device.runSeconds(2);
  TEST_ASSERT_EQUAL_STRING("", lastTelemetry().faults.c_str());
  TEST_ASSERT_DOUBLE_WITHIN(0.01, 0.0, lastTelemetry().currentMa);
  TEST_ASSERT_EQUAL(LedPattern::Off, fake.ledPattern);

  // Bu kadar eksi akım ancak sensör ters bağlanırsa okunur.
  fake.currentMa = -150;
  device.runSeconds(2);
  TEST_ASSERT_EQUAL_STRING("current", lastTelemetry().faults.c_str());
}

// ---------------------------------------------------------------------------------------------
// Akım sensörünün çıkış kablosu
// Cihaz 2 A'in üstünü sensör arızası sayar. Fan %100'de yaklaşık 0,25 A çektiği için bu kadar büyük bir
// değer gerçek bir akım olamaz.
// ---------------------------------------------------------------------------------------------

void test_loose_current_wire_is_a_fault_and_not_an_alarm() {
  // Sınır yokken bu gerilimlerin çoğu 2 ile 39 A arasında bir akım gibi görünüyor ve alarm başlatıyordu.
  for (double pinMillivolts : {0.0, 142.0, 1000.0, 2000.0, 2400.0, 3000.0, 3300.0}) {
    setUp();
    RunningDevice device;
    device.boot(60);
    device.runSeconds(3);
    assertAllSensorsWork(lastTelemetry());

    fake.currentWireConnected = false;
    fake.floatingPinMillivolts = pinMillivolts;
    device.runSeconds(5);
    TEST_ASSERT_EQUAL_STRING("current", lastTelemetry().faults.c_str());
    TEST_ASSERT_FALSE(lastTelemetry().hasCurrent);
    TEST_ASSERT_EQUAL_STRING("normal", lastTelemetry().state.c_str());
    TEST_ASSERT_EQUAL_UINT32(0, publishedAlarms().size());

    // Kablo takılınca ölçüm, kart yeniden başlatılmadan geri gelir.
    fake.currentWireConnected = true;
    device.runSeconds(2);
    assertAllSensorsWork(lastTelemetry());
  }
}

void test_current_wire_loosened_in_the_middle_of_a_second_does_not_start_an_alarm() {
  // Kablo saniyenin sonuna doğru çıkarsa o saniyenin ortalaması 2 A'in altında, ama eşiğin üstünde
  // kalabilir. Tek bir yüksek ölçüm alarm başlatmaz; sonraki saniyeler arıza sayılır.
  for (uint32_t offsetTicks : {0u, 100u, 250u, 400u, 450u, 480u, 490u, 499u}) {
    setUp();
    RunningDevice device;
    device.boot(60);
    uint32_t cutTick = 3 * TICKS_PER_WINDOW + offsetTicks;
    device.onTick = [&](uint32_t tick) {
      if (tick == cutTick) fake.currentWireConnected = false;
    };
    device.runSeconds(10);
    TEST_ASSERT_EQUAL_UINT32(0, publishedAlarms().size());
    TEST_ASSERT_EQUAL_STRING("current", lastTelemetry().faults.c_str());
    TEST_ASSERT_EQUAL_STRING("normal", lastTelemetry().state.c_str());
  }
}

void test_high_current_the_fan_could_draw_is_still_an_alarm() {
  // Sıkışan bir fan normalin çok üstünde akım çeker. Sınır, gerçek bir aşırı yükü gizlememeli.
  RunningDevice device;
  device.boot(60);
  device.runSeconds(3);

  fake.currentMa = 1950;
  device.runSeconds(5);
  TEST_ASSERT_EQUAL_STRING("", lastTelemetry().faults.c_str());
  TEST_ASSERT_DOUBLE_WITHIN(5.0, 1950.0, lastTelemetry().currentMa);
  TEST_ASSERT_EQUAL_UINT32(1, publishedAlarms().size());
  TEST_ASSERT_EQUAL_STRING("current start", publishedAlarms()[0].c_str());

  // Sınırın hemen üstü ise arızadır. Süren alarm, akımın düştüğü ölçülmediği için açık kalır.
  fake.currentMa = 2050;
  device.runSeconds(5);
  TEST_ASSERT_EQUAL_STRING("current", lastTelemetry().faults.c_str());
  TEST_ASSERT_EQUAL_UINT32(1, publishedAlarms().size());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_json_with_all_sensors);
  RUN_TEST(test_json_without_faulty_sensor_value);
  RUN_TEST(test_json_with_all_sensors_faulty);
  RUN_TEST(test_json_is_not_built_when_working_sensor_has_no_number);
  RUN_TEST(test_json_is_not_cut_when_buffer_is_small);
  RUN_TEST(test_all_sensors_working);
  RUN_TEST(test_vibration_sensor_missing_at_boot_does_not_stop_telemetry);
  RUN_TEST(test_vibration_sensor_connected_later_joins_without_reset);
  RUN_TEST(test_temperature_sensor_missing_at_boot_then_connected);
  RUN_TEST(test_no_sensor_works_but_device_still_reports);
  RUN_TEST(test_missing_sensor_is_written_to_serial_at_intervals);
  RUN_TEST(test_lost_sensor_does_not_keep_sending_its_last_value);
  RUN_TEST(test_vibration_sensor_power_loss_never_doubles_the_value);
  RUN_TEST(test_broken_pt100_wire_is_a_fault_and_is_not_read_twice);
  RUN_TEST(test_corrupted_temperature_read_is_repeated_in_the_same_second);
  RUN_TEST(test_temperature_is_a_fault_when_the_repeated_read_is_corrupted_too);
  RUN_TEST(test_other_alarms_work_while_a_sensor_is_missing);
  RUN_TEST(test_alarm_stays_open_until_the_lost_sensor_measures_again);
  RUN_TEST(test_warning_does_not_remain_after_its_sensor_is_lost);
  RUN_TEST(test_stored_telemetry_keeps_the_fault_of_its_own_second);
  RUN_TEST(test_alarm_is_sent_once_when_the_connection_is_made_during_the_queue_wait);
  RUN_TEST(test_reconnection_during_the_queue_wait_keeps_the_sending_order);
  RUN_TEST(test_stored_telemetry_waits_until_the_new_connection_is_handled);
  RUN_TEST(test_live_telemetry_waits_until_the_new_connection_is_handled);
  RUN_TEST(test_alarm_before_the_clock_gets_its_own_time);
  RUN_TEST(test_alarm_is_sent_without_time_when_the_clock_is_never_set);
  RUN_TEST(test_unacknowledged_alarm_is_repeated_unchanged);
  RUN_TEST(test_invalid_current_zero_is_measured_again_only_when_the_fan_stops);
  RUN_TEST(test_valid_current_zero_never_changes);
  RUN_TEST(test_small_negative_current_is_zero_and_large_one_is_a_fault);
  RUN_TEST(test_loose_current_wire_is_a_fault_and_not_an_alarm);
  RUN_TEST(test_current_wire_loosened_in_the_middle_of_a_second_does_not_start_an_alarm);
  RUN_TEST(test_high_current_the_fan_could_draw_is_still_an_alarm);
  return UNITY_END();
}
