#pragma once

#include <stdint.h>

#include "calibration_math.h"

// Kalıcı ayarlar. Arduino'nun Preferences kütüphanesiyle NVS'ye (flash bellekte ayar alanı) yazılır.
// Ad alanı "iot26". Anahtarlar:
// - cal_v1: kalibrasyon (CalibrationSet, ikili veri olarak; magic, sürüm ve CRC ile).
// - temp_thr: sıcaklık eşiği (°C).
// - pwm: son verilen fan gücü (yüzde).
// - broker_ip: son başarılı MQTT bağlantısının kurulduğu adres.
// Yazma yalnızca değer değişince yapılır; bu ayarlar seyrek değiştiği için flash ömrü sorun değildir.
// Ana döngü ve sunucu bulma görevi kullanır; işlevler bir kilitle korunur.

// NVS ad alanını açar. Açılamazsa false döner; bu durumda okumalar varsayılan değeri döndürür,
// yazmalar yapılmaz.
bool settingsBegin();

// Geçerli bir kalibrasyon kayıtlıysa calibration'a yazar ve true döner. Magic, sürüm ya da CRC
// tutmazsa kayıt yok sayılır.
bool settingsLoadCalibration(CalibrationSet& calibration);
void settingsSaveCalibration(const CalibrationSet& calibration);

// Kayıtlı değer yoksa defaultValue döner.
float settingsLoadTemperatureThreshold(float defaultValue);
void settingsSaveTemperatureThreshold(float thresholdC);

uint8_t settingsLoadPwm(uint8_t defaultValue);
void settingsSavePwm(uint8_t pwmPercent);

// Kayıtlı adres yoksa 0 döner.
uint32_t settingsLoadBrokerAddress();
void settingsSaveBrokerAddress(uint32_t address);
