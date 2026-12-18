#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "MeshNodeEngine.h"

using namespace meshcore;

class MockGpio : public IGpioBackend {
 public:
  bool digitalOut[40] = {false};
  uint8_t pwmDuty[40] = {0};
  uint16_t analogIn[40] = {0};

  void setPinInput(int8_t, bool) override {}
  void setPinOutput(int8_t) override {}
  void writeDigital(int8_t pin, bool high) override { digitalOut[pin] = high; }
  int readDigital(int8_t pin) override { return digitalOut[pin] ? 1 : 0; }
  uint16_t readAnalog(int8_t pin) override { return analogIn[pin]; }
  void setupPwm(int8_t, uint8_t, uint32_t) override {}
  void writePwm(int8_t pin, uint8_t, uint8_t duty) override { pwmDuty[pin] = duty; }
};

class SharedMockEther {
 public:
  struct Packet {
    int senderId;
    uint8_t data[kEspNowMaxPayload];
    size_t len;
  };
  std::vector<Packet> packets;
};

class MockBusNode : public ILocalTransport {
 public:
  MockBusNode(SharedMockEther& ether, int id) : ether_(ether), id_(id) {}

  bool begin(uint8_t, bool) override {
    readCursor_ = ether_.packets.size();
    return true;
  }

  bool broadcast(const uint8_t* data, size_t len) override {
    if (len == 0 || len > kEspNowMaxPayload) return false;
    SharedMockEther::Packet p;
    p.senderId = id_;
    std::memcpy(p.data, data, len);
    p.len = len;
    ether_.packets.push_back(p);
    return true;
  }

  bool pollReceive(uint8_t* outBuf, size_t maxLen, size_t* outLen) override {
    while (readCursor_ < ether_.packets.size()) {
      const auto& p = ether_.packets[readCursor_++];
      if (p.senderId == id_) continue;  // Do not receive own broadcast
      if (p.len > maxLen) continue;
      std::memcpy(outBuf, p.data, p.len);
      if (outLen) *outLen = p.len;
      return true;
    }
    return false;
  }

  uint32_t droppedRxCount() const override { return 0; }

 private:
  SharedMockEther& ether_;
  int id_;
  size_t readCursor_ = 0;
};

static int g_testsRun = 0;
#define RUN_TEST(fn)                                    \
  do {                                                  \
    std::printf("  [RUN ] %s\n", #fn);                  \
    fn();                                               \
    ++g_testsRun;                                       \
    std::printf("  [PASS] %s\n", #fn);                  \
  } while (0)

void test_local_cluster_discovery_crash_recovery_and_forget() {
  SharedMockEther ether;
  MockBusNode busGw(ether, 1), busE1(ether, 2), busE2(ether, 3);
  MockGpio gpioGw, gpioE1, gpioE2;

  NodeConfig cfgGw;
  cfgGw.node_id = "gw1";
  cfgGw.cluster_id = "cl1";
  cfgGw.role = NodeRole::Gateway;
  cfgGw.wifi_channel = 6;
  cfgGw.ap_ssid = "MeshCluster";
  cfgGw.status_led_pin = 2;

  static const SensorSpec e1Sensors[] = {
      {"temp", SensorKind::Simulated, -1, false, 0.5f, 1000, 1.0f, 0.0f},
  };
  static const ControlSpec e1Controls[] = {
      {"valve", ControlMode::Binary, 25, false, 0.0f, 0.0f, 0, 5000, 0, 255, 60000},
  };
  NodeConfig cfgE1;
  cfgE1.node_id = "edge1";
  cfgE1.cluster_id = "cl1";
  cfgE1.role = NodeRole::Edge;
  cfgE1.status_led_pin = 2;
  cfgE1.sensors = e1Sensors;
  cfgE1.sensor_count = 1;
  cfgE1.controls = e1Controls;
  cfgE1.control_count = 1;

  static const ControlSpec e2Controls[] = {
      {"pump", ControlMode::Binary, 26, false, 0.0f, 0.0f, 0, 5000, 0, 255, 60000},
  };
  NodeConfig cfgE2;
  cfgE2.node_id = "edge2";
  cfgE2.cluster_id = "cl1";
  cfgE2.role = NodeRole::Edge;
  cfgE2.status_led_pin = 2;
  cfgE2.controls = e2Controls;
  cfgE2.control_count = 1;

  MeshNodeEngine gw, e1, e2;
  assert(gw.begin(cfgGw, gpioGw, busGw, 1000));
  assert(e1.begin(cfgE1, gpioE1, busE1, 1000));
  assert(e2.begin(cfgE2, gpioE2, busE2, 1000));

  e1.hardwareMutable().setSimulatedSensor("temp", 24.0f);

  // Initial discovery ticks
  for (uint32_t t = 1000; t <= 3500; t += 500) {
    e1.loop(t);
    e2.loop(t);
    gw.loop(t);
  }

  assert(gw.state().onlineNodeCount() == 3);
  assert(gw.state().findNode("edge1")->sensors[0].value == 24.0f);
  assert(gw.state().findNode("edge2")->controls[0].reported_value == 0.0f);

  // Edge2 crashes at t=3500 (stops calling loop). Edge1 and gw continue normally (C-04).
  for (uint32_t t = 4000; t <= 12000; t += 1000) {
    e1.loop(t);
    gw.loop(t);
  }
  assert(gw.state().findNode("edge1")->online);
  assert(!gw.state().findNode("edge2")->online);
  assert(gw.state().findNode("edge2")->controls[0].reported_value == 0.0f);

  // Queue commands while edge2 is offline (newest-wins, C-05)
  assert(gw.sendCommand("edge2", "pump", ControlMode::Binary, 1.0f, 0, 12100) ==
         CommandResult::QueuedPending);
  assert(gw.sendCommand("edge2", "pump", ControlMode::Timed, 1.0f, 3000, 12200) ==
         CommandResult::QueuedPending);
  assert(gw.state().pendingCount() == 1);

  // Edge2 reboots and reconnects at t=13000
  MockGpio gpioE2Reboot;
  MockBusNode busE2Reboot(ether, 4);
  MeshNodeEngine e2Reboot;
  assert(e2Reboot.begin(cfgE2, gpioE2Reboot, busE2Reboot, 13000));
  assert(gpioE2Reboot.digitalOut[26] == false);  // safe boot default first

  for (uint32_t t = 13000; t <= 15000; t += 200) {
    e2Reboot.loop(t);
    gw.loop(t);
  }

  // Pending timed command must have been delivered, applied on edge2, and cleared on gw!
  assert(gpioE2Reboot.digitalOut[26] == true);
  assert(gw.state().pendingCount() == 0);
  assert(gw.state().findNode("edge2")->controls[0].reported_value == 1.0f);

  // Timer expires autonomously on edge2 at 13000+3000+... even without gw command (C-09)
  for (uint32_t t = 15200; t <= 17000; t += 200) {
    e2Reboot.loop(t);
    gw.loop(t);
  }
  assert(gpioE2Reboot.digitalOut[26] == false);
  assert(gw.state().findNode("edge2")->controls[0].reported_value == 0.0f);

  // Decommission edge2 and forget (C-12)
  for (uint32_t t = 18000; t <= 26000; t += 1000) {
    e1.loop(t);
    gw.loop(t);
  }
  assert(!gw.state().findNode("edge2")->online);
  assert(gw.forgetPeerNode("edge2"));
  assert(gw.state().findNode("edge2") == nullptr);
}

int main() {
  std::printf("Running MeshClusterCore Slice 3 host tests...\n");
  RUN_TEST(test_local_cluster_discovery_crash_recovery_and_forget);
  std::printf("ALL %d SLICE 3 TESTS PASSED.\n", g_testsRun);
  return 0;
}
