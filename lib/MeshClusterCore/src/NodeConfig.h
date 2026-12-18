#pragma once

#include <cstddef>
#include <cstdint>
#include "MeshTypes.h"

namespace meshcore {

enum class SensorKind : uint8_t {
  DigitalInput = 0,
  AnalogRaw = 1,
  AnalogPercent = 2,
  Simulated = 3,
  DHT11_Temp = 4,
  DHT11_Hum = 5,
  DHT22_Temp = 6,
  DHT22_Hum = 7,
  BMP280_Temp = 8,
  BMP280_Press = 9,
  BME280_Hum = 10,
  Ultrasonic_Cm = 11,
};

enum class LoRaRadioChip : uint8_t {
  None = 0,
  SX1278 = 1,
  SX1276 = 2,
  SX1262 = 3,
};

struct SensorSpec {
  const char* key = nullptr;
  SensorKind kind = SensorKind::AnalogRaw;
  int8_t pin = -1;
  bool pullup = false;
  float deadband = 0.5f;
  uint32_t poll_ms = 1000;
  float scale = 1.0f;
  float offset = 0.0f;
  int8_t pin2 = -1;          // Secondary pin (I2C SCL or Ultrasonic Echo)
  uint8_t param = 0;         // Sensor parameter (e.g. I2C address 0x76/0x77)
  const char* unit = nullptr;
};

struct ControlSpec {
  const char* key = nullptr;
  ControlMode capability = ControlMode::Binary;
  int8_t pin = -1;
  bool active_low = false;
  float safe_boot_value = 0.0f;
  float post_timer_value = 0.0f;
  uint8_t pwm_channel = 0;       // Used for Range capability (0..15)
  uint32_t pwm_freq_hz = 5000;
  uint8_t min_duty = 0;          // 8-bit PWM duty for 0%
  uint8_t max_duty = 255;        // 8-bit PWM duty for 100%
  uint32_t max_duration_ms = 3600000UL;
};

struct LoRaConfig {
  bool enabled = false;
  LoRaRadioChip chip = LoRaRadioChip::SX1278;
  float freq_mhz = 433.0f;
  float bandwidth_khz = 125.0f;
  uint8_t spreading_factor = 9;
  uint8_t coding_rate = 7;
  int8_t tx_power_dbm = 17;
  int8_t sck = 18;
  int8_t miso = 19;
  int8_t mosi = 23;
  int8_t ss = 5;
  int8_t dio0 = 26;
  int8_t rst = 14;
  int8_t busy = -1;              // Required for SX1262, -1 for SX127x
};

struct NodeConfig {
  const char* node_id = nullptr;
  const char* cluster_id = nullptr;
  NodeRole role = NodeRole::Edge;
  uint8_t wifi_channel = 6;
  const char* ap_ssid = "MeshCluster";
  const char* ap_password = "";  // Open AP if empty, or >=8 chars for WPA2
  int8_t status_led_pin = 2;
  bool status_led_active_low = false;

  uint32_t heartbeat_ms = 2000;
  uint32_t local_timeout_ms = 7000;
  uint32_t remote_timeout_ms = 20000;

  const SensorSpec* sensors = nullptr;
  size_t sensor_count = 0;

  const ControlSpec* controls = nullptr;
  size_t control_count = 0;

  LoRaConfig lora;
};

}  // namespace meshcore
