#pragma once

#include <cstdint>
#include "NodeConfig.h"

namespace meshcore {

enum class ConfigError : uint8_t {
  Ok = 0,
  MissingIdentity = 1,
  InvalidWifiChannel = 2,
  InvalidApPassword = 3,
  TooManySensors = 4,
  TooManyControls = 5,
  InvalidKey = 6,
  DuplicateKey = 7,
  ForbiddenPin = 8,
  InputOnlyPinForOutput = 9,
  DuplicatePin = 10,
  InvalidValueRange = 11,
  InvalidPwmConfig = 12,
  InvalidLoRaConfig = 13,
};

struct ConfigValidationResult {
  bool valid = false;
  ConfigError error = ConfigError::Ok;
  int8_t offending_pin = -1;
  const char* offending_key = nullptr;
};

class ConfigValidator {
 public:
  static bool isValidInputPin(int8_t pin);
  static bool isValidOutputPin(int8_t pin);
  static ConfigValidationResult validate(const NodeConfig& cfg);
};

}  // namespace meshcore
