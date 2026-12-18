#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "LoRaBridge.h"
#include "MeshNodeEngine.h"

using namespace meshcore;

class MockGpio : public IGpioBackend {
 public:
  bool digitalOut[40] = {false};
  void setPinInput(int8_t, bool) override {}
  void setPinOutput(int8_t) override {}
  void writeDigital(int8_t pin, bool high) override { digitalOut[pin] = high; }
  int readDigital(int8_t pin) override { return digitalOut[pin] ? 1 : 0; }
  uint16_t readAnalog(int8_t) override { return 0; }
  void setupPwm(int8_t, uint8_t, uint32_t) override {}
  void writePwm(int8_t, uint8_t, uint8_t) override {}
};

class LocalEther {
 public:
  struct Pkt {
    int sender;
    uint8_t data[kEspNowMaxPayload];
    size_t len;
  };
  std::vector<Pkt> pkts;
};

class LocalBus : public ILocalTransport {
 public:
  LocalBus(LocalEther& e, int id) : ether_(e), id_(id) {}
  bool begin(uint8_t, bool) override {
    cursor_ = ether_.pkts.size();
    return true;
  }
  bool broadcast(const uint8_t* data, size_t len) override {
    if (len > kEspNowMaxPayload) return false;
    LocalEther::Pkt p;
    p.sender = id_;
    std::memcpy(p.data, data, len);
    p.len = len;
    ether_.pkts.push_back(p);
    return true;
  }
  bool pollReceive(uint8_t* outBuf, size_t maxLen, size_t* outLen) override {
    while (cursor_ < ether_.pkts.size()) {
      const auto& p = ether_.pkts[cursor_++];
      if (p.sender == id_ || p.len > maxLen) continue;
      std::memcpy(outBuf, p.data, p.len);
      if (outLen) *outLen = p.len;
      return true;
    }
    return false;
  }
  uint32_t droppedRxCount() const override { return 0; }

 private:
  LocalEther& ether_;
  int id_;
  size_t cursor_ = 0;
};

// Linear LoRa topology: Cluster 1 <-> Cluster 2 <-> Cluster 3 (1 and 3 cannot hear directly)
class LoRaAir {
 public:
  struct Pkt {
    int senderClusterIdx;
    uint8_t data[kLoRaMaxPayload];
    size_t len;
  };
  std::vector<Pkt> pkts;
};

class MockLoRaRadio : public ILoRaTransport {
 public:
  MockLoRaRadio(LoRaAir& air, int clusterIdx) : air_(air), clusterIdx_(clusterIdx) {}

  bool hardwarePresent = true;
  bool connected = false;

  bool begin(const LoRaConfig&) override {
    if (!hardwarePresent) {
      connected = false;
      return false;
    }
    connected = true;
    cursor_ = air_.pkts.size();
    return true;
  }
  bool isConnected() const override { return connected && hardwarePresent; }
  bool sendPacket(const uint8_t* data, size_t len) override {
    if (!isConnected() || len > kLoRaMaxPayload) return false;
    LoRaAir::Pkt p;
    p.senderClusterIdx = clusterIdx_;
    std::memcpy(p.data, data, len);
    p.len = len;
    air_.pkts.push_back(p);
    return true;
  }
  bool pollReceive(uint8_t* outBuf, size_t maxLen, size_t* outLen) override {
    if (!isConnected()) return false;
    while (cursor_ < air_.pkts.size()) {
      const auto& p = air_.pkts[cursor_++];
      // Only adjacent clusters can hear each other (1<->2, 2<->3)
      const int dist = p.senderClusterIdx - clusterIdx_;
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
  LoRaAir& air_;
  int clusterIdx_;
  size_t cursor_ = 0;
};

static int g_testsRun = 0;
#define RUN_TEST(fn)                                    \
  do {                                                  \
    std::printf("  [RUN ] %s\n", #fn);                  \
    fn();                                               \
    ++g_testsRun;                                       \
    std::printf("  [PASS] %s\n", #fn);                  \
  } while (0)

void test_multihop_lora_and_disconnect_reconnect_c07_c08() {
  LocalEther eth1, eth2, eth3;
  LoRaAir air;

  LocalBus busGw1(eth1, 1), busGw2(eth2, 1), busGw3(eth3, 1), busE3(eth3, 2);
  MockGpio g1, g2, g3, gE3;
  MockLoRaRadio radio1(air, 1), radio2(air, 2), radio3(air, 3);

  auto makeGwCfg = [](const char* nid, const char* cid) {
    NodeConfig c;
    c.node_id = nid;
    c.cluster_id = cid;
    c.role = NodeRole::Gateway;
    c.status_led_pin = 2;
    c.lora.enabled = true;
    c.lora.chip = LoRaRadioChip::SX1278;
    c.lora.freq_mhz = 433.0f;
    c.remote_timeout_ms = 10000;
    return c;
  };

  NodeConfig cfgGw1 = makeGwCfg("gw1", "cl1");
  NodeConfig cfgGw2 = makeGwCfg("gw2", "cl2");
  NodeConfig cfgGw3 = makeGwCfg("gw3", "cl3");

  static const SensorSpec e3Sensors[] = {
      {"temp", SensorKind::Simulated, -1, false, 0.5f, 1000, 1.0f, 0.0f},
  };
  static const ControlSpec e3Controls[] = {
      {"relay", ControlMode::Binary, 25, false, 0.0f, 0.0f, 0, 5000, 0, 255, 60000},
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

  MeshNodeEngine gw1, gw2, gw3, e3;
  LoRaBridge br1, br2, br3;

  assert(gw1.begin(cfgGw1, g1, busGw1, 1000));
  assert(gw2.begin(cfgGw2, g2, busGw2, 1000));
  assert(gw3.begin(cfgGw3, g3, busGw3, 1000));
  assert(e3.begin(cfgE3, gE3, busE3, 1000));

  br1.begin(gw1, radio1, 1000);
  br2.begin(gw2, radio2, 1000);
  br3.begin(gw3, radio3, 1000);

  e3.hardwareMutable().setSimulatedSensor("temp", 27.5f);

  auto stepAll = [&](uint32_t t) {
    e3.loop(t);
    gw1.loop(t);
    gw2.loop(t);
    gw3.loop(t);
    br1.loop(t);
    br2.loop(t);
    br3.loop(t);
  };

  // Run convergence across 3 clusters (1 <-> 2 <-> 3)
  for (uint32_t t = 1000; t <= 4000; t += 100) {
    stepAll(t);
  }

  // gw1 must have discovered edge3 via 1-hop relay from gw2!
  const NodeEntry* e3OnGw1 = gw1.state().findNode("edge3");
  assert(e3OnGw1 != nullptr);
  assert(e3OnGw1->online);
  assert(e3OnGw1->source == SyncSource::LoRa);
  assert(e3OnGw1->hops == 1);
  assert(std::fabs(e3OnGw1->sensors[0].value - 27.5f) < 1e-3f);

  // Send command from gw1 (Cluster 1) -> gw2 relay -> gw3 -> edge3 (Cluster 3)
  assert(gw1.sendCommand("edge3", "relay", ControlMode::Binary, 1.0f, 0, 4100) ==
         CommandResult::Dispatched);
  for (uint32_t t = 4100; t <= 5000; t += 100) {
    stepAll(t);
  }
  assert(gE3.digitalOut[25] == true);
  assert(gw1.state().findNode("edge3")->controls[0].reported_value == 1.0f);

  // Verify no broadcast storm: packet count stays steady if no changes occur
  const size_t pktsBeforeIdle = air.pkts.size();
  for (uint32_t t = 5100; t <= 6500; t += 100) {
    stepAll(t);
  }
  const size_t pktsAfterIdle = air.pkts.size();
  // Only periodic heartbeats (every 2000ms), no storm!
  assert(pktsAfterIdle - pktsBeforeIdle <= 6);

  // C-07: Unplug LoRa radio on Cluster 1
  radio1.hardwarePresent = false;
  for (uint32_t t = 6600; t <= 18000; t += 500) {
    stepAll(t);
  }
  assert(!br1.health(18000).connected);
  assert(gw1.state().findNode("edge3")->stale);
  assert(!gw1.state().findNode("edge3")->online);
  // Local Cluster 3 continues operating autonomously
  e3.hardwareMutable().setSimulatedSensor("temp", 31.0f);
  for (uint32_t t = 18100; t <= 19500; t += 200) {
    stepAll(t);
  }
  assert(std::fabs(gw3.state().findNode("edge3")->sensors[0].value - 31.0f) < 1e-3f);

  // C-08: Replug LoRa radio on Cluster 1 -> backoff reconnects and converges missed sensor!
  radio1.hardwarePresent = true;
  for (uint32_t t = 19600; t <= 50000; t += 200) {
    stepAll(t);
  }
  assert(br1.health(50000).connected);
  assert(gw1.state().findNode("edge3")->online);
  assert(!gw1.state().findNode("edge3")->stale);
  assert(std::fabs(gw1.state().findNode("edge3")->sensors[0].value - 31.0f) < 1e-3f);
}

int main() {
  std::printf("Running MeshClusterCore Slice 5 host tests...\n");
  RUN_TEST(test_multihop_lora_and_disconnect_reconnect_c07_c08);
  std::printf("ALL %d SLICE 5 TESTS PASSED.\n", g_testsRun);
  return 0;
}
