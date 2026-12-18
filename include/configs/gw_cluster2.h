#pragma once

#include "NodeConfig.h"

namespace nodecfg {

inline meshcore::NodeConfig buildNodeConfig() {
  meshcore::NodeConfig cfg;
  cfg.node_id = "gw_c2";
  cfg.cluster_id = "c2";
  cfg.role = meshcore::NodeRole::Gateway;
  cfg.wifi_channel = 6;
  cfg.ap_ssid = "MeshCluster";
  cfg.ap_password = "";
  cfg.status_led_pin = 2;
  cfg.status_led_active_low = false;

  cfg.heartbeat_ms = 2000;
  cfg.local_timeout_ms = 7000;
  cfg.remote_timeout_ms = 20000;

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
