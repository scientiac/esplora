#include <ArduinoJson.h>
#include <cassert>
#include <cstdio>
#include <cstring>

#include "GatewayApi.h"
#include "MeshNodeEngine.h"

using namespace meshcore;

class DummyGpio : public IGpioBackend {
 public:
  void setPinInput(int8_t, bool) override {}
  void setPinOutput(int8_t) override {}
  void writeDigital(int8_t, bool) override {}
  int readDigital(int8_t) override { return 0; }
  uint16_t readAnalog(int8_t) override { return 0; }
  void setupPwm(int8_t, uint8_t, uint32_t) override {}
  void writePwm(int8_t, uint8_t, uint8_t) override {}
};

class DummyBus : public ILocalTransport {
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

void test_gateway_json_api_state_command_and_forget() {
  static const ControlSpec gwControls[] = {
      {"beacon", ControlMode::Binary, 25, false, 0.0f, 0.0f, 0, 5000, 0, 255, 60000},
  };
  NodeConfig cfg;
  cfg.node_id = "gw1";
  cfg.cluster_id = "cl1";
  cfg.role = NodeRole::Gateway;
  cfg.controls = gwControls;
  cfg.control_count = 1;

  DummyGpio gpio;
  DummyBus bus;
  MeshNodeEngine engine;
  assert(engine.begin(cfg, gpio, bus, 1000));

  // Add an offline peer with a control
  DeltaFrame rep;
  rep.type = FrameType::ControlReported;
  copyBounded(rep.node_id, sizeof(rep.node_id), "edge_off");
  copyBounded(rep.cluster_id, sizeof(rep.cluster_id), "cl1");
  copyBounded(rep.key, sizeof(rep.key), "pump");
  rep.mode = ControlMode::Binary;
  rep.value = 0.0f;
  rep.stamp.set(3, "edge_off");
  assert(engine.ingestExternalFrame(rep, SyncSource::EspNow, 1100));
  engine.loop(10000);  // Sweep -> edge_off becomes offline

  char out[4096];
  // 1. Valid local command -> 200 applied
  const char* cmd1 = R"({"node_id":"gw1","key":"beacon","mode":"binary","value":1})";
  ApiResponseMeta m1 = GatewayApi::handleCommandJson(engine, cmd1, std::strlen(cmd1), 10100, out, sizeof(out));
  assert(m1.http_status == 200);

  // 2. Command to offline peer -> 202 pending
  const char* cmd2 = R"({"node_id":"edge_off","key":"pump","mode":"binary","value":1})";
  ApiResponseMeta m2 = GatewayApi::handleCommandJson(engine, cmd2, std::strlen(cmd2), 10200, out, sizeof(out));
  assert(m2.http_status == 202);

  // 3. Invalid key -> 404
  const char* cmd3 = R"({"node_id":"gw1","key":"gpio13","mode":"binary","value":1})";
  ApiResponseMeta m3 = GatewayApi::handleCommandJson(engine, cmd3, std::strlen(cmd3), 10300, out, sizeof(out));
  assert(m3.http_status == 404);

  // 4. Out of range value -> 400
  const char* cmd4 = R"({"node_id":"gw1","key":"beacon","mode":"binary","value":5})";
  ApiResponseMeta m4 = GatewayApi::handleCommandJson(engine, cmd4, std::strlen(cmd4), 10400, out, sizeof(out));
  assert(m4.http_status == 400);

  // 5. Inspect /api/state JSON
  LoRaHealthStatus lora;
  lora.enabled = true;
  lora.connected = false;
  ApiResponseMeta stMeta = GatewayApi::buildStateJson(engine, lora, 10500, 190000, 9500, out, sizeof(out));
  assert(stMeta.http_status == 200);

  JsonDocument doc;
  assert(deserializeJson(doc, out, stMeta.body_len) == DeserializationError::Ok);
  assert(strEqual(doc["gateway_id"] | "", "gw1"));
  assert(doc["pending_count"] == 1);
  assert(doc["lora"]["enabled"] == true);
  assert(doc["lora"]["connected"] == false);
  assert(doc["nodes"].size() == 2);

  // 6. Forget offline node -> 200
  const char* fg1 = R"({"node_id":"edge_off"})";
  ApiResponseMeta mf1 = GatewayApi::handleForgetJson(engine, fg1, std::strlen(fg1), out, sizeof(out));
  assert(mf1.http_status == 200);
  assert(engine.state().findNode("edge_off") == nullptr);

  // 7. Forget self -> 400
  const char* fg2 = R"({"node_id":"gw1"})";
  ApiResponseMeta mf2 = GatewayApi::handleForgetJson(engine, fg2, std::strlen(fg2), out, sizeof(out));
  assert(mf2.http_status == 400);
}

int main() {
  std::printf("Running MeshClusterCore Slice 4 host tests...\n");
  RUN_TEST(test_gateway_json_api_state_command_and_forget);
  std::printf("ALL %d SLICE 4 TESTS PASSED.\n", g_testsRun);
  return 0;
}
