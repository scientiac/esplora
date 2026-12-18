#include "GatewayApi.h"

#include <ArduinoJson.h>
#include <cmath>

namespace meshcore {

namespace {

const char* modeToStr(ControlMode m) {
  switch (m) {
    case ControlMode::Binary: return "binary";
    case ControlMode::Timed: return "timed";
    case ControlMode::Range: return "range";
    default: return "binary";
  }
}

bool parseModeStr(const char* s, ControlMode* outMode) {
  if (!s || !outMode) return false;
  if (strEqual(s, "binary")) {
    *outMode = ControlMode::Binary;
    return true;
  }
  if (strEqual(s, "timed")) {
    *outMode = ControlMode::Timed;
    return true;
  }
  if (strEqual(s, "range")) {
    *outMode = ControlMode::Range;
    return true;
  }
  return false;
}

const char* sourceToStr(SyncSource s) {
  switch (s) {
    case SyncSource::Local: return "local";
    case SyncSource::EspNow: return "espnow";
    case SyncSource::LoRa: return "lora";
    default: return "local";
  }
}

const char* commandResultStr(CommandResult r) {
  switch (r) {
    case CommandResult::Applied: return "applied";
    case CommandResult::Dispatched: return "dispatched";
    case CommandResult::QueuedPending: return "pending";
    case CommandResult::RejectedUnknownNode: return "unknown_node";
    case CommandResult::RejectedUnknownKey: return "unknown_key";
    case CommandResult::RejectedInvalidValue: return "invalid_value";
    case CommandResult::RejectedInvalidMode: return "invalid_mode";
    case CommandResult::RejectedStale: return "stale";
    case CommandResult::RejectedQueueFull: return "queue_full";
    default: return "error";
  }
}

ApiResponseMeta writeJsonResp(JsonDocument& doc, int status, char* outBuf, size_t outBufSize) {
  ApiResponseMeta meta;
  meta.http_status = status;
  if (!outBuf || outBufSize == 0) return meta;
  const size_t needed = measureJson(doc);
  if (needed + 1 > outBufSize) {
    meta.http_status = 500;
    copyBounded(outBuf, outBufSize, "{\"error\":\"response_overflow\"}");
    meta.body_len = std::strlen(outBuf);
    return meta;
  }
  meta.body_len = serializeJson(doc, outBuf, outBufSize);
  outBuf[meta.body_len] = '\0';
  return meta;
}

}  // namespace

ApiResponseMeta GatewayApi::buildStateJson(const MeshNodeEngine& engine,
                                         const LoRaHealthStatus& lora,
                                         uint32_t nowMs,
                                         uint32_t freeHeapBytes,
                                         uint32_t uptimeMs,
                                         char* outBuf,
                                         size_t outBufSize) {
  JsonDocument doc;
  const NodeConfig* cfg = engine.config();
  const StateTable& st = engine.state();

  doc["schema_version"] = kSchemaVersion;
  doc["gateway_id"] = cfg ? cfg->node_id : "";
  doc["cluster_id"] = cfg ? cfg->cluster_id : "";
  doc["uptime_ms"] = uptimeMs;
  doc["free_heap"] = freeHeapBytes;
  doc["clock"] = st.clock().current();
  doc["pending_count"] = st.pendingCount();

  JsonObject loraObj = doc["lora"].to<JsonObject>();
  loraObj["enabled"] = lora.enabled;
  loraObj["connected"] = lora.connected;
  loraObj["tx"] = lora.tx_count;
  loraObj["rx"] = lora.rx_count;
  loraObj["relay"] = lora.relay_count;
  loraObj["dedup_drops"] = lora.dedup_drops;
  loraObj["next_retry_ms"] = lora.next_retry_ms;

  JsonArray nodesArr = doc["nodes"].to<JsonArray>();
  for (size_t i = 0; i < kMaxNodes; ++i) {
    const NodeEntry* n = st.nodeAt(i);
    if (!n) continue;

    JsonObject nObj = nodesArr.add<JsonObject>();
    nObj["node_id"] = n->node_id;
    nObj["cluster_id"] = n->cluster_id;
    nObj["role"] = (n->role == NodeRole::Gateway) ? "gateway" : "edge";
    nObj["is_local"] = n->is_local;
    nObj["online"] = n->online;
    nObj["stale"] = n->stale;
    nObj["source"] = sourceToStr(n->source);
    nObj["hops"] = n->hops;
    nObj["age_ms"] = n->is_local ? 0UL : (nowMs - n->last_rx_ms);
    nObj["clock"] = n->node_stamp.clock;

    JsonArray sensArr = nObj["sensors"].to<JsonArray>();
    for (size_t s = 0; s < kMaxSensorsPerNode; ++s) {
      const SensorState& sen = n->sensors[s];
      if (!sen.in_use) continue;
      JsonObject sObj = sensArr.add<JsonObject>();
      sObj["key"] = sen.key;
      sObj["value"] = sen.value;
      sObj["clock"] = sen.stamp.clock;
      if (n->is_local) {
        const SensorSpec* spec = engine.hardware().findSensor(sen.key);
        if (spec) {
          const char* u = (spec->unit && spec->unit[0] != '\0')
                              ? spec->unit
                              : HardwareDriver::defaultUnitFor(spec->kind);
          if (u && u[0] != '\0') {
            sObj["unit"] = u;
          }
        }
      }
    }

    JsonArray ctrlArr = nObj["controls"].to<JsonArray>();
    for (size_t c = 0; c < kMaxControlsPerNode; ++c) {
      const ControlState& ctrl = n->controls[c];
      if (!ctrl.in_use) continue;
      JsonObject cObj = ctrlArr.add<JsonObject>();
      cObj["key"] = ctrl.key;
      cObj["capability"] = modeToStr(ctrl.capability);
      cObj["reported_mode"] = modeToStr(ctrl.reported_mode);
      cObj["reported_value"] = ctrl.reported_value;
      uint32_t remMs = ctrl.reported_remaining_ms;
      if (n->is_local) {
        remMs = engine.timers().remainingMs(ctrl.key, nowMs);
      }
      cObj["remaining_ms"] = remMs;
      cObj["max_duration_ms"] = ctrl.max_duration_ms;
      cObj["reported_clock"] = ctrl.reported_stamp.clock;

      const PendingCommand* pend = st.findPending(n->node_id, ctrl.key);
      cObj["has_pending"] = (pend != nullptr);
      if (pend) {
        cObj["pending_mode"] = modeToStr(pend->mode);
        cObj["pending_value"] = pend->value;
        cObj["pending_duration_ms"] = pend->duration_ms;
        cObj["pending_clock"] = pend->stamp.clock;
      } else {
        cObj["desired_mode"] = modeToStr(ctrl.desired_mode);
        cObj["desired_value"] = ctrl.desired_value;
        cObj["desired_clock"] = ctrl.desired_stamp.clock;
      }
    }
  }

  return writeJsonResp(doc, 200, outBuf, outBufSize);
}

ApiResponseMeta GatewayApi::handleCommandJson(MeshNodeEngine& engine,
                                            const char* body,
                                            size_t bodyLen,
                                            uint32_t nowMs,
                                            char* outBuf,
                                            size_t outBufSize) {
  JsonDocument req;
  if (!body || bodyLen == 0 || deserializeJson(req, body, bodyLen) != DeserializationError::Ok ||
      !req.is<JsonObject>()) {
    JsonDocument err;
    err["error"] = "invalid_json";
    return writeJsonResp(err, 400, outBuf, outBufSize);
  }

  const char* nodeId = req["node_id"] | "";
  const char* key = req["key"] | "";
  const char* modeStr = req["mode"] | "binary";
  if (nodeId[0] == '\0' || key[0] == '\0' || !req["value"].is<float>()) {
    JsonDocument err;
    err["error"] = "missing_fields";
    return writeJsonResp(err, 400, outBuf, outBufSize);
  }

  ControlMode mode = ControlMode::Binary;
  if (!parseModeStr(modeStr, &mode)) {
    JsonDocument err;
    err["error"] = "invalid_mode";
    return writeJsonResp(err, 400, outBuf, outBufSize);
  }

  const float value = req["value"].as<float>();
  const uint32_t durationMs = req["duration_ms"] | 0UL;

  const CommandResult res = engine.sendCommand(nodeId, key, mode, value, durationMs, nowMs);

  JsonDocument resp;
  resp["status"] = commandResultStr(res);
  resp["node_id"] = nodeId;
  resp["key"] = key;

  int httpStatus = 200;
  if (res == CommandResult::QueuedPending) {
    httpStatus = 202;
  } else if (res == CommandResult::RejectedUnknownNode ||
             res == CommandResult::RejectedUnknownKey) {
    httpStatus = 404;
  } else if (res != CommandResult::Applied && res != CommandResult::Dispatched) {
    httpStatus = 400;
  }
  return writeJsonResp(resp, httpStatus, outBuf, outBufSize);
}

ApiResponseMeta GatewayApi::handleForgetJson(MeshNodeEngine& engine,
                                           const char* body,
                                           size_t bodyLen,
                                           char* outBuf,
                                           size_t outBufSize) {
  JsonDocument req;
  if (!body || bodyLen == 0 || deserializeJson(req, body, bodyLen) != DeserializationError::Ok ||
      !req.is<JsonObject>()) {
    JsonDocument err;
    err["error"] = "invalid_json";
    return writeJsonResp(err, 400, outBuf, outBufSize);
  }

  const char* nodeId = req["node_id"] | "";
  if (nodeId[0] == '\0') {
    JsonDocument err;
    err["error"] = "missing_node_id";
    return writeJsonResp(err, 400, outBuf, outBufSize);
  }

  if (!engine.forgetPeerNode(nodeId)) {
    JsonDocument err;
    err["error"] = "cannot_forget_online_or_unknown_node";
    return writeJsonResp(err, 400, outBuf, outBufSize);
  }

  JsonDocument resp;
  resp["status"] = "forgotten";
  resp["node_id"] = nodeId;
  return writeJsonResp(resp, 200, outBuf, outBufSize);
}

}  // namespace meshcore
