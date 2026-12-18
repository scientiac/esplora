#pragma once

#include "NodeConfig.h"

namespace nodecfg {

static const meshcore::SensorSpec kSensors[] = {
    {"temp_raw", meshcore::SensorKind::AnalogRaw, 34, false, 15.0f, 1000, 1.0f, 0.0f},
    {"door", meshcore::SensorKind::DigitalInput, 32, true, 0.5f, 500, 1.0f, 0.0f},
};

static const meshcore::ControlSpec kControls[] = {
    {"pump", meshcore::ControlMode::Binary, 25, false, 0.0f, 0.0f, 0, 5000, 0, 255, 3600000UL},
    {"fan", meshcore::ControlMode::Range, 26, false, 0.0f, 0.0f, 0, 5000, 0, 255, 3600000UL},
};

inline meshcore::NodeConfig buildNodeConfig() {
  meshcore::NodeConfig cfg;
  cfg.node_id = "edge_c1_a";
  cfg.cluster_id = "c1";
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
