#include "DeltaCodec.h"

#include <ArduinoJson.h>
#include <cmath>

namespace meshcore {

namespace {

const char* frameTypeTag(FrameType t) {
  switch (t) {
    case FrameType::Heartbeat: return "h";
    case FrameType::SensorDelta: return "s";
    case FrameType::ControlDesired: return "d";
    case FrameType::ControlReported: return "r";
    case FrameType::ForgetNode: return "f";
    default: return "";
  }
}

FrameType parseFrameType(const char* tag) {
  if (!tag) return FrameType::Unknown;
  if (strEqual(tag, "h")) return FrameType::Heartbeat;
  if (strEqual(tag, "s")) return FrameType::SensorDelta;
  if (strEqual(tag, "d")) return FrameType::ControlDesired;
  if (strEqual(tag, "r")) return FrameType::ControlReported;
  if (strEqual(tag, "f")) return FrameType::ForgetNode;
  return FrameType::Unknown;
}

}  // namespace

bool DeltaCodec::encode(const DeltaFrame& frame,
                        char* outBuf,
                        size_t outBufSize,
                        size_t* outLen) {
  if (!outBuf || outBufSize == 0 || frame.type == FrameType::Unknown ||
      frame.node_id[0] == '\0') {
    return false;
  }

  JsonDocument doc;
  doc["v"] = frame.schema_version;
  doc["t"] = frameTypeTag(frame.type);
  doc["id"] = frame.node_id;
  if (frame.cluster_id[0] != '\0' &&
      (!frame.has_lora_meta || !strEqual(frame.cluster_id, frame.origin_cluster))) {
    doc["c"] = frame.cluster_id;
  }

  switch (frame.type) {
    case FrameType::Heartbeat:
      doc["rl"] = static_cast<uint8_t>(frame.role);
      doc["lk"] = frame.stamp.clock;
      doc["w"] = frame.stamp.writer_id;
      if (frame.sync_req) doc["sr"] = 1;
      break;

    case FrameType::SensorDelta:
      if (frame.key[0] == '\0' || !std::isfinite(frame.value)) return false;
      doc["k"] = frame.key;
      doc["val"] = frame.value;
      doc["lk"] = frame.stamp.clock;
      doc["w"] = frame.stamp.writer_id;
      break;

    case FrameType::ControlDesired:
      if (frame.key[0] == '\0' || !std::isfinite(frame.value)) return false;
      doc["k"] = frame.key;
      doc["m"] = static_cast<uint8_t>(frame.mode);
      doc["val"] = frame.value;
      if (frame.duration_ms > 0) doc["dur"] = frame.duration_ms;
      doc["lk"] = frame.stamp.clock;
      doc["w"] = frame.stamp.writer_id;
      break;

    case FrameType::ControlReported:
      if (frame.key[0] == '\0' || !std::isfinite(frame.value)) return false;
      doc["k"] = frame.key;
      doc["m"] = static_cast<uint8_t>(frame.mode);
      doc["val"] = frame.value;
      if (frame.remaining_ms > 0) doc["rem"] = frame.remaining_ms;
      doc["lk"] = frame.stamp.clock;
      doc["w"] = frame.stamp.writer_id;
      if (!frame.applied_stamp.isZero()) {
        doc["ak"] = frame.applied_stamp.clock;
        doc["aw"] = frame.applied_stamp.writer_id;
      }
      break;

    case FrameType::ForgetNode:
      doc["lk"] = frame.stamp.clock;
      doc["w"] = frame.stamp.writer_id;
      break;

    default:
      return false;
  }

  if (frame.has_lora_meta) {
    doc["o"] = frame.origin_cluster;
    doc["g"] = frame.via_cluster;
    doc["h"] = frame.hops;
    doc["x"] = frame.max_hops;
    doc["i"] = frame.msg_id;
  }

  const size_t needed = measureJson(doc);
  const size_t maxAllowed = frame.has_lora_meta ? kLoRaMaxPayload : kEspNowMaxPayload;
  if (needed > maxAllowed || needed + 1 > outBufSize) {
    return false;
  }

  const size_t written = serializeJson(doc, outBuf, outBufSize);
  if (written == 0 || written > maxAllowed) {
    return false;
  }
  outBuf[written] = '\0';
  if (outLen) *outLen = written;
  return true;
}

bool DeltaCodec::decode(const char* data, size_t len, DeltaFrame& outFrame) {
  outFrame = DeltaFrame{};
  if (!data || len == 0) return false;

  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, data, len);
  if (err || !doc.is<JsonObject>()) {
    return false;
  }

  const uint8_t ver = doc["v"] | 0;
  if (ver != kSchemaVersion) {
    return false;
  }

  const FrameType type = parseFrameType(doc["t"] | "");
  const char* id = doc["id"] | "";
  if (type == FrameType::Unknown || id[0] == '\0') {
    return false;
  }

  outFrame.schema_version = ver;
  outFrame.type = type;
  copyBounded(outFrame.node_id, sizeof(outFrame.node_id), id);
  copyBounded(outFrame.cluster_id, sizeof(outFrame.cluster_id), doc["c"] | "");

  const uint64_t lk = doc["lk"] | 0ULL;
  const char* w = doc["w"] | "";
  outFrame.stamp.set(lk, w);

  switch (type) {
    case FrameType::Heartbeat: {
      const uint8_t rl = doc["rl"] | 0;
      outFrame.role = (rl == 1) ? NodeRole::Gateway : NodeRole::Edge;
      outFrame.sync_req = (doc["sr"] | 0) != 0;
      break;
    }

    case FrameType::SensorDelta: {
      const char* k = doc["k"] | "";
      if (k[0] == '\0' || !doc["val"].is<float>()) return false;
      const float val = doc["val"].as<float>();
      if (!std::isfinite(val)) return false;
      copyBounded(outFrame.key, sizeof(outFrame.key), k);
      outFrame.value = val;
      break;
    }

    case FrameType::ControlDesired: {
      const char* k = doc["k"] | "";
      if (k[0] == '\0' || !doc["val"].is<float>()) return false;
      const float val = doc["val"].as<float>();
      const uint8_t m = doc["m"] | 0;
      if (!std::isfinite(val) || m > 2) return false;
      copyBounded(outFrame.key, sizeof(outFrame.key), k);
      outFrame.mode = static_cast<ControlMode>(m);
      outFrame.value = val;
      outFrame.duration_ms = doc["dur"] | 0UL;
      break;
    }

    case FrameType::ControlReported: {
      const char* k = doc["k"] | "";
      if (k[0] == '\0' || !doc["val"].is<float>()) return false;
      const float val = doc["val"].as<float>();
      const uint8_t m = doc["m"] | 0;
      if (!std::isfinite(val) || m > 2) return false;
      copyBounded(outFrame.key, sizeof(outFrame.key), k);
      outFrame.mode = static_cast<ControlMode>(m);
      outFrame.value = val;
      outFrame.remaining_ms = doc["rem"] | 0UL;
      const uint64_t ak = doc["ak"] | 0ULL;
      const char* aw = doc["aw"] | "";
      if (ak > 0 || aw[0] != '\0') {
        outFrame.applied_stamp.set(ak, aw);
      }
      break;
    }

    case FrameType::ForgetNode:
      break;

    default:
      return false;
  }

  if (doc["o"].is<const char*>()) {
    outFrame.has_lora_meta = true;
    copyBounded(outFrame.origin_cluster, sizeof(outFrame.origin_cluster), doc["o"] | "");
    copyBounded(outFrame.via_cluster, sizeof(outFrame.via_cluster), doc["g"] | "");
    outFrame.hops = doc["h"] | 0;
    outFrame.max_hops = doc["x"] | 3;
    outFrame.msg_id = doc["i"] | 0UL;
    if (outFrame.cluster_id[0] == '\0') {
      copyBounded(outFrame.cluster_id, sizeof(outFrame.cluster_id), outFrame.origin_cluster);
    }
  }

  return true;
}

}  // namespace meshcore
