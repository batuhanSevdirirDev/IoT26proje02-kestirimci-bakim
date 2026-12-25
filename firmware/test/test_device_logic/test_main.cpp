// lib/device_logic için bilgisayarda çalışan birim testleri.
// Çalıştırma: pio test -e native
// Komut kuralları ve cihaz kimliği testlerindeki örnekler sunucunun kendi testleriyle
// (ApiTests ve TopicTests) aynıdır; böylece cihaz ile sunucu aynı girdiye aynı kararı verir.

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>

#include "calibration_math.h"
#include "command_rules.h"
#include "device_id.h"
#include "device_state.h"
#include "http_date.h"
#include "mock_models.h"
#include "pt100_math.h"
#include "ring_buffer.h"
#include "threshold_detector.h"

void setUp() {}
void tearDown() {}

// ---------------------------------------------------------------------------------------------
// Eşik dedektörü
// ---------------------------------------------------------------------------------------------

void test_detector_two_exceedances_do_not_start_alarm() {
  ThresholdDetector detector;
  TEST_ASSERT_EQUAL(DetectorEvent::None, detector.update(11, 10));
  TEST_ASSERT_EQUAL(DetectorEvent::None, detector.update(11, 10));
  TEST_ASSERT_FALSE(detector.isAlarmActive());
  TEST_ASSERT_TRUE(detector.isLastSampleAbove());
}

void test_detector_three_exceedances_start_alarm() {
  ThresholdDetector detector;
  detector.update(11, 10);
  detector.update(11, 10);
  TEST_ASSERT_EQUAL(DetectorEvent::Start, detector.update(11, 10));
  TEST_ASSERT_TRUE(detector.isAlarmActive());
  // Alarm sürerken yeni aşım yeni bir başlangıç üretmez.
  TEST_ASSERT_EQUAL(DetectorEvent::None, detector.update(11, 10));
}

void test_detector_value_equal_to_threshold_is_not_exceedance() {
  ThresholdDetector detector;
  for (int i = 0; i < 5; i++) TEST_ASSERT_EQUAL(DetectorEvent::None, detector.update(10, 10));
  TEST_ASSERT_FALSE(detector.isAlarmActive());
  TEST_ASSERT_FALSE(detector.isLastSampleAbove());
}

void test_detector_single_normal_sample_resets_counter() {
  ThresholdDetector detector;
  detector.update(11, 10);
  detector.update(11, 10);
  detector.update(9, 10);
  detector.update(11, 10);
  TEST_ASSERT_EQUAL(DetectorEvent::None, detector.update(11, 10));
  TEST_ASSERT_FALSE(detector.isAlarmActive());
}

void test_detector_three_normal_samples_end_alarm() {
  ThresholdDetector detector;
  for (int i = 0; i < 3; i++) detector.update(11, 10);
  TEST_ASSERT_EQUAL(DetectorEvent::None, detector.update(9, 10));
  // Değer eşiğin altında ama alarm sürüyor; bitmesi için art arda 3 normal ölçüm gerekir.
  TEST_ASSERT_TRUE(detector.isAlarmActive());
  TEST_ASSERT_EQUAL(DetectorEvent::None, detector.update(9, 10));
  TEST_ASSERT_EQUAL(DetectorEvent::End, detector.update(9, 10));
  TEST_ASSERT_FALSE(detector.isAlarmActive());
}

void test_detector_reset_clears_state() {
  ThresholdDetector detector;
  for (int i = 0; i < 3; i++) detector.update(11, 10);
  detector.reset();
  TEST_ASSERT_FALSE(detector.isAlarmActive());
  TEST_ASSERT_FALSE(detector.isLastSampleAbove());
  TEST_ASSERT_EQUAL(DetectorEvent::None, detector.update(11, 10));
  TEST_ASSERT_EQUAL(DetectorEvent::None, detector.update(11, 10));
  TEST_ASSERT_EQUAL(DetectorEvent::Start, detector.update(11, 10));
}

// ---------------------------------------------------------------------------------------------
// Kalibrasyon hesabı
// ---------------------------------------------------------------------------------------------

void test_calibration_population_standard_deviation() {
  // 1..10: ortalama 5,5; farkların karesinin ortalaması 8,25; standart sapma karekök(8,25).
  double values[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
  double mean = 0;
  double standardDeviation = 0;
  meanAndStandardDeviation(values, 10, mean, standardDeviation);
  TEST_ASSERT_DOUBLE_WITHIN(1e-12, 5.5, mean);
  TEST_ASSERT_DOUBLE_WITHIN(1e-12, sqrt(8.25), standardDeviation);
}

void test_calibration_threshold_and_rounding() {
  double values[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
  CalibrationRounding rounding = {4, 4, 4};
  ChannelCalibration result = calibrateChannel(values, 10, 3.0, {0.0, 0.0}, rounding);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 5.5, result.mean);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 2.8723, result.standardDeviation);
  // 5,5 + 3 × 2,8722813... = 14,1168441... ve 4 ondalığa yuvarlanınca 14,1168.
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 14.1168, result.threshold);
}

void test_calibration_minimum_margin() {
  double values[] = {2, 2, 2, 2, 2, 2, 2, 2, 2, 2};
  CalibrationRounding rounding = {4, 4, 4};
  ChannelCalibration withoutMargin = calibrateChannel(values, 10, 3.0, {0.0, 0.0}, rounding);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 2.0, withoutMargin.threshold);
  ChannelCalibration withMargin = calibrateChannel(values, 10, 3.0, {0.5, 0.0}, rounding);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 2.5, withMargin.threshold);
}

void test_calibration_minimum_margin_ratio() {
  CalibrationRounding rounding = {4, 4, 4};
  // Sapma yok: eşiği %10 pay belirler.
  double steady[] = {2, 2, 2, 2, 2, 2, 2, 2, 2, 2};
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 2.2, calibrateChannel(steady, 10, 3.0, {0.0, 0.10}, rounding).threshold);
  // İki pay birden verilirse büyük olan geçerlidir.
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 2.5, calibrateChannel(steady, 10, 3.0, {0.5, 0.10}, rounding).threshold);
  // 3σ paydan büyükse eşiği 3σ belirler ve pay sonucu değiştirmez.
  double spread[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 14.1168, calibrateChannel(spread, 10, 3.0, {0.0, 0.10}, rounding).threshold);
}

void test_calibration_empty_input_gives_zero() {
  double mean = 1;
  double standardDeviation = 1;
  meanAndStandardDeviation(nullptr, 0, mean, standardDeviation);
  TEST_ASSERT_EQUAL_DOUBLE(0.0, mean);
  TEST_ASSERT_EQUAL_DOUBLE(0.0, standardDeviation);
}

// ---------------------------------------------------------------------------------------------
// Cihaz durumu
// ---------------------------------------------------------------------------------------------

void test_device_state_priority_order() {
  TEST_ASSERT_EQUAL(DeviceState::Calibrating, determineDeviceState(true, true, true));
  TEST_ASSERT_EQUAL(DeviceState::Alarm, determineDeviceState(false, true, true));
  TEST_ASSERT_EQUAL(DeviceState::Warning, determineDeviceState(false, false, true));
  TEST_ASSERT_EQUAL(DeviceState::Normal, determineDeviceState(false, false, false));
  TEST_ASSERT_EQUAL_STRING("calibrating", deviceStateWireName(DeviceState::Calibrating));
  TEST_ASSERT_EQUAL_STRING("alarm", deviceStateWireName(DeviceState::Alarm));
  TEST_ASSERT_EQUAL_STRING("temperature", sensorChannelWireName(SensorChannel::Temperature));
}

// ---------------------------------------------------------------------------------------------
// Komut kuralları (sunucudaki ApiTests ile aynı örnekler)
// ---------------------------------------------------------------------------------------------

bool parse(const char* json, Command& command, CommandRejectReason& reason) {
  return parseCommand(json, strlen(json), command, reason);
}

void test_commands_valid() {
  Command command;
  CommandRejectReason reason;

  TEST_ASSERT_TRUE(parse("{\"cmd\":\"calibrate\"}", command, reason));
  TEST_ASSERT_EQUAL(CommandType::Calibrate, command.type);

  TEST_ASSERT_TRUE(parse("{\"cmd\":\"set_pwm\",\"params\":{\"pwm\":80}}", command, reason));
  TEST_ASSERT_EQUAL(CommandType::SetPwm, command.type);
  TEST_ASSERT_EQUAL_UINT8(80, command.pwmPercent);

  TEST_ASSERT_TRUE(parse("{\"cmd\":\"set_threshold\",\"params\":{\"temp\":45.5}}", command, reason));
  TEST_ASSERT_EQUAL(CommandType::SetThreshold, command.type);
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 45.5, command.temperatureThresholdC);
}

void test_commands_id_is_read() {
  Command command;
  CommandRejectReason reason;
  TEST_ASSERT_TRUE(parse("{\"id\":\"c-8f2a01bc\",\"cmd\":\"set_pwm\",\"params\":{\"pwm\":0}}", command, reason));
  TEST_ASSERT_EQUAL_STRING("c-8f2a01bc", command.id);
  TEST_ASSERT_EQUAL_UINT8(0, command.pwmPercent);
}

void expectRejected(const char* json, CommandRejectReason expected) {
  Command command;
  CommandRejectReason reason = CommandRejectReason::None;
  TEST_ASSERT_FALSE_MESSAGE(parse(json, command, reason), json);
  TEST_ASSERT_EQUAL_MESSAGE(static_cast<int>(expected), static_cast<int>(reason), json);
}

void test_commands_invalid() {
  expectRejected("{\"cmd\":\"reboot\"}", CommandRejectReason::UnknownCommand);
  expectRejected("{}", CommandRejectReason::MissingCommandName);
  expectRejected("{\"cmd\":\"calibrate\",\"params\":{\"x\":1}}", CommandRejectReason::CalibrateTakesNoParams);
  expectRejected("{\"cmd\":\"set_pwm\"}", CommandRejectReason::WrongParams);
  expectRejected("{\"cmd\":\"set_pwm\",\"params\":{\"pwm\":101}}", CommandRejectReason::OutOfRange);
  expectRejected("{\"cmd\":\"set_pwm\",\"params\":{\"pwm\":-1}}", CommandRejectReason::OutOfRange);
  expectRejected("{\"cmd\":\"set_pwm\",\"params\":{\"pwm\":50.5}}", CommandRejectReason::NotAnInteger);
  expectRejected("{\"cmd\":\"set_pwm\",\"params\":{\"pwm\":\"80\"}}", CommandRejectReason::NotANumber);
  expectRejected("{\"cmd\":\"set_threshold\",\"params\":{\"temp\":19.9}}", CommandRejectReason::OutOfRange);
  expectRejected("{\"cmd\":\"set_threshold\",\"params\":{\"temp\":100.1}}", CommandRejectReason::OutOfRange);
  expectRejected("{\"cmd\":\"set_threshold\",\"params\":{\"temp\":\"45\"}}", CommandRejectReason::NotANumber);
  expectRejected("{\"cmd\":\"set_threshold\",\"params\":{\"temp\":45,\"pwm\":3}}", CommandRejectReason::WrongParams);
  // Sunucu testlerinde olmayan ek durumlar.
  expectRejected("{bozuk", CommandRejectReason::InvalidJson);
  expectRejected("[1,2]", CommandRejectReason::NotAnObject);
  expectRejected("{\"cmd\":\"set_pwm\",\"params\":5}", CommandRejectReason::ParamsNotAnObject);
}

void test_recent_command_ids() {
  RecentCommandIds recent;
  TEST_ASSERT_FALSE(recent.contains("c-1"));
  recent.remember("c-1");
  TEST_ASSERT_TRUE(recent.contains("c-1"));
  // Kimliği olmayan komutlar hatırlanmaz.
  recent.remember("");
  TEST_ASSERT_FALSE(recent.contains(""));
  // Kapasite dolunca en eski kimlik unutulur.
  char id[8];
  for (int i = 2; i <= 9; i++) {
    snprintf(id, sizeof(id), "c-%d", i);
    recent.remember(id);
  }
  TEST_ASSERT_FALSE(recent.contains("c-1"));
  TEST_ASSERT_TRUE(recent.contains("c-9"));
}

// ---------------------------------------------------------------------------------------------
// Cihaz kimliği (sunucudaki TopicTests ile aynı örnekler)
// ---------------------------------------------------------------------------------------------

void test_device_id() {
  TEST_ASSERT_TRUE(isValidDeviceId("esp32-01"));
  TEST_ASSERT_TRUE(isValidDeviceId("abc"));
  TEST_ASSERT_TRUE(isValidDeviceId("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));  // 32 karakter
  TEST_ASSERT_FALSE(isValidDeviceId("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));  // 33 karakter
  TEST_ASSERT_FALSE(isValidDeviceId("ESP32-01"));
  TEST_ASSERT_FALSE(isValidDeviceId("ab"));
  TEST_ASSERT_FALSE(isValidDeviceId("esp_32"));
  TEST_ASSERT_FALSE(isValidDeviceId("_server"));
  TEST_ASSERT_FALSE(isValidDeviceId("+"));
  TEST_ASSERT_FALSE(isValidDeviceId("esp32-01\n"));
  TEST_ASSERT_FALSE(isValidDeviceId(""));
  TEST_ASSERT_FALSE(isValidDeviceId(nullptr));
}

// ---------------------------------------------------------------------------------------------
// Sahte modeller
// ---------------------------------------------------------------------------------------------

void test_mock_values_in_expected_range() {
  MockRandom random(12345);
  for (int i = 0; i < 1000; i++) {
    double vibration = mockVibrationRmsG(MockScenario::Normal, i, random);
    double current = mockCurrentMa(MockScenario::Normal, i, 60, random);
    double temperature = mockTemperatureC(MockScenario::Normal, i, random);
    // Ortalamadan 6 standart sapmadan fazla uzaklaşan değer bu kadar örnekte beklenmez.
    TEST_ASSERT_TRUE(vibration >= 0.0 && vibration <= 0.035 + 6 * 0.004);
    TEST_ASSERT_TRUE(current >= 180.0 - 6 * 3.0 && current <= 180.0 + 6 * 3.0);
    TEST_ASSERT_TRUE(temperature >= 27.0 && temperature <= 36.0);
  }
}

void test_mock_same_seed_gives_same_sequence() {
  MockRandom first(42);
  MockRandom second(42);
  for (int i = 0; i < 10; i++) {
    // Değerler önce değişkene alınır: Unity'nin karşılaştırma makrosu beklenen değeri iki kez
    // değerlendirir; üreteç doğrudan makroya verilirse bir doğrulamada iki kez çağrılır.
    double fromFirst = first.nextGaussian();
    double fromSecond = second.nextGaussian();
    TEST_ASSERT_EQUAL_DOUBLE(fromFirst, fromSecond);
  }
}

void test_mock_imbalance_multiplier() {
  TEST_ASSERT_EQUAL_DOUBLE(1.0, mockVibrationMultiplier(MockScenario::Imbalance, 29.9));
  TEST_ASSERT_EQUAL_DOUBLE(4.0, mockVibrationMultiplier(MockScenario::Imbalance, 30.0));
  TEST_ASSERT_EQUAL_DOUBLE(4.0, mockVibrationMultiplier(MockScenario::Imbalance, 59.9));
  TEST_ASSERT_EQUAL_DOUBLE(1.0, mockVibrationMultiplier(MockScenario::Imbalance, 60.0));
  TEST_ASSERT_EQUAL_DOUBLE(1.0, mockVibrationMultiplier(MockScenario::Normal, 45.0));
}

void test_mock_overload_rises() {
  TEST_ASSERT_EQUAL_DOUBLE(0.0, mockExtraCurrentMa(MockScenario::Overload, 29.0));
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 2.0, mockExtraCurrentMa(MockScenario::Overload, 31.0));
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 20.0, mockExtraCurrentMa(MockScenario::Overload, 40.0));
  // En fazla 200 mA.
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 200.0, mockExtraCurrentMa(MockScenario::Overload, 1000.0));
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 3.0, mockExtraTemperatureC(MockScenario::Overload, 40.0));
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 45.0, mockExtraTemperatureC(MockScenario::Overload, 1000.0));
}

void test_mock_current_follows_pwm() {
  // Gürültü üretecin ilk değerine bağlıdır; aynı tohumla iki üreteç aynı gürültüyü verir.
  MockRandom atSixty(7);
  MockRandom atEighty(7);
  double sixty = mockCurrentMa(MockScenario::Normal, 0, 60, atSixty);
  double eighty = mockCurrentMa(MockScenario::Normal, 0, 80, atEighty);
  // PWM 80'de ortalama 180 × 80 / 60 = 240 mA, yani PWM 60'a göre 60 mA fazla.
  TEST_ASSERT_DOUBLE_WITHIN(1e-9, 60.0, eighty - sixty);
}

void test_mock_sensor_fault_window() {
  TEST_ASSERT_FALSE(mockTemperatureFaultActive(MockScenario::SensorFault, 29.9));
  TEST_ASSERT_TRUE(mockTemperatureFaultActive(MockScenario::SensorFault, 30.0));
  TEST_ASSERT_FALSE(mockTemperatureFaultActive(MockScenario::SensorFault, 45.0));
  TEST_ASSERT_FALSE(mockTemperatureFaultActive(MockScenario::Normal, 35.0));
}

// ---------------------------------------------------------------------------------------------
// HTTP Date ayrıştırıcısı
// ---------------------------------------------------------------------------------------------

void test_http_date_valid() {
  int64_t seconds = 0;
  TEST_ASSERT_TRUE(parseHttpDate("Sun, 20 Dec 2026 19:06:23 GMT", seconds));
  TEST_ASSERT_EQUAL_INT64(1797793583LL, seconds);
  // Artık yıl.
  TEST_ASSERT_TRUE(parseHttpDate("Tue, 29 Feb 2028 00:00:00 GMT", seconds));
  TEST_ASSERT_EQUAL_INT64(1835395200LL, seconds);
  // Yıl sonu ve yeni yılın ilk saniyesi.
  TEST_ASSERT_TRUE(parseHttpDate("Thu, 31 Dec 2026 23:59:59 GMT", seconds));
  TEST_ASSERT_EQUAL_INT64(1798761599LL, seconds);
  TEST_ASSERT_TRUE(parseHttpDate("Fri, 01 Jan 2027 00:00:00 GMT", seconds));
  TEST_ASSERT_EQUAL_INT64(1798761600LL, seconds);
  TEST_ASSERT_TRUE(parseHttpDate("Thu, 01 Jan 1970 00:00:00 GMT", seconds));
  TEST_ASSERT_EQUAL_INT64(0LL, seconds);
}

void test_http_date_invalid() {
  int64_t seconds = 123;
  TEST_ASSERT_FALSE(parseHttpDate("Sun, 20 Dec 2026 19:06:23", seconds));      // GMT eksik
  TEST_ASSERT_FALSE(parseHttpDate("Sun, 20 Dek 2026 19:06:23 GMT", seconds));  // ay adı yanlış
  TEST_ASSERT_FALSE(parseHttpDate("", seconds));                               // boş metin
  TEST_ASSERT_FALSE(parseHttpDate(nullptr, seconds));
  TEST_ASSERT_FALSE(parseHttpDate("Mon, 30 Feb 2026 00:00:00 GMT", seconds));  // 30 Şubat
  TEST_ASSERT_FALSE(parseHttpDate("Thu, 29 Feb 2026 00:00:00 GMT", seconds));  // artık yıl değil
  TEST_ASSERT_FALSE(parseHttpDate("Sun, 20 Dec 2026 24:00:00 GMT", seconds));  // saat 24
  TEST_ASSERT_FALSE(parseHttpDate("Sun, 20 Dec 2026 19:06:23 GMT x", seconds));  // fazladan karakter
  TEST_ASSERT_FALSE(parseHttpDate("Sun, 1 Dec 2026 19:06:23 GMT", seconds));   // gün tek rakam
  // Başarısız ayrıştırma sonucu değiştirmez.
  TEST_ASSERT_EQUAL_INT64(123LL, seconds);
}

// ---------------------------------------------------------------------------------------------
// Halka dizi
// ---------------------------------------------------------------------------------------------

void test_ring_buffer_order() {
  RingBuffer<int, 3> buffer;
  int value = 0;
  TEST_ASSERT_FALSE(buffer.pop(value));
  TEST_ASSERT_TRUE(buffer.push(1));
  TEST_ASSERT_TRUE(buffer.push(2));
  TEST_ASSERT_EQUAL_UINT32(2, buffer.size());
  TEST_ASSERT_TRUE(buffer.pop(value));
  TEST_ASSERT_EQUAL_INT(1, value);
  TEST_ASSERT_TRUE(buffer.pop(value));
  TEST_ASSERT_EQUAL_INT(2, value);
  TEST_ASSERT_TRUE(buffer.empty());
}

void test_ring_buffer_drops_oldest_when_full() {
  RingBuffer<int, 3> buffer;
  buffer.push(1);
  buffer.push(2);
  buffer.push(3);
  TEST_ASSERT_TRUE(buffer.full());
  TEST_ASSERT_FALSE(buffer.push(4));
  TEST_ASSERT_EQUAL_UINT32(1, buffer.droppedCount());
  TEST_ASSERT_EQUAL_INT(2, buffer.at(0));
  TEST_ASSERT_EQUAL_INT(4, buffer.at(2));
}

void test_ring_buffer_erase_at() {
  RingBuffer<int, 4> buffer;
  for (int i = 1; i <= 4; i++) buffer.push(i);
  TEST_ASSERT_TRUE(buffer.eraseAt(1));
  TEST_ASSERT_EQUAL_UINT32(3, buffer.size());
  TEST_ASSERT_EQUAL_INT(1, buffer.at(0));
  TEST_ASSERT_EQUAL_INT(3, buffer.at(1));
  TEST_ASSERT_EQUAL_INT(4, buffer.at(2));
  TEST_ASSERT_FALSE(buffer.eraseAt(3));
}

// ---- PT100 ----

// Beklenen değerler IEC 60751 direnç tablosundandır.
void test_pt100_reference_points() {
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.0f, pt100OhmsToCelsius(100.0f, 100.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 25.0f, pt100OhmsToCelsius(109.73f, 100.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 100.0f, pt100OhmsToCelsius(138.51f, 100.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.05f, -50.0f, pt100OhmsToCelsius(80.31f, 100.0f));
}

void test_max31865_code_to_ohms() {
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 215.0f, max31865CodeToOhms(16384, 430.0f));
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, max31865CodeToOhms(0, 430.0f));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_detector_two_exceedances_do_not_start_alarm);
  RUN_TEST(test_detector_three_exceedances_start_alarm);
  RUN_TEST(test_detector_value_equal_to_threshold_is_not_exceedance);
  RUN_TEST(test_detector_single_normal_sample_resets_counter);
  RUN_TEST(test_detector_three_normal_samples_end_alarm);
  RUN_TEST(test_detector_reset_clears_state);
  RUN_TEST(test_calibration_population_standard_deviation);
  RUN_TEST(test_calibration_threshold_and_rounding);
  RUN_TEST(test_calibration_minimum_margin);
  RUN_TEST(test_calibration_minimum_margin_ratio);
  RUN_TEST(test_calibration_empty_input_gives_zero);
  RUN_TEST(test_device_state_priority_order);
  RUN_TEST(test_commands_valid);
  RUN_TEST(test_commands_id_is_read);
  RUN_TEST(test_commands_invalid);
  RUN_TEST(test_recent_command_ids);
  RUN_TEST(test_device_id);
  RUN_TEST(test_mock_values_in_expected_range);
  RUN_TEST(test_mock_same_seed_gives_same_sequence);
  RUN_TEST(test_mock_imbalance_multiplier);
  RUN_TEST(test_mock_overload_rises);
  RUN_TEST(test_mock_current_follows_pwm);
  RUN_TEST(test_mock_sensor_fault_window);
  RUN_TEST(test_http_date_valid);
  RUN_TEST(test_http_date_invalid);
  RUN_TEST(test_ring_buffer_order);
  RUN_TEST(test_ring_buffer_drops_oldest_when_full);
  RUN_TEST(test_ring_buffer_erase_at);
  RUN_TEST(test_pt100_reference_points);
  RUN_TEST(test_max31865_code_to_ohms);
  return UNITY_END();
}
