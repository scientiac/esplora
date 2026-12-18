#pragma once

#include <cstddef>
#include <cstdint>
#include "MeshTypes.h"

namespace meshcore {

enum class FrameType : uint8_t {
  Unknown = 0,
  Heartbeat = 1,
  SensorDelta = 2,
  ControlDesired = 3,
  ControlReported = 4,
  ForgetNode = 5,
};

struct DeltaFrame {
  uint8_t schema_version = kSchemaVersion;
  FrameType type = FrameType::Unknown;

  char node_id[kMaxIdLen] = {0};
  char cluster_id[kMaxIdLen] = {0};
  NodeRole role = NodeRole::Edge;

  char key[kMaxKeyLen] = {0};
  ControlMode mode = ControlMode::Binary;
  float value = 0.0f;
  uint32_t duration_ms = 0;
  uint32_t remaining_ms = 0;

  LamportStamp stamp;
  LamportStamp applied_stamp;

  // LoRa multi-hop metadata (present on LoRa frames)
  bool has_lora_meta = false;
  bool sync_req = false;
  char origin_cluster[kMaxIdLen] = {0};
  char via_cluster[kMaxIdLen] = {0};
  uint8_t hops = 0;
  uint8_t max_hops = 3;
  uint32_t msg_id = 0;
};

class DeltaCodec {
 public:
  static bool encode(const DeltaFrame& frame,
                     char* outBuf,
                     size_t outBufSize,
                     size_t* outLen = nullptr);

  static bool decode(const char* data, size_t len, DeltaFrame& outFrame);
};

}  // namespace meshcore
