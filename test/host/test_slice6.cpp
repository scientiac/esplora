#include <ArduinoJson.h>
#include <cassert>
#include <cstdio>
#include <cstring>

#include "ConfigValidator.h"
#include "GatewayApi.h"
#include "GatewayDashboardHtml.h"
#include "HardwareDriver.h"
#include "MeshNodeEngine.h"

using namespace meshcore;

class MockGpio : public IGpioBackend {
 public:
  void setPinInput(int8_t, bool) override {}
  void setPinOutput(int8_t) override {}
  void writeDigital(int8_t, bool) override {}
  int readDigital(int8_t) override { return 0; }
  uint16_t readAnalog(int8_t) override { return 0; }
  void setupPwm(int8_t, uint8_t, uint32_t) override {}
  void writePwm(int8_t, uint8_t, uint8_t) override {}
};

class MockBus : public ILocalTransport {
 public:
  bool begin(uint8_t, bool) override { return true; }
  bool broadcast(const uint8_t*, size_t) override { return true; }
  bool pollReceive(uint8_t*, size_t, size_t*) override { return false; }
  uint32_t droppedRxCount() const override { return 0; }
};

static int g_testsRun = 0;
#define RUN_TEST(fn)                                    \
  do {                                                  \
    std::printf("  [RUN ] %s\n", #fn);                  \
    fn();                                               \
    ++g_testsRun;                                       \
    std::printf("  [PASS] %s\n", #fn);                  \
  } while (0)

void test_dht_bmp_ultrasonic_pin_sharing_and_guards() {
  static const SensorSpec validSensors[] = {
      {"temp", SensorKind::DHT11_Temp, 4, false, 0.5f, 3000, 1.0f, 0.0f, -1, 0, "C"},
      {"hum", SensorKind::DHT11_Hum, 4, false, 1.0f, 3000, 1.0f, 0.0f, -1, 0, "%"},
      {"bmp_t", SensorKind::BMP280_Temp, 21, false, 0.3f, 2000, 1.0f, 0.0f, 22, 0x76, "C"},
      {"bmp_p", SensorKind::BMP280_Press, 21, false, 0.5f, 2000, 1.0f, 0.0f, 22, 0x76, "hPa"},
      {"bme_h", SensorKind::BME280_Hum, 21, false, 1.0f, 2000, 1.0f, 0.0f, 22, 0x76, "%"},
      {"dist", SensorKind::Ultrasonic_Cm, 5, false, 1.0f, 1000, 1.0f, 0.0f, 18, 0, "cm"},
  };

  NodeConfig cfg;
  cfg.node_id = "env_node";
  cfg.cluster_id = "home";
  cfg.role = NodeRole::Edge;
  cfg.status_led_pin = 2;
  cfg.sensors = validSensors;
  cfg.sensor_count = sizeof(validSensors) / sizeof(validSensors[0]);

  ConfigValidationResult res = ConfigValidator::validate(cfg);
  assert(res.valid);

  // Input-only GPIO 34 rejected for DHT11
  SensorSpec badDht[] = {{"temp", SensorKind::DHT11_Temp, 34, false, 0.5f, 3000, 1.0f, 0.0f}};
  cfg.sensors = badDht;
  cfg.sensor_count = 1;
  res = ConfigValidator::validate(cfg);
  assert(!res.valid);
  assert(res.error == ConfigError::InputOnlyPinForOutput);

  // DHT11 + Control sharing same pin rejected
  SensorSpec dhtPin4[] = {{"temp", SensorKind::DHT11_Temp, 4, false, 0.5f, 3000, 1.0f, 0.0f}};
  ControlSpec relayPin4[] = {{"relay", ControlMode::Binary, 4, false, 0.0f, 0.0f, 0, 5000, 0, 255, 60000}};
  cfg.sensors = dhtPin4;
  cfg.controls = relayPin4;
  cfg.control_count = 1;
  res = ConfigValidator::validate(cfg);
  assert(!res.valid);
  assert(res.error == ConfigError::DuplicatePin);

  // Bad BMP280 I2C address rejected
  SensorSpec badI2c[] = {{"p", SensorKind::BMP280_Press, 21, false, 0.5f, 2000, 1.0f, 0.0f, 22, 0x50, "hPa"}};
  cfg.sensors = badI2c;
  cfg.controls = nullptr;
  cfg.control_count = 0;
  res = ConfigValidator::validate(cfg);
  assert(!res.valid);
  assert(res.error == ConfigError::InvalidValueRange);
}

void test_gateway_api_units_and_switch_dashboard() {
  static const SensorSpec sensors[] = {
      {"temp", SensorKind::DHT11_Temp, 4, false, 0.5f, 1000, 1.0f, 0.0f, -1, 0, "C"},
  };
  static const ControlSpec controls[] = {
      {"led", ControlMode::Binary, 2, false, 0.0f, 0.0f, 0, 5000, 0, 255, 60000},
  };
  NodeConfig cfg;
  cfg.node_id = "gw_ui";
  cfg.cluster_id = "cl1";
  cfg.role = NodeRole::Gateway;
  cfg.status_led_pin = -1;
  cfg.sensors = sensors;
  cfg.sensor_count = 1;
  cfg.controls = controls;
  cfg.control_count = 1;

  MockGpio gpio;
  MockBus bus;
  MeshNodeEngine engine;
  assert(engine.begin(cfg, gpio, bus, 1000));
  engine.hardwareMutable().setSimulatedSensor("temp", 23.5f);
  engine.loop(2500);

  char buf[4096];
  LoRaHealthStatus lora;
  ApiResponseMeta meta = GatewayApi::buildStateJson(engine, lora, 2500, 180000, 1500, buf, sizeof(buf));
  assert(meta.http_status == 200);

  JsonDocument doc;
  assert(deserializeJson(doc, buf, meta.body_len) == DeserializationError::Ok);
  assert(strEqual(doc["nodes"][0]["sensors"][0]["unit"] | "", "C"));

  // Embedded ESP dashboard uses shadcn toggle switch rather than separate ON/OFF buttons
  assert(std::strstr(kGatewayDashboardHtml, "role=\"switch\"") != nullptr);
  assert(std::strstr(kGatewayDashboardHtml, ">ON</button>") == nullptr);
  assert(std::strstr(kGatewayDashboardHtml, ">OFF</button>") == nullptr);
}

int main() {
  std::printf("Running MeshClusterCore Slice 6 host tests...\n");
  RUN_TEST(test_dht_bmp_ultrasonic_pin_sharing_and_guards);
  RUN_TEST(test_gateway_api_units_and_switch_dashboard);
  std::printf("ALL %d SLICE 6 TESTS PASSED.\n", g_testsRun);
  return 0;
}
