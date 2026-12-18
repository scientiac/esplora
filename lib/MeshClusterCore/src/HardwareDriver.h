#pragma once

#include <cstdint>
#include "ConfigValidator.h"
#include "NodeConfig.h"

namespace meshcore {

class IGpioBackend {
 public:
  virtual ~IGpioBackend() = default;
  virtual void setPinInput(int8_t pin, bool pullup) = 0;
  virtual void setPinOutput(int8_t pin) = 0;
  virtual void writeDigital(int8_t pin, bool high) = 0;
  virtual int readDigital(int8_t pin) = 0;
  virtual uint16_t readAnalog(int8_t pin) = 0;
  virtual void setupPwm(int8_t pin, uint8_t channel, uint32_t freqHz) = 0;
  virtual void writePwm(int8_t pin, uint8_t channel, uint8_t duty) = 0;
};

#ifdef ARDUINO
class Esp32GpioBackend : public IGpioBackend {
 public:
  void setPinInput(int8_t pin, bool pullup) override;
  void setPinOutput(int8_t pin) override;
  void writeDigital(int8_t pin, bool high) override;
  int readDigital(int8_t pin) override;
  uint16_t readAnalog(int8_t pin) override;
  void setupPwm(int8_t pin, uint8_t channel, uint32_t freqHz) override;
  void writePwm(int8_t pin, uint8_t channel, uint8_t duty) override;
};
#endif

class HardwareDriver {
 public:
  bool begin(const NodeConfig& cfg, IGpioBackend& gpio, ConfigValidationResult* outRes = nullptr);

  bool isReady() const { return ready_; }
  const ConfigValidationResult& validation() const { return validation_; }

  bool applyControl(const char* key, ControlMode mode, float value, float* outAppliedValue = nullptr);
  bool readSensor(const char* key, float* outValue) const;
  void setSimulatedSensor(const char* key, float value);

  // Non-blocking status LED helper (no delay())
  void updateStatusLed(uint32_t nowMs, bool fault, uint8_t connectedPeers);

  const ControlSpec* findControl(const char* key) const;
  const SensorSpec* findSensor(const char* key) const;

 private:
  void writeControlHardware(const ControlSpec& spec, float normalizedValue);
  static float clampForControl(const ControlSpec& spec, ControlMode mode, float value);

  const NodeConfig* cfg_ = nullptr;
  IGpioBackend* gpio_ = nullptr;
  bool ready_ = false;
  ConfigValidationResult validation_;
  float simulatedValues_[kMaxSensorsPerNode] = {0.0f};
  uint32_t ledLastToggleMs_ = 0;
  bool ledState_ = false;
};

}  // namespace meshcore
