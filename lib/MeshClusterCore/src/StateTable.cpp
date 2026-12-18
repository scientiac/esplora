#include "StateTable.h"

#include <cmath>

namespace meshcore {

void StateTable::reset() {
  for (size_t i = 0; i < kMaxNodes; ++i) {
    nodes_[i] = NodeEntry{};
  }
  for (size_t i = 0; i < kMaxPendingCommands; ++i) {
    pending_[i] = PendingCommand{};
  }
  for (size_t i = 0; i < kMaxTombstones; ++i) {
    tombstones_[i] = ForgetTombstone{};
  }
  localIdx_ = -1;
  clock_ = LamportClock{};
}

bool StateTable::initLocalNode(const char* nodeId,
                               const char* clusterId,
                               NodeRole role,
                               uint32_t nowMs,
                               uint64_t initialClock) {
  if (!nodeId || nodeId[0] == '\0' || !clusterId || clusterId[0] == '\0') {
    return false;
  }
  reset();
  clock_ = LamportClock(nodeId, initialClock);

  NodeEntry& local = nodes_[0];
  local.in_use = true;
  local.is_local = true;
  copyBounded(local.node_id, sizeof(local.node_id), nodeId);
  copyBounded(local.cluster_id, sizeof(local.cluster_id), clusterId);
  local.role = role;
  local.online = true;
  local.stale = false;
  local.last_seen_ms = nowMs;
  local.last_rx_ms = nowMs;
  local.source = SyncSource::Local;
  local.hops = 0;
  local.node_stamp.set(initialClock, nodeId);
  localIdx_ = 0;
  return true;
}

bool StateTable::registerLocalSensor(const char* key, float deadband) {
  NodeEntry* local = localNodeMutable();
  if (!local || !key || key[0] == '\0' || deadband < 0.0f) {
    return false;
  }
  for (size_t i = 0; i < kMaxSensorsPerNode; ++i) {
    if (local->sensors[i].in_use && strEqual(local->sensors[i].key, key)) {
      local->sensors[i].deadband = deadband;
      return true;
    }
  }
  for (size_t i = 0; i < kMaxSensorsPerNode; ++i) {
    if (!local->sensors[i].in_use) {
      local->sensors[i] = SensorState{};
      local->sensors[i].in_use = true;
      copyBounded(local->sensors[i].key, sizeof(local->sensors[i].key), key);
      local->sensors[i].deadband = deadband;
      return true;
    }
  }
  return false;
}

bool StateTable::registerLocalControl(const char* key,
                                      ControlMode capability,
                                      float safeBootValue,
                                      float postTimerValue,
                                      uint32_t maxDurationMs) {
  NodeEntry* local = localNodeMutable();
  if (!local || !key || key[0] == '\0') {
    return false;
  }
  if (capability == ControlMode::Timed) {
    capability = ControlMode::Binary;
  }
  ControlState* slot = nullptr;
  for (size_t i = 0; i < kMaxControlsPerNode; ++i) {
    if (local->controls[i].in_use && strEqual(local->controls[i].key, key)) {
      slot = &local->controls[i];
      break;
    }
    if (!local->controls[i].in_use && !slot) {
      slot = &local->controls[i];
    }
  }
  if (!slot) {
    return false;
  }

  *slot = ControlState{};
  slot->in_use = true;
  copyBounded(slot->key, sizeof(slot->key), key);
  slot->capability = capability;
  slot->post_timer_value = postTimerValue;
  slot->max_duration_ms = maxDurationMs;

  const LamportStamp bootStamp = clock_.tick();
  slot->reported_mode = capability;
  slot->reported_value = safeBootValue;
  slot->reported_stamp = bootStamp;
  // desired_stamp stays 0 until an explicit command arrives so pending commands apply on boot.
  slot->desired_mode = capability;
  slot->desired_value = safeBootValue;
  local->node_stamp = bootStamp;
  return true;
}

const NodeEntry* StateTable::localNode() const {
  if (localIdx_ < 0 || localIdx_ >= static_cast<int>(kMaxNodes)) return nullptr;
  return nodes_[localIdx_].in_use ? &nodes_[localIdx_] : nullptr;
}

NodeEntry* StateTable::localNodeMutable() {
  if (localIdx_ < 0 || localIdx_ >= static_cast<int>(kMaxNodes)) return nullptr;
  return nodes_[localIdx_].in_use ? &nodes_[localIdx_] : nullptr;
}

const NodeEntry* StateTable::findNode(const char* nodeId) const {
  if (!nodeId || nodeId[0] == '\0') return nullptr;
  for (size_t i = 0; i < kMaxNodes; ++i) {
    if (nodes_[i].in_use && strEqual(nodes_[i].node_id, nodeId)) {
      return &nodes_[i];
    }
  }
  return nullptr;
}

NodeEntry* StateTable::findNodeMutable(const char* nodeId) {
  if (!nodeId || nodeId[0] == '\0') return nullptr;
  for (size_t i = 0; i < kMaxNodes; ++i) {
    if (nodes_[i].in_use && strEqual(nodes_[i].node_id, nodeId)) {
      return &nodes_[i];
    }
  }
  return nullptr;
}

size_t StateTable::nodeCount() const {
  size_t count = 0;
  for (size_t i = 0; i < kMaxNodes; ++i) {
    if (nodes_[i].in_use) ++count;
  }
  return count;
}

size_t StateTable::onlineNodeCount() const {
  size_t count = 0;
  for (size_t i = 0; i < kMaxNodes; ++i) {
    if (nodes_[i].in_use && nodes_[i].online) ++count;
  }
  return count;
}

const PendingCommand* StateTable::findPending(const char* nodeId, const char* key) const {
  if (!nodeId || !key) return nullptr;
  for (size_t i = 0; i < kMaxPendingCommands; ++i) {
    if (pending_[i].in_use &&
        strEqual(pending_[i].target_node_id, nodeId) &&
        strEqual(pending_[i].control_key, key)) {
      return &pending_[i];
    }
  }
  return nullptr;
}

size_t StateTable::pendingCount() const {
  size_t count = 0;
  for (size_t i = 0; i < kMaxPendingCommands; ++i) {
    if (pending_[i].in_use) ++count;
  }
  return count;
}

bool StateTable::updateLocalSensor(const char* key, float rawValue, LamportStamp* outStamp) {
  NodeEntry* local = localNodeMutable();
  if (!local || !key || !std::isfinite(rawValue)) return false;

  for (size_t i = 0; i < kMaxSensorsPerNode; ++i) {
    SensorState& s = local->sensors[i];
    if (!s.in_use || !strEqual(s.key, key)) continue;

    if (!s.has_tx || std::fabs(rawValue - s.last_tx_value) >= s.deadband) {
      s.value = rawValue;
      s.last_tx_value = rawValue;
      s.has_tx = true;
      s.stamp = clock_.tick();
      local->node_stamp = s.stamp;
      if (outStamp) *outStamp = s.stamp;
      return true;
    }
    return false;
  }
  return false;
}

bool StateTable::validateCommand(const ControlState& ctrl,
                                 ControlMode mode,
                                 float value,
                                 uint32_t durationMs,
                                 float* normalizedValue) {
  if (!std::isfinite(value)) return false;

  float norm = value;
  switch (mode) {
    case ControlMode::Binary:
      if (std::fabs(value - 0.0f) < 1e-4f) {
        norm = 0.0f;
      } else if (std::fabs(value - 1.0f) < 1e-4f) {
        norm = 1.0f;
      } else {
        return false;
      }
      break;

    case ControlMode::Range:
      if (ctrl.capability != ControlMode::Range) {
        return false;
      }
      if (value < 0.0f || value > 100.0f) {
        return false;
      }
      norm = value;
      break;

    case ControlMode::Timed:
      if (durationMs == 0 || (ctrl.max_duration_ms > 0 && durationMs > ctrl.max_duration_ms)) {
        return false;
      }
      if (ctrl.capability == ControlMode::Binary) {
        if (std::fabs(value - 1.0f) < 1e-4f) {
          norm = 1.0f;
        } else if (std::fabs(value - 0.0f) < 1e-4f) {
          norm = 0.0f;
        } else {
          return false;
        }
      } else {
        if (value < 0.0f || value > 100.0f) {
          return false;
        }
        norm = value;
      }
      break;

    default:
      return false;
  }

  if (normalizedValue) *normalizedValue = norm;
  return true;
}

CommandResult StateTable::issueControlCommand(const char* targetNodeId,
                                            const char* key,
                                            ControlMode mode,
                                            float value,
                                            uint32_t durationMs,
                                            uint32_t nowMs,
                                            LamportStamp* outStamp,
                                            bool* outIsLocal) {
  NodeEntry* target = findNodeMutable(targetNodeId);
  if (!target) {
    return CommandResult::RejectedUnknownNode;
  }

  ControlState* ctrl = nullptr;
  for (size_t i = 0; i < kMaxControlsPerNode; ++i) {
    if (target->controls[i].in_use && strEqual(target->controls[i].key, key)) {
      ctrl = &target->controls[i];
      break;
    }
  }
  if (!ctrl) {
    return CommandResult::RejectedUnknownKey;
  }

  float normVal = 0.0f;
  if (!validateCommand(*ctrl, mode, value, durationMs, &normVal)) {
    if (mode != ControlMode::Binary && mode != ControlMode::Timed && mode != ControlMode::Range) {
      return CommandResult::RejectedInvalidMode;
    }
    if (mode == ControlMode::Range && ctrl->capability != ControlMode::Range) {
      return CommandResult::RejectedInvalidMode;
    }
    return CommandResult::RejectedInvalidValue;
  }

  const LamportStamp cmdStamp = clock_.tick();
  if (outStamp) *outStamp = cmdStamp;
  if (outIsLocal) *outIsLocal = target->is_local;

  if (target->is_local) {
    ctrl->desired_mode = mode;
    ctrl->desired_value = normVal;
    ctrl->desired_duration_ms = (mode == ControlMode::Timed) ? durationMs : 0;
    ctrl->desired_stamp = cmdStamp;
    target->node_stamp = cmdStamp;
    return CommandResult::Applied;
  }

  if (!target->online) {
    if (!upsertPending(targetNodeId, key, mode, normVal,
                       (mode == ControlMode::Timed) ? durationMs : 0,
                       cmdStamp, nowMs)) {
      return CommandResult::RejectedQueueFull;
    }
    ctrl->desired_mode = mode;
    ctrl->desired_value = normVal;
    ctrl->desired_duration_ms = (mode == ControlMode::Timed) ? durationMs : 0;
    ctrl->desired_stamp = cmdStamp;
    return CommandResult::QueuedPending;
  }

  // Online remote target: update desired state and dispatch immediately.
  ctrl->desired_mode = mode;
  ctrl->desired_value = normVal;
  ctrl->desired_duration_ms = (mode == ControlMode::Timed) ? durationMs : 0;
  ctrl->desired_stamp = cmdStamp;
  return CommandResult::Dispatched;
}

bool StateTable::commitLocalControlApplied(const char* key,
                                           ControlMode activeMode,
                                           float reportedValue,
                                           uint32_t remainingMs,
                                           const LamportStamp& appliedDesiredStamp,
                                           LamportStamp* outReportedStamp) {
  NodeEntry* local = localNodeMutable();
  if (!local || !key) return false;

  for (size_t i = 0; i < kMaxControlsPerNode; ++i) {
    ControlState& ctrl = local->controls[i];
    if (!ctrl.in_use || !strEqual(ctrl.key, key)) continue;

    const LamportStamp repStamp = clock_.tick();
    ctrl.reported_mode = activeMode;
    ctrl.reported_value = reportedValue;
    ctrl.reported_remaining_ms = remainingMs;
    ctrl.reported_stamp = repStamp;
    if (appliedDesiredStamp > ctrl.applied_desired_stamp) {
      ctrl.applied_desired_stamp = appliedDesiredStamp;
    }
    local->node_stamp = repStamp;
    if (outReportedStamp) *outReportedStamp = repStamp;
    return true;
  }
  return false;
}

bool StateTable::commitLocalTimerExpired(const char* key,
                                         float postValue,
                                         LamportStamp* outDesiredStamp,
                                         LamportStamp* outReportedStamp) {
  NodeEntry* local = localNodeMutable();
  if (!local || !key) return false;

  for (size_t i = 0; i < kMaxControlsPerNode; ++i) {
    ControlState& ctrl = local->controls[i];
    if (!ctrl.in_use || !strEqual(ctrl.key, key)) continue;

    const LamportStamp stamp = clock_.tick();
    ctrl.desired_mode = ctrl.capability;
    ctrl.desired_value = postValue;
    ctrl.desired_duration_ms = 0;
    ctrl.desired_stamp = stamp;

    ctrl.applied_desired_stamp = stamp;
    ctrl.reported_mode = ctrl.capability;
    ctrl.reported_value = postValue;
    ctrl.reported_remaining_ms = 0;
    ctrl.reported_stamp = stamp;

    local->node_stamp = stamp;
    if (outDesiredStamp) *outDesiredStamp = stamp;
    if (outReportedStamp) *outReportedStamp = stamp;
    return true;
  }
  return false;
}

DeltaMergeResult StateTable::mergeHeartbeat(const char* nodeId,
                                            const char* clusterId,
                                            NodeRole role,
                                            const LamportStamp& stamp,
                                            SyncSource source,
                                            uint8_t hops,
                                            uint32_t nowMs) {
  if (!nodeId || nodeId[0] == '\0' || !clusterId || clusterId[0] == '\0') {
    return DeltaMergeResult::DiscardedInvalid;
  }
  if (localNode() && strEqual(localNode()->node_id, nodeId)) {
    return DeltaMergeResult::DiscardedDuplicateOrStale;
  }
  if (isTombstoned(nodeId, stamp)) {
    return DeltaMergeResult::DiscardedDuplicateOrStale;
  }
  if (stamp > LamportStamp{}) {
    clearTombstone(nodeId);
  }

  NodeEntry* node = findOrCreateNode(nodeId, clusterId, source, hops, nowMs);
  if (!node) return DeltaMergeResult::TableFull;

  node->role = role;
  node->online = true;
  node->stale = false;
  node->last_seen_ms = nowMs;
  node->last_rx_ms = nowMs;
  node->source = source;
  node->hops = hops;
  copyBounded(node->cluster_id, sizeof(node->cluster_id), clusterId);

  if (stamp > node->node_stamp) {
    node->node_stamp = stamp;
    clock_.observe(stamp.clock);
    return DeltaMergeResult::Accepted;
  }
  // Heartbeat refreshes liveness even without a newer state clock,
  // but returns DiscardedDuplicateOrStale so it is not re-flooded unless newer.
  return DeltaMergeResult::DiscardedDuplicateOrStale;
}

DeltaMergeResult StateTable::mergeSensorDelta(const char* nodeId,
                                              const char* clusterId,
                                              const char* key,
                                              float value,
                                              const LamportStamp& stamp,
                                              SyncSource source,
                                              uint8_t hops,
                                              uint32_t nowMs) {
  if (!nodeId || !clusterId || !key || nodeId[0] == '\0' || key[0] == '\0' ||
      !std::isfinite(value) || stamp.isZero()) {
    return DeltaMergeResult::DiscardedInvalid;
  }
  if (localNode() && strEqual(localNode()->node_id, nodeId)) {
    // Never let peers overwrite local node's own sensor reading.
    return DeltaMergeResult::DiscardedDuplicateOrStale;
  }
  if (isTombstoned(nodeId, stamp)) {
    return DeltaMergeResult::DiscardedDuplicateOrStale;
  }

  NodeEntry* node = findOrCreateNode(nodeId, clusterId, source, hops, nowMs);
  if (!node) return DeltaMergeResult::TableFull;

  SensorState* s = findOrCreateSensor(*node, key);
  if (!s) return DeltaMergeResult::TableFull;

  if (!(stamp > s->stamp)) {
    return DeltaMergeResult::DiscardedDuplicateOrStale;
  }

  clearTombstone(nodeId);
  s->value = value;
  s->stamp = stamp;
  if (stamp > node->node_stamp) {
    node->node_stamp = stamp;
  }
  node->online = true;
  node->stale = false;
  node->last_seen_ms = nowMs;
  node->last_rx_ms = nowMs;
  node->source = source;
  node->hops = hops;
  clock_.observe(stamp.clock);
  return DeltaMergeResult::Accepted;
}

DeltaMergeResult StateTable::mergeControlDesired(const char* targetNodeId,
                                                 const char* clusterId,
                                                 const char* key,
                                                 ControlMode mode,
                                                 float value,
                                                 uint32_t durationMs,
                                                 const LamportStamp& stamp,
                                                 SyncSource source,
                                                 uint8_t hops,
                                                 uint32_t nowMs,
                                                 bool* outApplyLocal) {
  if (outApplyLocal) *outApplyLocal = false;
  if (!targetNodeId || !key || targetNodeId[0] == '\0' || key[0] == '\0' ||
      !std::isfinite(value) || stamp.isZero()) {
    return DeltaMergeResult::DiscardedInvalid;
  }

  NodeEntry* local = localNodeMutable();
  const bool targetingLocal = (local && strEqual(local->node_id, targetNodeId));

  if (targetingLocal) {
    ControlState* ctrl = nullptr;
    for (size_t i = 0; i < kMaxControlsPerNode; ++i) {
      if (local->controls[i].in_use && strEqual(local->controls[i].key, key)) {
        ctrl = &local->controls[i];
        break;
      }
    }
    if (!ctrl) {
      // Undeclared key on local node: reject safely, never mutate hardware.
      return DeltaMergeResult::DiscardedInvalid;
    }

    float normVal = 0.0f;
    if (!validateCommand(*ctrl, mode, value, durationMs, &normVal)) {
      return DeltaMergeResult::DiscardedInvalid;
    }

    if (!(stamp > ctrl->desired_stamp)) {
      return DeltaMergeResult::DiscardedDuplicateOrStale;
    }

    ctrl->desired_mode = mode;
    ctrl->desired_value = normVal;
    ctrl->desired_duration_ms = (mode == ControlMode::Timed) ? durationMs : 0;
    ctrl->desired_stamp = stamp;
    if (stamp > local->node_stamp) {
      local->node_stamp = stamp;
    }
    clock_.observe(stamp.clock);
    if (outApplyLocal) *outApplyLocal = true;
    return DeltaMergeResult::Accepted;
  }

  if (isTombstoned(targetNodeId, stamp)) {
    return DeltaMergeResult::DiscardedDuplicateOrStale;
  }

  const char* effectiveCluster = (clusterId && clusterId[0] != '\0') ? clusterId : "";
  NodeEntry* node = findOrCreateNode(targetNodeId, effectiveCluster, source, hops, nowMs);
  if (!node) return DeltaMergeResult::TableFull;

  ControlMode cap = (mode == ControlMode::Range) ? ControlMode::Range : ControlMode::Binary;
  ControlState* ctrl = findOrCreateControl(*node, key, cap);
  if (!ctrl) return DeltaMergeResult::TableFull;

  if (!(stamp > ctrl->desired_stamp)) {
    return DeltaMergeResult::DiscardedDuplicateOrStale;
  }

  ctrl->desired_mode = mode;
  ctrl->desired_value = value;
  ctrl->desired_duration_ms = (mode == ControlMode::Timed) ? durationMs : 0;
  ctrl->desired_stamp = stamp;
  if (mode == ControlMode::Range) {
    ctrl->capability = ControlMode::Range;
  }
  if (stamp > node->node_stamp) {
    node->node_stamp = stamp;
  }
  node->last_rx_ms = nowMs;
  clock_.observe(stamp.clock);

  reconcilePending(targetNodeId, key, ctrl->desired_stamp, ctrl->applied_desired_stamp);
  return DeltaMergeResult::Accepted;
}

DeltaMergeResult StateTable::mergeControlReported(const char* nodeId,
                                                  const char* clusterId,
                                                  const char* key,
                                                  ControlMode reportedMode,
                                                  float reportedValue,
                                                  uint32_t remainingMs,
                                                  const LamportStamp& reportedStamp,
                                                  const LamportStamp& appliedDesiredStamp,
                                                  SyncSource source,
                                                  uint8_t hops,
                                                  uint32_t nowMs) {
  if (!nodeId || !clusterId || !key || nodeId[0] == '\0' || key[0] == '\0' ||
      !std::isfinite(reportedValue) || reportedStamp.isZero()) {
    return DeltaMergeResult::DiscardedInvalid;
  }
  if (localNode() && strEqual(localNode()->node_id, nodeId)) {
    return DeltaMergeResult::DiscardedDuplicateOrStale;
  }
  if (isTombstoned(nodeId, reportedStamp)) {
    return DeltaMergeResult::DiscardedDuplicateOrStale;
  }

  NodeEntry* node = findOrCreateNode(nodeId, clusterId, source, hops, nowMs);
  if (!node) return DeltaMergeResult::TableFull;

  ControlMode cap = (reportedMode == ControlMode::Range) ? ControlMode::Range : ControlMode::Binary;
  ControlState* ctrl = findOrCreateControl(*node, key, cap);
  if (!ctrl) return DeltaMergeResult::TableFull;

  if (!(reportedStamp > ctrl->reported_stamp)) {
    return DeltaMergeResult::DiscardedDuplicateOrStale;
  }

  clearTombstone(nodeId);
  ctrl->reported_mode = reportedMode;
  ctrl->reported_value = reportedValue;
  ctrl->reported_remaining_ms = remainingMs;
  ctrl->reported_stamp = reportedStamp;
  if (reportedMode == ControlMode::Range) {
    ctrl->capability = ControlMode::Range;
  }
  if (appliedDesiredStamp > ctrl->applied_desired_stamp) {
    ctrl->applied_desired_stamp = appliedDesiredStamp;
  }
  if (reportedStamp > node->node_stamp) {
    node->node_stamp = reportedStamp;
  }
  node->online = true;
  node->stale = false;
  node->last_seen_ms = nowMs;
  node->last_rx_ms = nowMs;
  node->source = source;
  node->hops = hops;
  clock_.observe(reportedStamp.clock);

  reconcilePending(nodeId, key, ctrl->desired_stamp, ctrl->applied_desired_stamp);
  return DeltaMergeResult::Accepted;
}

void StateTable::sweepReachability(uint32_t nowMs,
                                   uint32_t localTimeoutMs,
                                   uint32_t remoteTimeoutMs) {
  for (size_t i = 0; i < kMaxNodes; ++i) {
    NodeEntry& n = nodes_[i];
    if (!n.in_use || n.is_local) continue;

    const uint32_t timeout = (n.source == SyncSource::LoRa) ? remoteTimeoutMs : localTimeoutMs;
    const uint32_t elapsed = nowMs - n.last_seen_ms;
    if (n.online && elapsed >= timeout) {
      n.online = false;
      if (n.source == SyncSource::LoRa) {
        n.stale = true;
      }
    }
  }
}

void StateTable::markClusterNodesStale(const char* localClusterId, bool markOffline) {
  for (size_t i = 0; i < kMaxNodes; ++i) {
    NodeEntry& n = nodes_[i];
    if (!n.in_use || n.is_local) continue;
    if (!strEqual(n.cluster_id, localClusterId) && n.source == SyncSource::LoRa) {
      n.stale = true;
      if (markOffline) {
        n.online = false;
      }
    }
  }
}

bool StateTable::forgetNode(const char* nodeId, LamportStamp* outTombstoneStamp) {
  NodeEntry* target = findNodeMutable(nodeId);
  if (!target || target->is_local || target->online) {
    return false;
  }

  const LamportStamp stamp = clock_.tick();
  recordTombstone(nodeId, stamp);
  if (outTombstoneStamp) *outTombstoneStamp = stamp;

  *target = NodeEntry{};
  for (size_t i = 0; i < kMaxPendingCommands; ++i) {
    if (pending_[i].in_use && strEqual(pending_[i].target_node_id, nodeId)) {
      pending_[i] = PendingCommand{};
    }
  }
  return true;
}

DeltaMergeResult StateTable::mergeForget(const char* nodeId, const LamportStamp& stamp) {
  if (!nodeId || nodeId[0] == '\0' || stamp.isZero()) {
    return DeltaMergeResult::DiscardedInvalid;
  }
  if (localNode() && strEqual(localNode()->node_id, nodeId)) {
    return DeltaMergeResult::DiscardedDuplicateOrStale;
  }
  for (size_t i = 0; i < kMaxTombstones; ++i) {
    if (tombstones_[i].in_use && strEqual(tombstones_[i].node_id, nodeId)) {
      if (!(stamp > tombstones_[i].stamp)) {
        return DeltaMergeResult::DiscardedDuplicateOrStale;
      }
    }
  }

  NodeEntry* existing = findNodeMutable(nodeId);
  if (existing) {
    if (existing->online && !(stamp > existing->node_stamp)) {
      return DeltaMergeResult::DiscardedDuplicateOrStale;
    }
    *existing = NodeEntry{};
  }
  for (size_t i = 0; i < kMaxPendingCommands; ++i) {
    if (pending_[i].in_use && strEqual(pending_[i].target_node_id, nodeId)) {
      pending_[i] = PendingCommand{};
    }
  }

  recordTombstone(nodeId, stamp);
  clock_.observe(stamp.clock);
  return DeltaMergeResult::Accepted;
}

bool StateTable::clearPending(const char* nodeId, const char* key) {
  if (!nodeId || !key) return false;
  for (size_t i = 0; i < kMaxPendingCommands; ++i) {
    if (pending_[i].in_use &&
        strEqual(pending_[i].target_node_id, nodeId) &&
        strEqual(pending_[i].control_key, key)) {
      pending_[i] = PendingCommand{};
      return true;
    }
  }
  return false;
}

NodeEntry* StateTable::findOrCreateNode(const char* nodeId,
                                        const char* clusterId,
                                        SyncSource source,
                                        uint8_t hops,
                                        uint32_t nowMs) {
  NodeEntry* existing = findNodeMutable(nodeId);
  if (existing) return existing;

  for (size_t i = 0; i < kMaxNodes; ++i) {
    if (!nodes_[i].in_use) {
      NodeEntry& n = nodes_[i];
      n = NodeEntry{};
      n.in_use = true;
      n.is_local = false;
      copyBounded(n.node_id, sizeof(n.node_id), nodeId);
      copyBounded(n.cluster_id, sizeof(n.cluster_id), clusterId);
      n.online = true;
      n.stale = false;
      n.last_seen_ms = nowMs;
      n.last_rx_ms = nowMs;
      n.source = source;
      n.hops = hops;
      return &n;
    }
  }
  return nullptr;
}

SensorState* StateTable::findOrCreateSensor(NodeEntry& node, const char* key) {
  for (size_t i = 0; i < kMaxSensorsPerNode; ++i) {
    if (node.sensors[i].in_use && strEqual(node.sensors[i].key, key)) {
      return &node.sensors[i];
    }
  }
  for (size_t i = 0; i < kMaxSensorsPerNode; ++i) {
    if (!node.sensors[i].in_use) {
      node.sensors[i] = SensorState{};
      node.sensors[i].in_use = true;
      copyBounded(node.sensors[i].key, sizeof(node.sensors[i].key), key);
      return &node.sensors[i];
    }
  }
  return nullptr;
}

ControlState* StateTable::findOrCreateControl(NodeEntry& node,
                                              const char* key,
                                              ControlMode defaultCap) {
  for (size_t i = 0; i < kMaxControlsPerNode; ++i) {
    if (node.controls[i].in_use && strEqual(node.controls[i].key, key)) {
      return &node.controls[i];
    }
  }
  for (size_t i = 0; i < kMaxControlsPerNode; ++i) {
    if (!node.controls[i].in_use) {
      node.controls[i] = ControlState{};
      node.controls[i].in_use = true;
      node.controls[i].capability = defaultCap;
      copyBounded(node.controls[i].key, sizeof(node.controls[i].key), key);
      return &node.controls[i];
    }
  }
  return nullptr;
}

bool StateTable::isTombstoned(const char* nodeId, const LamportStamp& incomingStamp) const {
  for (size_t i = 0; i < kMaxTombstones; ++i) {
    if (tombstones_[i].in_use && strEqual(tombstones_[i].node_id, nodeId)) {
      return !(incomingStamp > tombstones_[i].stamp);
    }
  }
  return false;
}

void StateTable::clearTombstone(const char* nodeId) {
  for (size_t i = 0; i < kMaxTombstones; ++i) {
    if (tombstones_[i].in_use && strEqual(tombstones_[i].node_id, nodeId)) {
      tombstones_[i] = ForgetTombstone{};
    }
  }
}

void StateTable::recordTombstone(const char* nodeId, const LamportStamp& stamp) {
  int freeIdx = -1;
  int oldestIdx = 0;
  for (size_t i = 0; i < kMaxTombstones; ++i) {
    if (tombstones_[i].in_use && strEqual(tombstones_[i].node_id, nodeId)) {
      if (stamp > tombstones_[i].stamp) {
        tombstones_[i].stamp = stamp;
      }
      return;
    }
    if (!tombstones_[i].in_use && freeIdx < 0) {
      freeIdx = static_cast<int>(i);
    }
    if (tombstones_[i].in_use && tombstones_[i].stamp < tombstones_[oldestIdx].stamp) {
      oldestIdx = static_cast<int>(i);
    }
  }
  const int idx = (freeIdx >= 0) ? freeIdx : oldestIdx;
  tombstones_[idx].in_use = true;
  copyBounded(tombstones_[idx].node_id, sizeof(tombstones_[idx].node_id), nodeId);
  tombstones_[idx].stamp = stamp;
}

void StateTable::reconcilePending(const char* nodeId,
                                  const char* key,
                                  const LamportStamp& desiredStamp,
                                  const LamportStamp& appliedDesiredStamp) {
  for (size_t i = 0; i < kMaxPendingCommands; ++i) {
    PendingCommand& p = pending_[i];
    if (!p.in_use || !strEqual(p.target_node_id, nodeId) || !strEqual(p.control_key, key)) {
      continue;
    }
    // Clear if a newer authoritative desired state arrived (C-06) OR if our pending was applied (C-05).
    if (desiredStamp > p.stamp || appliedDesiredStamp >= p.stamp) {
      p = PendingCommand{};
    }
  }
}

bool StateTable::upsertPending(const char* nodeId,
                               const char* key,
                               ControlMode mode,
                               float value,
                               uint32_t durationMs,
                               const LamportStamp& stamp,
                               uint32_t nowMs) {
  int freeIdx = -1;
  for (size_t i = 0; i < kMaxPendingCommands; ++i) {
    if (pending_[i].in_use &&
        strEqual(pending_[i].target_node_id, nodeId) &&
        strEqual(pending_[i].control_key, key)) {
      if (stamp > pending_[i].stamp) {
        pending_[i].mode = mode;
        pending_[i].value = value;
        pending_[i].duration_ms = durationMs;
        pending_[i].stamp = stamp;
        pending_[i].created_ms = nowMs;
      }
      return true;
    }
    if (!pending_[i].in_use && freeIdx < 0) {
      freeIdx = static_cast<int>(i);
    }
  }
  if (freeIdx < 0) return false;

  PendingCommand& p = pending_[freeIdx];
  p.in_use = true;
  copyBounded(p.target_node_id, sizeof(p.target_node_id), nodeId);
  copyBounded(p.control_key, sizeof(p.control_key), key);
  p.mode = mode;
  p.value = value;
  p.duration_ms = durationMs;
  p.stamp = stamp;
  p.created_ms = nowMs;
  return true;
}

}  // namespace meshcore
