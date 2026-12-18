#include "HardwareDriver.h"

#include <cmath>

#ifdef ARDUINO
#include <Arduino.h>
#endif

namespace meshcore {

#ifdef ARDUINO
void Esp32GpioBackend::setPinInput(int8_t pin, bool pullup) {
  pinMode(static_cast<uint8_t>(pin), pullup ? INPUT_PULLUP : INPUT);
}

void Esp32GpioBackend::setPinOutput(int8_t pin) {
  pinMode(static_cast<uint8_t>(pin), OUTPUT);
}

void Esp32GpioBackend::writeDigital(int8_t pin, bool high) {
  digitalWrite(static_cast<uint8_t>(pin), high ? HIGH : LOW);
}

int Esp32GpioBackend::readDigital(int8_t pin) {
  return digitalRead(static_cast<uint8_t>(pin));
}

uint16_t Esp32GpioBackend::readAnalog(int8_t pin) {
  return static_cast<uint16_t>(analogRead(static_cast<uint8_t>(pin)));
}

void Esp32GpioBackend::setupPwm(int8_t pin, uint8_t channel, uint32_t freqHz) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  ledcAttachChannel(static_cast<uint8_t>(pin), freqHz, 8, channel);
#else
  ledcSetup(channel, freqHz, 8);
  ledcAttachPin(static_cast<uint8_t>(pin), channel);
#endif
}

void Esp32GpioBackend::writePwm(int8_t pin, uint8_t channel, uint8_t duty) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  (void)channel;
  ledcWrite(static_cast<uint8_t>(pin), duty);
#else
  (void)pin;
  ledcWrite(channel, duty);
#endif
}
#endif

bool HardwareDriver::begin(const NodeConfig& cfg,
                           IGpioBackend& gpio,
                           ConfigValidationResult* outRes) {
  ready_ = false;
  cfg_ = &cfg;
  gpio_ = &gpio;
  validation_ = ConfigValidator::validate(cfg);
  if (outRes) *outRes = validation_;
  if (!validation_.valid) {
    return false;
  }

  if (cfg.status_led_pin >= 0) {
    gpio_->setPinOutput(cfg.status_led_pin);
    gpio_->writeDigital(cfg.status_led_pin, cfg.status_led_active_low);
  }

  for (size_t i = 0; i < cfg.sensor_count; ++i) {
    const SensorSpec& s = cfg.sensors[i];
    simulatedValues_[i] = 0.0f;
    if (s.kind != SensorKind::Simulated) {
      gpio_->setPinInput(s.pin, s.pullup);
    }
  }

  for (size_t i = 0; i < cfg.control_count; ++i) {
    const ControlSpec& c = cfg.controls[i];
    if (c.capability == ControlMode::Range) {
      gpio_->setupPwm(c.pin, c.pwm_channel, c.pwm_freq_hz);
    } else {
      gpio_->setPinOutput(c.pin);
    }
    writeControlHardware(c, c.safe_boot_value);
  }

  ready_ = true;
  return true;
}

const ControlSpec* HardwareDriver::findControl(const char* key) const {
  if (!cfg_ || !key) return nullptr;
  for (size_t i = 0; i < cfg_->control_count; ++i) {
    if (strEqual(cfg_->controls[i].key, key)) {
      return &cfg_->controls[i];
    }
  }
  return nullptr;
}

const SensorSpec* HardwareDriver::findSensor(const char* key) const {
  if (!cfg_ || !key) return nullptr;
  for (size_t i = 0; i < cfg_->sensor_count; ++i) {
    if (strEqual(cfg_->sensors[i].key, key)) {
      return &cfg_->sensors[i];
    }
  }
  return nullptr;
}

float HardwareDriver::clampForControl(const ControlSpec& spec,
                                      ControlMode mode,
                                      float value) {
  if (!std::isfinite(value)) return spec.safe_boot_value;

  if (spec.capability == ControlMode::Binary) {
    return (value >= 0.5f) ? 1.0f : 0.0f;
  }

  // Range-capable actuator (accepts 0..100% or Binary 0/1 -> 0%/100%)
  if (mode == ControlMode::Binary) {
    return (value >= 0.5f) ? 100.0f : 0.0f;
  }
  if (value < 0.0f) return 0.0f;
  if (value > 100.0f) return 100.0f;
  return value;
}

void HardwareDriver::writeControlHardware(const ControlSpec& spec, float normalizedValue) {
  if (!gpio_) return;

  if (spec.capability == ControlMode::Binary) {
    const bool on = (normalizedValue >= 0.5f);
    const bool pinHigh = spec.active_low ? !on : on;
    gpio_->writeDigital(spec.pin, pinHigh);
    return;
  }

  float pct = normalizedValue;
  if (pct < 0.0f) pct = 0.0f;
  if (pct > 100.0f) pct = 100.0f;

  const float span = static_cast<float>(spec.max_duty - spec.min_duty);
  uint8_t duty = static_cast<uint8_t>(std::lround(spec.min_duty + (pct / 100.0f) * span));
  if (spec.active_low) {
    duty = static_cast<uint8_t>(255 - duty);
  }
  gpio_->writePwm(spec.pin, spec.pwm_channel, duty);
}

bool HardwareDriver::applyControl(const char* key,
                                  ControlMode mode,
                                  float value,
                                  float* outAppliedValue) {
  if (!ready_) return false;
  const ControlSpec* spec = findControl(key);
  if (!spec) return false;

  const float clamped = clampForControl(*spec, mode, value);
  writeControlHardware(*spec, clamped);
  if (outAppliedValue) *outAppliedValue = clamped;
  return true;
}

bool HardwareDriver::readSensor(const char* key, float* outValue) const {
  if (!ready_ || !outValue) return false;
  for (size_t i = 0; i < cfg_->sensor_count; ++i) {
    const SensorSpec& s = cfg_->sensors[i];
    if (!strEqual(s.key, key)) continue;

    float raw = 0.0f;
    switch (s.kind) {
      case SensorKind::DigitalInput:
        raw = static_cast<float>(gpio_->readDigital(s.pin));
        break;
      case SensorKind::AnalogRaw:
        raw = static_cast<float>(gpio_->readAnalog(s.pin));
        break;
      case SensorKind::AnalogPercent:
        raw = (static_cast<float>(gpio_->readAnalog(s.pin)) / 4095.0f) * 100.0f;
        break;
      case SensorKind::Simulated:
        raw = simulatedValues_[i];
        break;
    }
    *outValue = raw * s.scale + s.offset;
    return true;
  }
  return false;
}

void HardwareDriver::setSimulatedSensor(const char* key, float value) {
  if (!cfg_ || !key) return;
  for (size_t i = 0; i < cfg_->sensor_count; ++i) {
    if (strEqual(cfg_->sensors[i].key, key)) {
      simulatedValues_[i] = value;
      return;
    }
  }
}

void HardwareDriver::updateStatusLed(uint32_t nowMs, bool fault, uint8_t connectedPeers) {
  if (!ready_ || !gpio_ || cfg_->status_led_pin < 0) return;

  const uint32_t intervalMs = fault ? 150UL : (connectedPeers > 0 ? 1500UL : 500UL);
  if ((nowMs - ledLastToggleMs_) >= intervalMs) {
    ledLastToggleMs_ = nowMs;
    ledState_ = !ledState_;
    const bool pinHigh = cfg_->status_led_active_low ? !ledState_ : ledState_;
    gpio_->writeDigital(cfg_->status_led_pin, pinHigh);
  }
}

}  // namespace meshcore
