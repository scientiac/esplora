#include <ArduinoJson.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "ConfigValidator.h"
#include "GatewayApi.h"
#include "GatewayDashboardHtml.h"
#include "LoRaBridge.h"
#include "MeshNodeEngine.h"

namespace cfg_gw1 {
inline meshcore::NodeConfig buildNodeConfig() {
  static const meshcore::SensorSpec kSensors[] = {
      {"supply_v", meshcore::SensorKind::AnalogPercent, 34, false, 1.0f, 2000, 1.0f, 0.0f},
  };
  static const meshcore::ControlSpec kControls[] = {
      {"gw_beacon", meshcore::ControlMode::Binary, 25, false, 0.0f, 0.0f, 0, 5000, 0, 255, 3600000UL},
  };
  meshcore::NodeConfig cfg;
  cfg.node_id = "gw_c1";
  cfg.cluster_id = "c1";
  cfg.role = meshcore::NodeRole::Gateway;
  cfg.wifi_channel = 6;
  cfg.ap_ssid = "MeshCluster";
  cfg.ap_password = "";
  cfg.status_led_pin = 2;
  cfg.sensors = kSensors;
  cfg.sensor_count = 1;
  cfg.controls = kControls;
  cfg.control_count = 1;
  cfg.lora.enabled = true;
  cfg.lora.chip = meshcore::LoRaRadioChip::SX1278;
  return cfg;
}
}  // namespace cfg_gw1

namespace cfg_e1 {
inline meshcore::NodeConfig buildNodeConfig() {
  static const meshcore::SensorSpec kSensors[] = {
      {"temp_raw", meshcore::SensorKind::AnalogRaw, 34, false, 15.0f, 1000, 1.0f, 0.0f},
      {"door", meshcore::SensorKind::DigitalInput, 32, true, 0.5f, 500, 1.0f, 0.0f},
  };
  static const meshcore::ControlSpec kControls[] = {
      {"pump", meshcore::ControlMode::Binary, 25, false, 0.0f, 0.0f, 0, 5000, 0, 255, 3600000UL},
      {"fan", meshcore::ControlMode::Range, 26, false, 0.0f, 0.0f, 0, 5000, 0, 255, 3600000UL},
  };
  meshcore::NodeConfig cfg;
  cfg.node_id = "edge_c1_a";
  cfg.cluster_id = "c1";
  cfg.role = meshcore::NodeRole::Edge;
  cfg.wifi_channel = 6;
  cfg.status_led_pin = 2;
  cfg.sensors = kSensors;
  cfg.sensor_count = 2;
  cfg.controls = kControls;
  cfg.control_count = 2;
  return cfg;
}
}  // namespace cfg_e1

namespace cfg_gw2 {
inline meshcore::NodeConfig buildNodeConfig() {
  meshcore::NodeConfig cfg;
  cfg.node_id = "gw_c2";
  cfg.cluster_id = "c2";
  cfg.role = meshcore::NodeRole::Gateway;
  cfg.wifi_channel = 6;
  cfg.ap_ssid = "MeshCluster";
  cfg.ap_password = "";
  cfg.status_led_pin = 2;
  cfg.lora.enabled = true;
  cfg.lora.chip = meshcore::LoRaRadioChip::SX1278;
  return cfg;
}
}  // namespace cfg_gw2

namespace cfg_e2 {
inline meshcore::NodeConfig buildNodeConfig() {
  static const meshcore::SensorSpec kSensors[] = {
      {"soil_pct", meshcore::SensorKind::AnalogPercent, 35, false, 1.5f, 1500, 1.0f, 0.0f},
  };
  static const meshcore::ControlSpec kControls[] = {
      {"valve", meshcore::ControlMode::Binary, 27, false, 0.0f, 0.0f, 0, 5000, 0, 255, 3600000UL},
      {"grow_dim", meshcore::ControlMode::Range, 33, false, 0.0f, 0.0f, 0, 5000, 0, 255, 3600000UL},
  };
  meshcore::NodeConfig cfg;
  cfg.node_id = "edge_c2_a";
  cfg.cluster_id = "c2";
  cfg.role = meshcore::NodeRole::Edge;
  cfg.wifi_channel = 6;
  cfg.status_led_pin = 2;
  cfg.sensors = kSensors;
  cfg.sensor_count = 1;
  cfg.controls = kControls;
  cfg.control_count = 2;
  return cfg;
}
}  // namespace cfg_e2

using namespace meshcore;

namespace {

class SimGpio : public IGpioBackend {
 public:
  bool digitalOut[40] = {false};
  uint8_t pwmDuty[40] = {0};
  int digitalIn[40] = {0};
  uint16_t analogIn[40] = {0};

  void setPinInput(int8_t, bool) override {}
  void setPinOutput(int8_t) override {}
  void writeDigital(int8_t pin, bool high) override {
    if (pin >= 0 && pin < 40) digitalOut[pin] = high;
  }
  int readDigital(int8_t pin) override {
    return (pin >= 0 && pin < 40) ? digitalIn[pin] : 0;
  }
  uint16_t readAnalog(int8_t pin) override {
    return (pin >= 0 && pin < 40) ? analogIn[pin] : 0;
  }
  void setupPwm(int8_t, uint8_t, uint32_t) override {}
  void writePwm(int8_t pin, uint8_t, uint8_t duty) override {
    if (pin >= 0 && pin < 40) pwmDuty[pin] = duty;
  }
};

struct LocalMedium {
  struct Pkt {
    int sender;
    uint8_t data[kEspNowMaxPayload];
    size_t len;
  };
  std::vector<Pkt> pkts;
};

class SimLocalBus : public ILocalTransport {
 public:
  SimLocalBus(LocalMedium& m, int id) : med_(m), id_(id) {}
  bool begin(uint8_t, bool) override {
    cursor_ = med_.pkts.size();
    return true;
  }
  bool broadcast(const uint8_t* data, size_t len) override {
    if (len == 0 || len > kEspNowMaxPayload) return false;
    LocalMedium::Pkt p;
    p.sender = id_;
    std::memcpy(p.data, data, len);
    p.len = len;
    med_.pkts.push_back(p);
    return true;
  }
  bool pollReceive(uint8_t* outBuf, size_t maxLen, size_t* outLen) override {
    while (cursor_ < med_.pkts.size()) {
      const auto& p = med_.pkts[cursor_++];
      if (p.sender == id_ || p.len > maxLen) continue;
      std::memcpy(outBuf, p.data, p.len);
      if (outLen) *outLen = p.len;
      return true;
    }
    return false;
  }
  uint32_t droppedRxCount() const override { return 0; }

 private:
  LocalMedium& med_;
  int id_;
  size_t cursor_ = 0;
};

struct LoRaMedium {
  struct Pkt {
    int senderCluster;
    uint8_t data[kLoRaMaxPayload];
    size_t len;
  };
  std::vector<Pkt> pkts;
};

class SimLoRaRadio : public ILoRaTransport {
 public:
  SimLoRaRadio(LoRaMedium& m, int clusterIdx) : med_(m), clusterIdx_(clusterIdx) {}
  bool present = true;
  bool connected = false;

  bool begin(const LoRaConfig&) override {
    if (!present) {
      connected = false;
      return false;
    }
    connected = true;
    cursor_ = med_.pkts.size();
    return true;
  }
  bool isConnected() const override { return connected && present; }
  bool sendPacket(const uint8_t* data, size_t len) override {
    if (!isConnected() || len == 0 || len > kLoRaMaxPayload) return false;
    LoRaMedium::Pkt p;
    p.senderCluster = clusterIdx_;
    std::memcpy(p.data, data, len);
    p.len = len;
    med_.pkts.push_back(p);
    return true;
  }
  bool pollReceive(uint8_t* outBuf, size_t maxLen, size_t* outLen) override {
    if (!isConnected()) return false;
    while (cursor_ < med_.pkts.size()) {
      const auto& p = med_.pkts[cursor_++];
      const int dist = p.senderCluster - clusterIdx_;
      if (dist != 1 && dist != -1) continue;
      if (p.len > maxLen) continue;
      std::memcpy(outBuf, p.data, p.len);
      if (outLen) *outLen = p.len;
      return true;
    }
    return false;
  }
  bool checkLinkHealthy() override { return isConnected(); }
  void end() override { connected = false; }

 private:
  LoRaMedium& med_;
  int clusterIdx_;
  size_t cursor_ = 0;
};

int g_testsRun = 0;
#define RUN_TEST(fn)                                    \
  do {                                                  \
    std::printf("  [RUN ] %s\n", #fn);                  \
    fn();                                               \
    ++g_testsRun;                                       \
    std::printf("  [PASS] %s\n", #fn);                  \
  } while (0)

}  // namespace

// C-11 & C-13: Shipped per-node configs pass validation; Dashboard HTML works over relative URLs without CDNs.
void test_c11_c13_shipped_configs_and_dashboard() {
  const NodeConfig c1 = cfg_gw1::buildNodeConfig();
  const NodeConfig c2 = cfg_e1::buildNodeConfig();
  const NodeConfig c3 = cfg_gw2::buildNodeConfig();
  const NodeConfig c4 = cfg_e2::buildNodeConfig();

  assert(ConfigValidator::validate(c1).valid);
  assert(ConfigValidator::validate(c2).valid);
  assert(ConfigValidator::validate(c3).valid);
  assert(ConfigValidator::validate(c4).valid);

  // C-13: Relative API endpoints, zero CDN references, mDNS & fallback labels
  assert(std::strstr(kGatewayDashboardHtml, "/api/state") != nullptr);
  assert(std::strstr(kGatewayDashboardHtml, "/api/command") != nullptr);
  assert(std::strstr(kGatewayDashboardHtml, "/api/forget") != nullptr);
  assert(std::strstr(kGatewayDashboardHtml, "mesh.local") != nullptr);
  assert(std::strstr(kGatewayDashboardHtml, "192.168.4.1") != nullptr);
  assert(std::strstr(kGatewayDashboardHtml, "https://") == nullptr);
  assert(std::strstr(kGatewayDashboardHtml, "http://") == nullptr);
}

// End-to-end multi-cluster Casebook: C-01..C-10, C-12, C-14
void test_casebook_end_to_end_multi_cluster() {
  LocalMedium eth1, eth2, eth3;
  LoRaMedium air;

  SimLocalBus busGw1(eth1, 1), busE1(eth1, 2);
  SimLocalBus busGw2(eth2, 1);
  SimLocalBus busGw3(eth3, 1), busE3(eth3, 2);

  SimGpio gGw1, gE1, gGw2, gGw3, gE3;
  SimLoRaRadio rad1(air, 1), rad2(air, 2), rad3(air, 3);

  auto makeGw = [](const char* id, const char* cid) {
    NodeConfig c;
    c.node_id = id;
    c.cluster_id = cid;
    c.role = NodeRole::Gateway;
    c.status_led_pin = 2;
    c.local_timeout_ms = 6000;
    c.remote_timeout_ms = 10000;
    c.lora.enabled = true;
    c.lora.chip = LoRaRadioChip::SX1278;
    return c;
  };

  NodeConfig cfgGw1 = makeGw("gw1", "cl1");
  NodeConfig cfgGw2 = makeGw("gw2", "cl2");
  NodeConfig cfgGw3 = makeGw("gw3", "cl3");

  static const SensorSpec e1Sensors[] = {
      {"temp", SensorKind::Simulated, -1, false, 1.0f, 500, 1.0f, 0.0f},
  };
  static const ControlSpec e1Controls[] = {
      {"pump", ControlMode::Binary, 25, false, 0.0f, 0.0f, 0, 5000, 0, 255, 60000},
      {"fan", ControlMode::Range, 26, false, 0.0f, 0.0f, 0, 5000, 0, 255, 60000},
  };
  NodeConfig cfgE1;
  cfgE1.node_id = "edge1";
  cfgE1.cluster_id = "cl1";
  cfgE1.role = NodeRole::Edge;
  cfgE1.status_led_pin = 2;
  cfgE1.sensors = e1Sensors;
  cfgE1.sensor_count = 1;
  cfgE1.controls = e1Controls;
  cfgE1.control_count = 2;

  static const SensorSpec e3Sensors[] = {
      {"moist", SensorKind::Simulated, -1, false, 1.0f, 500, 1.0f, 0.0f},
  };
  static const ControlSpec e3Controls[] = {
      {"valve", ControlMode::Binary, 27, false, 0.0f, 0.0f, 0, 5000, 0, 255, 60000},
  };
  NodeConfig cfgE3;
  cfgE3.node_id = "edge3";
  cfgE3.cluster_id = "cl3";
  cfgE3.role = NodeRole::Edge;
  cfgE3.status_led_pin = 2;
  cfgE3.sensors = e3Sensors;
  cfgE3.sensor_count = 1;
  cfgE3.controls = e3Controls;
  cfgE3.control_count = 1;

  MeshNodeEngine gw1, e1, gw2, gw3, e3;
  LoRaBridge br1, br2, br3;

  assert(gw1.begin(cfgGw1, gGw1, busGw1, 1000));
  assert(e1.begin(cfgE1, gE1, busE1, 1000));
  assert(gw2.begin(cfgGw2, gGw2, busGw2, 1000));
  assert(gw3.begin(cfgGw3, gGw3, busGw3, 1000));
  assert(e3.begin(cfgE3, gE3, busE3, 1000));

  br1.begin(gw1, rad1, 1000);
  br2.begin(gw2, rad2, 1000);
  br3.begin(gw3, rad3, 1000);

  e1.hardwareMutable().setSimulatedSensor("temp", 22.0f);
  e3.hardwareMutable().setSimulatedSensor("moist", 50.0f);

  bool e1Alive = true;
  bool e3Alive = true;
  auto stepAll = [&](uint32_t t) {
    if (e1Alive) e1.loop(t);
    if (e3Alive) e3.loop(t);
    gw1.loop(t);
    gw2.loop(t);
    gw3.loop(t);
    br1.loop(t);
    br2.loop(t);
    br3.loop(t);
  };

  for (uint32_t t = 1000; t <= 4000; t += 100) stepAll(t);

  // C-01: Deadband filtering + remote propagation
  const uint64_t clkBeforeDeadband = e1.state().clock().current();
  e1.hardwareMutable().setSimulatedSensor("temp", 22.4f);  // within deadband 1.0
  for (uint32_t t = 4100; t <= 5100; t += 100) stepAll(t);
  assert(e1.state().clock().current() == clkBeforeDeadband);

  e1.hardwareMutable().setSimulatedSensor("temp", 25.0f);  // beyond deadband
  for (uint32_t t = 5200; t <= 6200; t += 100) stepAll(t);
  assert(std::fabs(gw3.state().findNode("edge1")->sensors[0].value - 25.0f) < 1e-3f);

  // Idle liveness > remote_timeout_ms (10s): all nodes remain online with zero state changes!
  for (uint32_t t = 6300; t <= 19000; t += 200) stepAll(t);
  assert(gw1.state().findNode("edge3")->online);
  assert(gw3.state().findNode("edge1")->online);

  // C-10: Out-of-range API & undeclared key never mutate hardware
  char apiOut[4096];
  const char* badKey = R"({"node_id":"edge1","key":"gpio12","mode":"binary","value":1})";
  assert(GatewayApi::handleCommandJson(gw1, badKey, std::strlen(badKey), 19100, apiOut, sizeof(apiOut)).http_status == 404);
  const char* badRange = R"({"node_id":"edge1","key":"fan","mode":"range","value":150})";
  assert(GatewayApi::handleCommandJson(gw1, badRange, std::strlen(badRange), 19100, apiOut, sizeof(apiOut)).http_status == 400);
  assert(gE1.pwmDuty[26] == 0);

  // C-03: Concurrent conflicting commands from gw1 and gw3 targeting edge1 fan
  assert(gw1.sendCommand("edge1", "fan", ControlMode::Range, 40.0f, 0, 19200) == CommandResult::Dispatched);
  assert(gw3.sendCommand("edge1", "fan", ControlMode::Range, 80.0f, 0, 19200) == CommandResult::Dispatched);
  for (uint32_t t = 19200; t <= 20500; t += 100) stepAll(t);
  const float f1 = gw1.state().findNode("edge1")->controls[1].reported_value;
  const float f3 = gw3.state().findNode("edge1")->controls[1].reported_value;
  assert(std::fabs(f1 - f3) < 1e-3f);

  // C-09: Timed control + cancel/replace + autonomous expiration during LoRa disconnect
  assert(gw3.sendCommand("edge1", "pump", ControlMode::Timed, 1.0f, 2000, 20600) == CommandResult::Dispatched);
  for (uint32_t t = 20600; t <= 21100; t += 100) stepAll(t);
  assert(gE1.digitalOut[25] == true);
  // Replace timer with 3000ms on cluster 1 while unplugging LoRa
  assert(gw1.sendCommand("edge1", "pump", ControlMode::Timed, 1.0f, 3000, 21200) == CommandResult::Dispatched);
  rad1.present = false;
  for (uint32_t t = 21200; t <= 23500; t += 100) stepAll(t);
  assert(gE1.digitalOut[25] == true);  // still active because replaced timer expires at 21200+3000=24200
  for (uint32_t t = 23600; t <= 24600; t += 100) stepAll(t);
  assert(gE1.digitalOut[25] == false);  // expired autonomously during LoRa outage!

  // C-07 & C-08: Replug LoRa and verify convergence
  rad1.present = true;
  for (uint32_t t = 24700; t <= 42000; t += 200) stepAll(t);
  assert(br1.health(42000).connected);
  assert(gw3.state().findNode("edge1")->controls[0].reported_value == 0.0f);

  // C-04, C-05, C-12: Edge3 crashes -> offline -> queued pending overwrite -> forget node
  e3Alive = false;
  for (uint32_t t = 42100; t <= 53000; t += 500) stepAll(t);
  assert(!gw3.state().findNode("edge3")->online);
  assert(!gw1.state().findNode("edge3")->online);
  assert(gw1.sendCommand("edge3", "valve", ControlMode::Binary, 1.0f, 0, 53100) == CommandResult::QueuedPending);
  assert(gw1.sendCommand("edge3", "valve", ControlMode::Binary, 0.0f, 0, 53200) == CommandResult::QueuedPending);
  assert(gw1.state().pendingCount() == 1);
  assert(gw1.state().findPending("edge3", "valve")->value == 0.0f);

  // C-12: Forget decommissioned node via API -> propagated tombstone
  const char* fg = R"({"node_id":"edge3"})";
  assert(GatewayApi::handleForgetJson(gw1, fg, std::strlen(fg), apiOut, sizeof(apiOut)).http_status == 200);
  for (uint32_t t = 53300; t <= 54500; t += 100) stepAll(t);
  assert(gw1.state().findNode("edge3") == nullptr);
  assert(gw3.state().findNode("edge3") == nullptr);

  // C-14: Sustained bounded operation & API JSON serialization stability
  for (uint32_t t = 54600; t <= 120000; t += 200) {
    if ((t % 10000) == 0) {
      e1.hardwareMutable().setSimulatedSensor("temp", 25.0f + static_cast<float>((t / 10000) % 5) * 2.0f);
    }
    stepAll(t);
  }
  const ApiResponseMeta meta = GatewayApi::buildStateJson(
      gw1, br1.health(120000), 120000, 185000, 119000, apiOut, sizeof(apiOut));
  assert(meta.http_status == 200);
  assert(meta.body_len < sizeof(apiOut));
  assert(gw1.state().nodeCount() <= kMaxNodes);
  assert(br1.health(120000).dedup_drops < 100000);
}

int main() {
  std::printf("Running MeshClusterCore Casebook (C-01..C-14) verification...\n");
  RUN_TEST(test_c11_c13_shipped_configs_and_dashboard);
  RUN_TEST(test_casebook_end_to_end_multi_cluster);
  std::printf("ALL %d CASEBOOK VERIFICATION TESTS PASSED.\n", g_testsRun);
  return 0;
}
