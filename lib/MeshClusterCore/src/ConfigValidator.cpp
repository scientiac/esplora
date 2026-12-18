#include "ConfigValidator.h"

#include <cmath>
#include <cstring>

namespace meshcore {

namespace {

// Safe ESP32 V1 DevKit output GPIOs (excludes flash 6-11, UART0 1/3, boot 0, MTDI 12, input-only 34-39)
bool isInArray(int8_t val, const int8_t* arr, size_t len) {
  for (size_t i = 0; i < len; ++i) {
    if (arr[i] == val) return true;
  }
  return false;
}

bool validKeyString(const char* s, size_t maxLen) {
  if (!s || s[0] == '\0') return false;
  return std::strlen(s) < maxLen;
}

bool validControlDefault(ControlMode cap, float val) {
  if (!std::isfinite(val)) return false;
  if (cap == ControlMode::Binary) {
    return std::fabs(val - 0.0f) < 1e-4f || std::fabs(val - 1.0f) < 1e-4f;
  }
  return val >= 0.0f && val <= 100.0f;
}

}  // namespace

bool ConfigValidator::isValidOutputPin(int8_t pin) {
  static constexpr int8_t kOutputPins[] = {
      2, 4, 5, 13, 14, 15, 16, 17, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33};
  return isInArray(pin, kOutputPins, sizeof(kOutputPins) / sizeof(kOutputPins[0]));
}

bool ConfigValidator::isValidInputPin(int8_t pin) {
  if (isValidOutputPin(pin)) return true;
  static constexpr int8_t kInputOnlyPins[] = {34, 35, 36, 39};
  return isInArray(pin, kInputOnlyPins, sizeof(kInputOnlyPins) / sizeof(kInputOnlyPins[0]));
}

ConfigValidationResult ConfigValidator::validate(const NodeConfig& cfg) {
  ConfigValidationResult res;

  if (!validKeyString(cfg.node_id, kMaxIdLen) || !validKeyString(cfg.cluster_id, kMaxIdLen)) {
    res.error = ConfigError::MissingIdentity;
    return res;
  }

  if (cfg.wifi_channel < 1 || cfg.wifi_channel > 13) {
    res.error = ConfigError::InvalidWifiChannel;
    return res;
  }

  if (cfg.role == NodeRole::Gateway) {
    if (!cfg.ap_ssid || cfg.ap_ssid[0] == '\0') {
      res.error = ConfigError::MissingIdentity;
      return res;
    }
    const size_t pwLen = cfg.ap_password ? std::strlen(cfg.ap_password) : 0;
    if (pwLen > 0 && pwLen < 8) {
      res.error = ConfigError::InvalidApPassword;
      return res;
    }
  }

  if (cfg.sensor_count > kMaxSensorsPerNode) {
    res.error = ConfigError::TooManySensors;
    return res;
  }
  if (cfg.control_count > kMaxControlsPerNode) {
    res.error = ConfigError::TooManyControls;
    return res;
  }

  int8_t usedPins[40];
  size_t usedPinCount = 0;

  auto claimPin = [&](int8_t pin, bool requireOutput, const char* key) -> bool {
    if (requireOutput) {
      if (!isValidOutputPin(pin)) {
        res.error = (pin >= 34 && pin <= 39) ? ConfigError::InputOnlyPinForOutput
                                             : ConfigError::ForbiddenPin;
        res.offending_pin = pin;
        res.offending_key = key;
        return false;
      }
    } else {
      if (!isValidInputPin(pin)) {
        res.error = ConfigError::ForbiddenPin;
        res.offending_pin = pin;
        res.offending_key = key;
        return false;
      }
    }
    for (size_t i = 0; i < usedPinCount; ++i) {
      if (usedPins[i] == pin) {
        res.error = ConfigError::DuplicatePin;
        res.offending_pin = pin;
        res.offending_key = key;
        return false;
      }
    }
    if (usedPinCount < sizeof(usedPins) / sizeof(usedPins[0])) {
      usedPins[usedPinCount++] = pin;
    }
    return true;
  };

  if (cfg.status_led_pin >= 0) {
    if (!claimPin(cfg.status_led_pin, true, "status_led")) {
      return res;
    }
  }

  for (size_t i = 0; i < cfg.sensor_count; ++i) {
    const SensorSpec& s = cfg.sensors[i];
    if (!validKeyString(s.key, kMaxKeyLen)) {
      res.error = ConfigError::InvalidKey;
      res.offending_key = s.key;
      return res;
    }
    for (size_t j = 0; j < i; ++j) {
      if (strEqual(cfg.sensors[j].key, s.key)) {
        res.error = ConfigError::DuplicateKey;
        res.offending_key = s.key;
        return res;
      }
    }
    if (s.deadband < 0.0f || !std::isfinite(s.deadband) || !std::isfinite(s.scale) ||
        !std::isfinite(s.offset)) {
      res.error = ConfigError::InvalidValueRange;
      res.offending_key = s.key;
      return res;
    }
    if (s.kind != SensorKind::Simulated) {
      if (!claimPin(s.pin, false, s.key)) {
        return res;
      }
    }
  }

  for (size_t i = 0; i < cfg.control_count; ++i) {
    const ControlSpec& c = cfg.controls[i];
    if (!validKeyString(c.key, kMaxKeyLen)) {
      res.error = ConfigError::InvalidKey;
      res.offending_key = c.key;
      return res;
    }
    for (size_t j = 0; j < cfg.sensor_count; ++j) {
      if (strEqual(cfg.sensors[j].key, c.key)) {
        res.error = ConfigError::DuplicateKey;
        res.offending_key = c.key;
        return res;
      }
    }
    for (size_t j = 0; j < i; ++j) {
      if (strEqual(cfg.controls[j].key, c.key)) {
        res.error = ConfigError::DuplicateKey;
        res.offending_key = c.key;
        return res;
      }
    }
    if (c.capability == ControlMode::Timed) {
      res.error = ConfigError::InvalidValueRange;
      res.offending_key = c.key;
      return res;
    }
    if (!validControlDefault(c.capability, c.safe_boot_value) ||
        !validControlDefault(c.capability, c.post_timer_value)) {
      res.error = ConfigError::InvalidValueRange;
      res.offending_key = c.key;
      return res;
    }
    if (c.capability == ControlMode::Range) {
      if (c.pwm_channel > 15 || c.pwm_freq_hz == 0 || c.min_duty > c.max_duty) {
        res.error = ConfigError::InvalidPwmConfig;
        res.offending_key = c.key;
        return res;
      }
      for (size_t j = 0; j < i; ++j) {
        if (cfg.controls[j].capability == ControlMode::Range &&
            cfg.controls[j].pwm_channel == c.pwm_channel) {
          res.error = ConfigError::InvalidPwmConfig;
          res.offending_key = c.key;
          return res;
        }
      }
    }
    if (!claimPin(c.pin, true, c.key)) {
      return res;
    }
  }

  if (cfg.lora.enabled) {
    if (cfg.role != NodeRole::Gateway || cfg.lora.chip == LoRaRadioChip::None ||
        cfg.lora.freq_mhz < 137.0f || cfg.lora.freq_mhz > 1020.0f ||
        cfg.lora.spreading_factor < 6 || cfg.lora.spreading_factor > 12) {
      res.error = ConfigError::InvalidLoRaConfig;
      return res;
    }
    if (!claimPin(cfg.lora.sck, true, "lora_sck") ||
        !claimPin(cfg.lora.miso, false, "lora_miso") ||
        !claimPin(cfg.lora.mosi, true, "lora_mosi") ||
        !claimPin(cfg.lora.ss, true, "lora_ss") ||
        !claimPin(cfg.lora.dio0, false, "lora_dio0") ||
        !claimPin(cfg.lora.rst, true, "lora_rst")) {
      return res;
    }
    if (cfg.lora.chip == LoRaRadioChip::SX1262) {
      if (!claimPin(cfg.lora.busy, false, "lora_busy")) {
        return res;
      }
    }
  }

  res.valid = true;
  res.error = ConfigError::Ok;
  return res;
}

}  // namespace meshcore
