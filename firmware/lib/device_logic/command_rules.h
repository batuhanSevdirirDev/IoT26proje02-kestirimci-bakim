#pragma once

#include <stddef.h>
#include <stdint.h>

// Sunucudan gelen komutların okunması ve denetimi. Kurallar sunucudaki CommandValidator ile aynıdır.
// Sunucu da denetliyor; cihaz yine denetler, çünkü broker'a erişebilen herhangi bir istemci
// cmd konusuna yazabilir.
// - calibrate: parametre almaz.
// - set_threshold: yalnızca "temp" parametresini alır; değer bir sayı olmalı ve 20 ile 100 arasında olmalı.
// - set_pwm: yalnızca "pwm" parametresini alır; değer 0 ile 100 arasında bir tam sayı olmalı.
// Bilinmeyen komut adı, eksik "cmd", fazladan ya da eksik parametre ve bozuk JSON reddedilir.

constexpr double COMMAND_TEMPERATURE_THRESHOLD_MINIMUM_C = 20.0;
constexpr double COMMAND_TEMPERATURE_THRESHOLD_MAXIMUM_C = 100.0;
constexpr int COMMAND_PWM_MINIMUM_PERCENT = 0;
constexpr int COMMAND_PWM_MAXIMUM_PERCENT = 100;
// Komut kimliğinin saklanan en fazla uzunluğu. Sunucunun ürettiği kimlikler 10 karakterdir
// ("c-" ve 8 onaltılık karakter). Daha uzun bir kimliğin yalnızca başı saklanır.
constexpr size_t COMMAND_ID_MAXIMUM_LENGTH = 32;
// Aynı komutun ikinci kez uygulanmaması için hatırlanan son komut kimliği sayısı.
constexpr size_t RECENT_COMMAND_ID_CAPACITY = 8;

enum class CommandType : uint8_t { Calibrate, SetThreshold, SetPwm, Count };

// Komutun reddedilme sebebi. Sıra, cihazın texts.h dosyasındaki metin tablosuyla aynıdır.
enum class CommandRejectReason : uint8_t {
  None,
  // JSON okunamadı.
  InvalidJson,
  // JSON bir nesne değil (örneğin dizi ya da sayı).
  NotAnObject,
  // "cmd" alanı yok ya da metin değil.
  MissingCommandName,
  // "cmd" alanı tanınan üç komuttan biri değil.
  UnknownCommand,
  // "params" alanı var ama nesne değil.
  ParamsNotAnObject,
  // calibrate komutuna parametre verilmiş.
  CalibrateTakesNoParams,
  // Parametre eksik, fazladan parametre var ya da parametrenin adı yanlış.
  WrongParams,
  // Parametre bir sayı değil.
  NotANumber,
  // pwm parametresi bir tam sayı değil.
  NotAnInteger,
  // Parametre izin verilen aralığın dışında.
  OutOfRange,
  Count
};

struct Command {
  CommandType type;
  // Yalnızca set_threshold komutunda dolu.
  double temperatureThresholdC;
  // Yalnızca set_pwm komutunda dolu.
  uint8_t pwmPercent;
  // Komutun kimliği. Komutta "id" yoksa boş metindir.
  char id[COMMAND_ID_MAXIMUM_LENGTH + 1];
};

// JSON metnini okur ve kurallara göre denetler. Komut geçerliyse command doldurulur ve true döner.
// Geçersizse reason'a sebep yazılır ve false döner. command.id, okunabildiyse reddedilen komutta da
// doldurulur; böylece log satırında hangi komutun reddedildiği görünür.
bool parseCommand(const char* json, size_t length, Command& command, CommandRejectReason& reason);

// Son RECENT_COMMAND_ID_CAPACITY komut kimliğini hatırlar. QoS 1 ile gelen bir komut, bağlantı
// sorununda iki kez gelebilir. calibrate iki kez uygulanırsa kalibrasyon baştan başlar; bu yüzden
// aynı kimlikle gelen ikinci komut uygulanmaz. Kimliği olmayan komutlar hatırlanmaz.
class RecentCommandIds {
 public:
  bool contains(const char* id) const;
  void remember(const char* id);

 private:
  char ids_[RECENT_COMMAND_ID_CAPACITY][COMMAND_ID_MAXIMUM_LENGTH + 1] = {};
  size_t next_ = 0;
  size_t count_ = 0;
};
