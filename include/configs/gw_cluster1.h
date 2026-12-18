#pragma once

#include "NodeConfig.h"

namespace nodecfg {

static const meshcore::SensorSpec kSensors[] = {
    {"supply_v", meshcore::SensorKind::AnalogPercent, 34, false, 1.0f, 2000, 1.0f, 0.0f},
};

static const meshcore::ControlSpec kControls[] = {
    {"gw_beacon", meshcore::ControlMode::Binary, 25, false, 0.0f, 0.0f, 0, 5000, 0, 255, 3600000UL},
};

inline meshcore::NodeConfig buildNodeConfig() {
  meshcore::NodeConfig cfg;
  cfg.node_id = "gw_c1";
  cfg.cluster_id = "c1";
  cfg.role = meshcore::NodeRole::Gateway;
  cfg.wifi_channel = 6;
  cfg.ap_ssid = "MeshCluster";
  cfg.ap_password = "";
  cfg.status_led_pin = 2;
  cfg.status_led_active_low = false;

  cfg.heartbeat_ms = 2000;
  cfg.local_timeout_ms = 7000;
  cfg.remote_timeout_ms = 20000;

  cfg.sensors = kSensors;
  cfg.sensor_count = sizeof(kSensors) / sizeof(kSensors[0]);
  cfg.controls = kControls;
  cfg.control_count = sizeof(kControls) / sizeof(kControls[0]);

  cfg.lora.enabled = true;
  cfg.lora.chip = meshcore::LoRaRadioChip::SX1278;
  cfg.lora.freq_mhz = 433.0f;
  cfg.lora.bandwidth_khz = 125.0f;
  cfg.lora.spreading_factor = 9;
  cfg.lora.coding_rate = 7;
  cfg.lora.tx_power_dbm = 17;
  cfg.lora.sck = 18;
  cfg.lora.miso = 19;
  cfg.lora.mosi = 23;
  cfg.lora.ss = 5;
  cfg.lora.dio0 = 26;
  cfg.lora.rst = 14;
  cfg.lora.busy = -1;
  return cfg;
}

}  // namespace nodecfg
