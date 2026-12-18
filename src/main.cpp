#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>

#include "EspNowTransport.h"
#include "GatewayPortal.h"
#include "HardwareDriver.h"
#include "LoRaBridge.h"
#include "MeshNodeEngine.h"
#include "RadioLibLoRaTransport.h"

#if defined(MESH_NODE_CONFIG)
#define MESH_STR_IMPL(x) #x
#define MESH_STR(x) MESH_STR_IMPL(x)
#include MESH_STR(MESH_NODE_CONFIG)
#define MESH_CONFIG_LABEL MESH_STR(MESH_NODE_CONFIG)
#else
#include "configs/node_config.h"
#define MESH_CONFIG_LABEL "configs/node_config.h"
#endif

namespace {

constexpr char kNvsNamespace[] = "meshcore";
constexpr char kNvsClockKey[] = "lclock";
constexpr uint64_t kClockCheckpointStep = 100;

meshcore::NodeConfig g_cfg;
meshcore::Esp32GpioBackend g_gpio;
meshcore::EspNowTransport g_espNow;
meshcore::MeshNodeEngine g_engine;
meshcore::GatewayPortal g_portal;
meshcore::RadioLibLoRaTransport g_loraRadio;
meshcore::LoRaBridge g_loraBridge;
Preferences g_prefs;

uint64_t g_nextClockSave = kClockCheckpointStep;
bool g_bootOk = false;

void persistClockFloor(uint64_t floorVal) {
  if (g_prefs.begin(kNvsNamespace, false)) {
    g_prefs.putULong64(kNvsClockKey, floorVal);
    g_prefs.end();
  }
}

uint64_t loadAndAdvanceClockFloor() {
  uint64_t stored = 0;
  if (g_prefs.begin(kNvsNamespace, true)) {
    stored = g_prefs.getULong64(kNvsClockKey, 0);
    g_prefs.end();
  }
  const uint64_t nextFloor = stored + kClockCheckpointStep;
  persistClockFloor(nextFloor);
  g_nextClockSave = nextFloor;
  return stored;
}

void printBootBanner(const meshcore::NodeConfig& cfg, uint64_t initialClock) {
  Serial.println();
  Serial.println(F("=== MeshClusterCore Node Boot ==="));
  Serial.printf("Config:  %s\n", MESH_CONFIG_LABEL);
  Serial.printf("Node ID: %s | Cluster: %s | Role: %s\n",
                cfg.node_id ? cfg.node_id : "(null)",
                cfg.cluster_id ? cfg.cluster_id : "(null)",
                cfg.role == meshcore::NodeRole::Gateway ? "Gateway" : "Edge");
  Serial.printf("Wi-Fi Ch: %u | eFuse MAC: %s\n",
                cfg.wifi_channel, WiFi.macAddress().c_str());
  Serial.printf("Lamport Clock Floor: %llu\n", static_cast<unsigned long long>(initialClock));
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);

  g_cfg = nodecfg::buildNodeConfig();
  const uint64_t initialClock = loadAndAdvanceClockFloor();
  printBootBanner(g_cfg, initialClock);

  if (!g_engine.begin(g_cfg, g_gpio, g_espNow, millis(), initialClock)) {
    const auto& val = g_engine.hardware().validation();
    Serial.printf("[FAULT] Engine init failed! config_err=%u pin=%d key=%s\n",
                  static_cast<unsigned>(val.error),
                  static_cast<int>(val.offending_pin),
                  val.offending_key ? val.offending_key : "-");
    if (g_cfg.status_led_pin >= 0) {
      pinMode(static_cast<uint8_t>(g_cfg.status_led_pin), OUTPUT);
    }
    g_bootOk = false;
    return;
  }

  if (g_cfg.role == meshcore::NodeRole::Gateway) {
    if (!g_portal.begin(g_engine)) {
      Serial.println(F("[WARN] GatewayPortal failed to start"));
    } else {
      Serial.printf("[AP] SSID=%s IP=192.168.4.1 mDNS=http://mesh.local\n",
                    g_cfg.ap_ssid ? g_cfg.ap_ssid : "MeshCluster");
    }

    if (g_cfg.lora.enabled) {
      g_loraBridge.begin(g_engine, g_loraRadio, millis());
      Serial.printf("[LoRa] enabled=1 freq=%.1f MHz connected=%d\n",
                    g_cfg.lora.freq_mhz,
                    g_loraBridge.health(millis()).connected ? 1 : 0);
    }
  }

  g_bootOk = true;
  Serial.println(F("[READY] Node operational."));
}

void loop() {
  const uint32_t nowMs = millis();

  if (!g_bootOk) {
    static uint32_t lastFaultBlink = 0;
    static bool faultLed = false;
    if (g_cfg.status_led_pin >= 0 && (nowMs - lastFaultBlink) >= 150UL) {
      lastFaultBlink = nowMs;
      faultLed = !faultLed;
      digitalWrite(static_cast<uint8_t>(g_cfg.status_led_pin),
                   (g_cfg.status_led_active_low ? !faultLed : faultLed) ? HIGH : LOW);
    }
    return;
  }

  g_engine.loop(nowMs);

  if (g_cfg.role == meshcore::NodeRole::Gateway) {
    g_loraBridge.loop(nowMs);
    g_portal.loop(g_loraBridge.health(nowMs), nowMs);
  }

  const uint64_t curClock = g_engine.state().clock().current();
  if (curClock >= g_nextClockSave) {
    g_nextClockSave = curClock + kClockCheckpointStep;
    persistClockFloor(g_nextClockSave);
  }
}
