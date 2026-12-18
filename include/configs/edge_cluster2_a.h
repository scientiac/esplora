#pragma once

#include "NodeConfig.h"

namespace nodecfg {

static const meshcore::SensorSpec kSensors[] = {
    {"soil_pct", meshcore::SensorKind::AnalogPercent, 35, false, 1.5f, 1500, 1.0f, 0.0f},
};

static const meshcore::ControlSpec kControls[] = {
    {"valve", meshcore::ControlMode::Binary, 27, false, 0.0f, 0.0f, 0, 5000, 0, 255, 3600000UL},
    {"grow_dim", meshcore::ControlMode::Range, 33, false, 0.0f, 0.0f, 0, 5000, 0, 255, 3600000UL},
};

inline meshcore::NodeConfig buildNodeConfig() {
  meshcore::NodeConfig cfg;
  cfg.node_id = "edge_c2_a";
  cfg.cluster_id = "c2";
  cfg.role = meshcore::NodeRole::Edge;
  cfg.wifi_channel = 6;
  cfg.status_led_pin = 2;
  cfg.status_led_active_low = false;

  cfg.heartbeat_ms = 2000;
  cfg.local_timeout_ms = 7000;
  cfg.remote_timeout_ms = 20000;

  cfg.sensors = kSensors;
  cfg.sensor_count = sizeof(kSensors) / sizeof(kSensors[0]);
  cfg.controls = kControls;
  cfg.control_count = sizeof(kControls) / sizeof(kControls[0]);
  cfg.lora.enabled = false;
  return cfg;
}

}  // namespace nodecfg
