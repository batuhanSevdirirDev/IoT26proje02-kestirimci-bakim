#include "command_rules.h"

#include <ArduinoJson.h>
#include <string.h>

namespace {

constexpr char COMMAND_NAME_CALIBRATE[] = "calibrate";
constexpr char COMMAND_NAME_SET_THRESHOLD[] = "set_threshold";
constexpr char COMMAND_NAME_SET_PWM[] = "set_pwm";
constexpr char FIELD_ID[] = "id";
constexpr char FIELD_COMMAND[] = "cmd";
constexpr char FIELD_PARAMS[] = "params";
constexpr char PARAM_TEMPERATURE[] = "temp";
constexpr char PARAM_PWM[] = "pwm";

// Metni en fazla COMMAND_ID_MAXIMUM_LENGTH karakter olarak kopyalar ve sonuna '\0' koyar.
void copyId(char* destination, const char* source) {
  strncpy(destination, source, COMMAND_ID_MAXIMUM_LENGTH);
  destination[COMMAND_ID_MAXIMUM_LENGTH] = '\0';
}

// params nesnesinde yalnızca key adlı tek bir parametre varsa true döner.
// Parametrenin değeri bu işlevde denetlenmez; değeri null olsa da parametre var sayılır.
bool hasOnlyParam(JsonObjectConst params, const char* key) {
  if (params.size() != 1) return false;
  for (JsonPairConst pair : params) {
    if (strcmp(pair.key().c_str(), key) == 0) return true;
  }
  return false;
}

bool reject(CommandRejectReason& reason, CommandRejectReason value) {
  reason = value;
  return false;
}

}  // namespace

bool parseCommand(const char* json, size_t length, Command& command, CommandRejectReason& reason) {
  command = Command{};
  reason = CommandRejectReason::None;

  // const char* verildiği için kütüphane metinleri kendi belleğine kopyalar; gelen dizi değişmez.
  JsonDocument document;
  DeserializationError error = deserializeJson(document, json, length);
  if (error) return reject(reason, CommandRejectReason::InvalidJson);
  if (!document.is<JsonObjectConst>()) return reject(reason, CommandRejectReason::NotAnObject);
  JsonObjectConst root = document.as<JsonObjectConst>();

  JsonVariantConst idValue = root[FIELD_ID];
  if (idValue.is<const char*>()) copyId(command.id, idValue.as<const char*>());

  JsonVariantConst nameValue = root[FIELD_COMMAND];
  if (!nameValue.is<const char*>()) return reject(reason, CommandRejectReason::MissingCommandName);
  const char* name = nameValue.as<const char*>();

  // params alanı hiç yoksa ya da null ise parametre verilmemiş sayılır.
  JsonVariantConst paramsValue = root[FIELD_PARAMS];
  if (!paramsValue.isNull() && !paramsValue.is<JsonObjectConst>()) {
    return reject(reason, CommandRejectReason::ParamsNotAnObject);
  }
  JsonObjectConst params = paramsValue.as<JsonObjectConst>();
  size_t paramCount = paramsValue.isNull() ? 0 : params.size();

  if (strcmp(name, COMMAND_NAME_CALIBRATE) == 0) {
    if (paramCount > 0) return reject(reason, CommandRejectReason::CalibrateTakesNoParams);
    command.type = CommandType::Calibrate;
    return true;
  }

  if (strcmp(name, COMMAND_NAME_SET_THRESHOLD) == 0) {
    if (paramCount == 0 || !hasOnlyParam(params, PARAM_TEMPERATURE)) {
      return reject(reason, CommandRejectReason::WrongParams);
    }
    JsonVariantConst value = params[PARAM_TEMPERATURE];
    // is<double>() tam sayılar için de true döner; "45" gibi tırnaklı bir metin için false döner.
    if (!value.is<double>()) return reject(reason, CommandRejectReason::NotANumber);
    double temperature = value.as<double>();
    if (temperature < COMMAND_TEMPERATURE_THRESHOLD_MINIMUM_C ||
        temperature > COMMAND_TEMPERATURE_THRESHOLD_MAXIMUM_C) {
      return reject(reason, CommandRejectReason::OutOfRange);
    }
    command.type = CommandType::SetThreshold;
    command.temperatureThresholdC = temperature;
    return true;
  }

  if (strcmp(name, COMMAND_NAME_SET_PWM) == 0) {
    if (paramCount == 0 || !hasOnlyParam(params, PARAM_PWM)) {
      return reject(reason, CommandRejectReason::WrongParams);
    }
    JsonVariantConst value = params[PARAM_PWM];
    // Sayı olmayan değer (örneğin "80") ile küsuratlı sayı (örneğin 50.5) ayrı sebeplerle reddedilir.
    if (!value.is<double>()) return reject(reason, CommandRejectReason::NotANumber);
    // is<int>() yalnızca tam sayı olarak yazılmış ve int'e sığan değerlerde true döner.
    if (!value.is<int>()) return reject(reason, CommandRejectReason::NotAnInteger);
    int pwm = value.as<int>();
    if (pwm < COMMAND_PWM_MINIMUM_PERCENT || pwm > COMMAND_PWM_MAXIMUM_PERCENT) {
      return reject(reason, CommandRejectReason::OutOfRange);
    }
    command.type = CommandType::SetPwm;
    command.pwmPercent = static_cast<uint8_t>(pwm);
    return true;
  }

  return reject(reason, CommandRejectReason::UnknownCommand);
}

bool RecentCommandIds::contains(const char* id) const {
  if (id == nullptr || id[0] == '\0') return false;
  for (size_t i = 0; i < count_; i++) {
    if (strncmp(ids_[i], id, COMMAND_ID_MAXIMUM_LENGTH) == 0) return true;
  }
  return false;
}

void RecentCommandIds::remember(const char* id) {
  if (id == nullptr || id[0] == '\0') return;
  // Dizi dolunca en eski kimliğin üzerine yazılır.
  copyId(ids_[next_], id);
  next_ = (next_ + 1) % RECENT_COMMAND_ID_CAPACITY;
  if (count_ < RECENT_COMMAND_ID_CAPACITY) count_++;
}
