#include <cassert>
#include <cmath>
#include <cstdio>

#include "ConfigValidator.h"
#include "HardwareDriver.h"

using namespace meshcore;

class MockGpioBackend : public IGpioBackend {
 public:
  struct PinState {
    bool is_output = false;
    bool is_input = false;
    bool pullup = false;
    bool digital_val = false;
    uint16_t analog_val = 0;
    bool pwm_setup = false;
    uint8_t pwm_channel = 0;
    uint8_t pwm_duty = 0;
    int write_count = 0;
  };

  PinState pins[40];

  void setPinInput(int8_t pin, bool pullup) override {
    pins[pin].is_input = true;
    pins[pin].pullup = pullup;
  }
  void setPinOutput(int8_t pin) override { pins[pin].is_output = true; }
  void writeDigital(int8_t pin, bool high) override {
    pins[pin].digital_val = high;
    ++pins[pin].write_count;
  }
  int readDigital(int8_t pin) override { return pins[pin].digital_val ? 1 : 0; }
  uint16_t readAnalog(int8_t pin) override { return pins[pin].analog_val; }
  void setupPwm(int8_t pin, uint8_t channel, uint32_t) override {
    pins[pin].pwm_setup = true;
    pins[pin].pwm_channel = channel;
  }
  void writePwm(int8_t pin, uint8_t, uint8_t duty) override {
    pins[pin].pwm_duty = duty;
    ++pins[pin].write_count;
  }
};

static int g_testsRun = 0;
#define RUN_TEST(fn)                                    \
  do {                                                  \
    std::printf("  [RUN ] %s\n", #fn);                  \
    fn();                                               \
    ++g_testsRun;                                       \
    std::printf("  [PASS] %s\n", #fn);                  \
  } while (0)

void test_pin_allow_list_and_conflict_checks() {
  SensorSpec badFlashSensor[] = {{"temp", SensorKind::AnalogRaw, 6, false, 0.5f, 1000, 1.0f, 0.0f}};
  NodeConfig cfg;
  cfg.node_id = "edge1";
  cfg.cluster_id = "cl1";
  cfg.sensors = badFlashSensor;
  cfg.sensor_count = 1;
  ConfigValidationResult res = ConfigValidator::validate(cfg);
  assert(!res.valid);
  assert(res.error == ConfigError::ForbiddenPin);
  assert(res.offending_pin == 6);

  // Input-only GPIO 34 allowed for sensor, forbidden for control output
  SensorSpec validInput34[] = {{"soil", SensorKind::AnalogPercent, 34, false, 1.0f, 1000, 1.0f, 0.0f}};
  ControlSpec badOutput34[] = {{"relay", ControlMode::Binary, 34, false, 0.0f, 0.0f, 0, 5000, 0, 255, 60000}};
  cfg.sensors = validInput34;
  cfg.sensor_count = 1;
  cfg.controls = badOutput34;
  cfg.control_count = 1;
  res = ConfigValidator::validate(cfg);
  assert(!res.valid);
  assert(res.error == ConfigError::InputOnlyPinForOutput);
  assert(res.offending_pin == 34);

  // Duplicate pin conflict across status_led and control
  ControlSpec dupPinCtrl[] = {{"relay", ControlMode::Binary, 2, false, 0.0f, 0.0f, 0, 5000, 0, 255, 60000}};
  cfg.controls = dupPinCtrl;
  cfg.status_led_pin = 2;
  res = ConfigValidator::validate(cfg);
  assert(!res.valid);
  assert(res.error == ConfigError::DuplicatePin);
  assert(res.offending_pin == 2);
}

void test_safe_boot_defaults_and_hardware_isolation() {
  static const SensorSpec sensors[] = {
      {"moisture", SensorKind::AnalogPercent, 34, false, 1.0f, 1000, 1.0f, 0.0f},
      {"door", SensorKind::DigitalInput, 35, false, 0.5f, 500, 1.0f, 0.0f},
  };
  static const ControlSpec controls[] = {
      {"pump", ControlMode::Binary, 25, true /* active_low */, 0.0f /* safe off */, 0.0f, 0, 5000, 0, 255, 60000},
      {"fan", ControlMode::Range, 26, false, 20.0f /* safe 20% */, 0.0f, 1, 5000, 50, 250, 60000},
  };

  NodeConfig cfg;
  cfg.node_id = "edge1";
  cfg.cluster_id = "cl1";
  cfg.role = NodeRole::Edge;
  cfg.status_led_pin = 2;
  cfg.sensors = sensors;
  cfg.sensor_count = 2;
  cfg.controls = controls;
  cfg.control_count = 2;

  MockGpioBackend gpio;
  HardwareDriver drv;
  ConfigValidationResult res;
  assert(drv.begin(cfg, gpio, &res));
  assert(res.valid);

  // Verify safe boot defaults applied:
  // pump is active_low=true and safe_boot=0 -> pin HIGH
  assert(gpio.pins[25].is_output);
  assert(gpio.pins[25].digital_val == true);
  // fan is range 20% mapped linearly to [50..250]: 50 + 0.2 * 200 = 90
  assert(gpio.pins[26].pwm_setup);
  assert(gpio.pins[26].pwm_duty == 90);

  // Undeclared control key never mutates hardware (C-10)
  int totalWritesBefore = gpio.pins[25].write_count + gpio.pins[26].write_count;
  assert(!drv.applyControl("gpio13", ControlMode::Binary, 1.0f));
  int totalWritesAfter = gpio.pins[25].write_count + gpio.pins[26].write_count;
  assert(totalWritesBefore == totalWritesAfter);

  // Binary ON on active_low=true -> pin LOW
  float applied = 0.0f;
  assert(drv.applyControl("pump", ControlMode::Binary, 1.0f, &applied));
  assert(applied == 1.0f);
  assert(gpio.pins[25].digital_val == false);

  // Out-of-range clamped safely in hardware driver as defense-in-depth
  assert(drv.applyControl("fan", ControlMode::Range, 150.0f, &applied));
  assert(applied == 100.0f);
  assert(gpio.pins[26].pwm_duty == 250);

  // Sensor read
  gpio.pins[34].analog_val = 2048;  // ~50%
  float mVal = 0.0f;
  assert(drv.readSensor("moisture", &mVal));
  assert(std::fabs(mVal - 50.012f) < 0.1f);
}

int main() {
  std::printf("Running MeshClusterCore Slice 2 host tests...\n");
  RUN_TEST(test_pin_allow_list_and_conflict_checks);
  RUN_TEST(test_safe_boot_defaults_and_hardware_isolation);
  std::printf("ALL %d SLICE 2 TESTS PASSED.\n", g_testsRun);
  return 0;
}
