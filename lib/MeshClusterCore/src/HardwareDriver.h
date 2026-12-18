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
  static const char* defaultUnitFor(SensorKind kind);

 private:
  void writeControlHardware(const ControlSpec& spec, float normalizedValue);
  static float clampForControl(const ControlSpec& spec, ControlMode mode, float value);

#ifdef ARDUINO
  struct DhtCacheEntry {
    int8_t pin = -1;
    bool is_dht22 = false;
    uint32_t last_read_ms = 0;
    float temp_c = 0.0f;
    float hum_pct = 0.0f;
    bool valid = false;
  };

  struct BmpCacheEntry {
    uint8_t addr = 0;
    int8_t sda = -1;
    int8_t scl = -1;
    bool initialized = false;
    bool is_bme280 = false;
    uint32_t last_read_ms = 0;
    float temp_c = 0.0f;
    float press_hpa = 0.0f;
    float hum_pct = 0.0f;
    bool valid = false;
    uint16_t dig_T1 = 0;
    int16_t dig_T2 = 0, dig_T3 = 0;
    uint16_t dig_P1 = 0;
    int16_t dig_P2 = 0, dig_P3 = 0, dig_P4 = 0, dig_P5 = 0, dig_P6 = 0, dig_P7 = 0, dig_P8 = 0, dig_P9 = 0;
    uint8_t dig_H1 = 0, dig_H3 = 0;
    int16_t dig_H2 = 0, dig_H4 = 0, dig_H5 = 0;
    int8_t dig_H6 = 0;
  };

  bool readDhtCached(int8_t pin, bool isDht22, float* outTemp, float* outHum) const;
  bool readBmpCached(int8_t sda, int8_t scl, uint8_t addrParam, float* outTemp, float* outPress, float* outHum) const;
  bool readUltrasonicCm(int8_t trigPin, int8_t echoPin, float* outCm) const;

  mutable DhtCacheEntry dhtCache_[4];
  mutable BmpCacheEntry bmpCache_[2];
#endif

  const NodeConfig* cfg_ = nullptr;
  IGpioBackend* gpio_ = nullptr;
  bool ready_ = false;
  ConfigValidationResult validation_;
  float simulatedValues_[kMaxSensorsPerNode] = {0.0f};
  uint32_t ledLastToggleMs_ = 0;
  bool ledState_ = false;
};

}  // namespace meshcore
