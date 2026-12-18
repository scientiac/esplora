#include "MeshNodeEngine.h"

namespace meshcore {

bool MeshNodeEngine::begin(const NodeConfig& cfg,
                           IGpioBackend& gpio,
                           ILocalTransport& localBus,
                           uint32_t nowMs,
                           uint64_t initialClock) {
  cfg_ = &cfg;
  gpio_ = &gpio;
  localBus_ = &localBus;
  currentLoopMs_ = nowMs;
  txLocalCount_ = 0;
  rxLocalCount_ = 0;

  ConfigValidationResult valRes;
  if (!hw_.begin(cfg, gpio, &valRes)) {
    faulted_ = true;
    return false;
  }

  if (!state_.initLocalNode(cfg.node_id, cfg.cluster_id, cfg.role, nowMs, initialClock)) {
    faulted_ = true;
    return false;
  }

  for (size_t i = 0; i < cfg.sensor_count; ++i) {
    state_.registerLocalSensor(cfg.sensors[i].key, cfg.sensors[i].deadband);
    lastSensorPollMs_[i] = nowMs - cfg.sensors[i].poll_ms;  // Poll promptly on first loop
  }

  for (size_t i = 0; i < cfg.control_count; ++i) {
    const ControlSpec& c = cfg.controls[i];
    state_.registerLocalControl(c.key, c.capability, c.safe_boot_value,
                                c.post_timer_value, c.max_duration_ms);
  }

  if (!localBus_->begin(cfg.wifi_channel, cfg.role == NodeRole::Gateway)) {
    faulted_ = true;
    return false;
  }

  faulted_ = false;
  lastHeartbeatMs_ = nowMs - cfg.heartbeat_ms;
  lastLocalRemoteHbMs_ = nowMs;
  hasSentLocalRemoteHb_ = false;
  lastSweepMs_ = nowMs;
  pendingSnapshotEmit_ = true;
  return true;
}

void MeshNodeEngine::loop(uint32_t nowMs) {
  if (faulted_ || !cfg_) return;
  currentLoopMs_ = nowMs;

  drainLocalBus(nowMs);
  timers_.tick(nowMs, &MeshNodeEngine::onTimerExpireStatic, this);
  pollSensors(nowMs);

  if ((nowMs - lastHeartbeatMs_) >= cfg_->heartbeat_ms) {
    lastHeartbeatMs_ = nowMs;
    emitHeartbeat(nowMs);
  }

  if (pendingSnapshotEmit_) {
    pendingSnapshotEmit_ = false;
    emitInitialOrSnapshot(nowMs);
  }

  if ((nowMs - lastSweepMs_) >= 1000UL) {
    lastSweepMs_ = nowMs;
    state_.sweepReachability(nowMs, cfg_->local_timeout_ms, cfg_->remote_timeout_ms);
  }

  uint8_t peers = 0;
  if (state_.onlineNodeCount() > 0) {
    peers = static_cast<uint8_t>(state_.onlineNodeCount() - 1);
  }
  hw_.updateStatusLed(nowMs, faulted_, peers);
}

CommandResult MeshNodeEngine::sendCommand(const char* targetNodeId,
                                          const char* key,
                                          ControlMode mode,
                                          float value,
                                          uint32_t durationMs,
                                          uint32_t nowMs) {
  if (faulted_ || !cfg_) return CommandResult::RejectedUnknownNode;

  LamportStamp cmdStamp;
  bool isLocal = false;
  const CommandResult res = state_.issueControlCommand(
      targetNodeId, key, mode, value, durationMs, nowMs, &cmdStamp, &isLocal);

  if (res == CommandResult::Applied) {
    applyLocalControlAndReport(key, mode, value, durationMs, cmdStamp, nowMs, true);
    return res;
  }

  if (res == CommandResult::Dispatched) {
    const NodeEntry* target = state_.findNode(targetNodeId);
    DeltaFrame f;
    f.type = FrameType::ControlDesired;
    copyBounded(f.node_id, sizeof(f.node_id), targetNodeId);
    copyBounded(f.cluster_id, sizeof(f.cluster_id),
                target ? target->cluster_id : cfg_->cluster_id);
    copyBounded(f.key, sizeof(f.key), key);
    f.mode = mode;
    f.value = value;
    f.duration_ms = (mode == ControlMode::Timed) ? durationMs : 0;
    f.stamp = cmdStamp;

    if (!target || strEqual(target->cluster_id, cfg_->cluster_id)) {
      emitFrameLocal(f);
    }
    notifyRemoteBridge(f, nowMs);
  }
  return res;
}

bool MeshNodeEngine::forgetPeerNode(const char* nodeId) {
  if (faulted_ || !cfg_) return false;
  LamportStamp tombStamp;
  if (!state_.forgetNode(nodeId, &tombStamp)) {
    return false;
  }

  DeltaFrame f;
  f.type = FrameType::ForgetNode;
  copyBounded(f.node_id, sizeof(f.node_id), nodeId);
  copyBounded(f.cluster_id, sizeof(f.cluster_id), cfg_->cluster_id);
  f.stamp = tombStamp;
  emitFrameLocal(f);
  notifyRemoteBridge(f, currentLoopMs_);
  return true;
}

bool MeshNodeEngine::ingestExternalFrame(const DeltaFrame& frame,
                                         SyncSource source,
                                         uint32_t nowMs) {
  if (faulted_ || !cfg_) return false;
  if (strEqual(frame.node_id, cfg_->node_id) && frame.type != FrameType::ControlDesired) {
    return false;
  }

  switch (frame.type) {
    case FrameType::Heartbeat: {
      const NodeEntry* prev = state_.findNode(frame.node_id);
      const bool wasOfflineOrNew = (!prev || !prev->online);
      const DeltaMergeResult res = state_.mergeHeartbeat(
          frame.node_id, frame.cluster_id, frame.role, frame.stamp, source, frame.hops, nowMs);

      if (wasOfflineOrNew) {
        if (cfg_->role == NodeRole::Gateway) {
          flushPendingForNode(frame.node_id, nowMs);
        } else if (frame.role == NodeRole::Gateway &&
                   strEqual(frame.cluster_id, cfg_->cluster_id)) {
          // Gateway just appeared/recovered: share current snapshot with unchanged stamps.
          pendingSnapshotEmit_ = true;
        }
      }
      if (source == SyncSource::EspNow) {
        const uint32_t remoteHbInterval =
            (cfg_->remote_timeout_ms > 3000UL) ? (cfg_->remote_timeout_ms / 3UL) : cfg_->heartbeat_ms;
        NodeEntry* peer = state_.findNodeMutable(frame.node_id);
        const bool periodicRefresh =
            peer && strEqual(frame.cluster_id, cfg_->cluster_id) &&
            (nowMs - peer->last_remote_hb_ms) >= remoteHbInterval;
        if (res == DeltaMergeResult::Accepted || wasOfflineOrNew || periodicRefresh) {
          if (peer) peer->last_remote_hb_ms = nowMs;
          notifyRemoteBridge(frame, nowMs);
        }
      }
      return res == DeltaMergeResult::Accepted;
    }

    case FrameType::SensorDelta: {
      const DeltaMergeResult res = state_.mergeSensorDelta(
          frame.node_id, frame.cluster_id, frame.key, frame.value, frame.stamp, source,
          frame.hops, nowMs);
      if (res == DeltaMergeResult::Accepted && source == SyncSource::EspNow) {
        if (NodeEntry* peer = state_.findNodeMutable(frame.node_id)) {
          peer->last_remote_hb_ms = nowMs;
        }
        notifyRemoteBridge(frame, nowMs);
      }
      return res == DeltaMergeResult::Accepted;
    }

    case FrameType::ControlDesired: {
      bool applyLocal = false;
      const DeltaMergeResult res = state_.mergeControlDesired(
          frame.node_id, frame.cluster_id, frame.key, frame.mode, frame.value, frame.duration_ms,
          frame.stamp, source, frame.hops, nowMs, &applyLocal);
      if (res != DeltaMergeResult::Accepted) {
        return false;
      }

      if (applyLocal) {
        applyLocalControlAndReport(frame.key, frame.mode, frame.value, frame.duration_ms,
                                   frame.stamp, nowMs, false);
        return true;
      }

      // Gateway bridging between LoRa and local ESP-NOW cluster
      if (cfg_->role == NodeRole::Gateway) {
        if (source == SyncSource::LoRa && strEqual(frame.cluster_id, cfg_->cluster_id)) {
          emitFrameLocal(frame);
        } else if (source == SyncSource::EspNow) {
          notifyRemoteBridge(frame, nowMs);
        }
      }
      return true;
    }

    case FrameType::ControlReported: {
      const DeltaMergeResult res = state_.mergeControlReported(
          frame.node_id, frame.cluster_id, frame.key, frame.mode, frame.value,
          frame.remaining_ms, frame.stamp, frame.applied_stamp, source, frame.hops, nowMs);
      if (res == DeltaMergeResult::Accepted && source == SyncSource::EspNow) {
        if (NodeEntry* peer = state_.findNodeMutable(frame.node_id)) {
          peer->last_remote_hb_ms = nowMs;
        }
        notifyRemoteBridge(frame, nowMs);
      }
      return res == DeltaMergeResult::Accepted;
    }

    case FrameType::ForgetNode: {
      const DeltaMergeResult res = state_.mergeForget(frame.node_id, frame.stamp);
      if (res == DeltaMergeResult::Accepted && cfg_->role == NodeRole::Gateway) {
        if (source == SyncSource::LoRa) {
          emitFrameLocal(frame);
        } else if (source == SyncSource::EspNow) {
          notifyRemoteBridge(frame, nowMs);
        }
      }
      return res == DeltaMergeResult::Accepted;
    }

    default:
      return false;
  }
}

void MeshNodeEngine::pollSensors(uint32_t nowMs) {
  for (size_t i = 0; i < cfg_->sensor_count; ++i) {
    const SensorSpec& s = cfg_->sensors[i];
    if ((nowMs - lastSensorPollMs_[i]) < s.poll_ms) continue;
    lastSensorPollMs_[i] = nowMs;

    float val = 0.0f;
    if (!hw_.readSensor(s.key, &val)) continue;

    LamportStamp st;
    if (state_.updateLocalSensor(s.key, val, &st)) {
      DeltaFrame f;
      f.type = FrameType::SensorDelta;
      copyBounded(f.node_id, sizeof(f.node_id), cfg_->node_id);
      copyBounded(f.cluster_id, sizeof(f.cluster_id), cfg_->cluster_id);
      copyBounded(f.key, sizeof(f.key), s.key);
      f.value = val;
      f.stamp = st;
      emitFrameLocal(f);
      notifyRemoteBridge(f, nowMs);
    }
  }
}

void MeshNodeEngine::drainLocalBus(uint32_t nowMs) {
  uint8_t raw[kEspNowMaxPayload + 1];
  size_t len = 0;
  uint8_t budget = 16;
  while (budget-- > 0 && localBus_->pollReceive(raw, kEspNowMaxPayload, &len)) {
    ++rxLocalCount_;
    raw[len] = '\0';
    DeltaFrame frame;
    if (DeltaCodec::decode(reinterpret_cast<const char*>(raw), len, frame)) {
      ingestExternalFrame(frame, SyncSource::EspNow, nowMs);
    }
  }
}

void MeshNodeEngine::emitHeartbeat(uint32_t nowMs) {
  const NodeEntry* local = state_.localNode();
  if (!local) return;

  DeltaFrame f;
  f.type = FrameType::Heartbeat;
  copyBounded(f.node_id, sizeof(f.node_id), cfg_->node_id);
  copyBounded(f.cluster_id, sizeof(f.cluster_id), cfg_->cluster_id);
  f.role = cfg_->role;
  f.stamp = local->node_stamp;
  emitFrameLocal(f);

  const uint32_t remoteHbInterval =
      (cfg_->remote_timeout_ms > 3000UL) ? (cfg_->remote_timeout_ms / 3UL) : cfg_->heartbeat_ms;
  if (!hasSentLocalRemoteHb_ || (nowMs - lastLocalRemoteHbMs_) >= remoteHbInterval) {
    hasSentLocalRemoteHb_ = true;
    lastLocalRemoteHbMs_ = nowMs;
    notifyRemoteBridge(f, nowMs);
  }
}

void MeshNodeEngine::emitInitialOrSnapshot(uint32_t nowMs) {
  const NodeEntry* local = state_.localNode();
  if (!local) return;

  for (size_t i = 0; i < kMaxSensorsPerNode; ++i) {
    const SensorState& s = local->sensors[i];
    if (!s.in_use || !s.has_tx) continue;
    DeltaFrame f;
    f.type = FrameType::SensorDelta;
    copyBounded(f.node_id, sizeof(f.node_id), cfg_->node_id);
    copyBounded(f.cluster_id, sizeof(f.cluster_id), cfg_->cluster_id);
    copyBounded(f.key, sizeof(f.key), s.key);
    f.value = s.value;
    f.stamp = s.stamp;
    emitFrameLocal(f);
    notifyRemoteBridge(f, nowMs);
  }

  for (size_t i = 0; i < kMaxControlsPerNode; ++i) {
    const ControlState& c = local->controls[i];
    if (!c.in_use || c.reported_stamp.isZero()) continue;
    DeltaFrame f;
    f.type = FrameType::ControlReported;
    copyBounded(f.node_id, sizeof(f.node_id), cfg_->node_id);
    copyBounded(f.cluster_id, sizeof(f.cluster_id), cfg_->cluster_id);
    copyBounded(f.key, sizeof(f.key), c.key);
    f.mode = c.reported_mode;
    f.value = c.reported_value;
    f.remaining_ms = timers_.remainingMs(c.key, nowMs);
    f.stamp = c.reported_stamp;
    f.applied_stamp = c.applied_desired_stamp;
    emitFrameLocal(f);
    notifyRemoteBridge(f, nowMs);
  }
}

void MeshNodeEngine::flushPendingForNode(const char* nodeId, uint32_t nowMs) {
  const NodeEntry* target = state_.findNode(nodeId);
  if (!target || !target->online) return;

  for (size_t i = 0; i < kMaxPendingCommands; ++i) {
    const PendingCommand* p = state_.pendingAt(i);
    if (!p || !strEqual(p->target_node_id, nodeId)) continue;

    // Check if target already applied or has newer desired state (C-06)
    bool stale = false;
    for (size_t c = 0; c < kMaxControlsPerNode; ++c) {
      const ControlState& ctrl = target->controls[c];
      if (!ctrl.in_use || !strEqual(ctrl.key, p->control_key)) continue;
      if (ctrl.applied_desired_stamp >= p->stamp || ctrl.desired_stamp > p->stamp) {
        stale = true;
      }
      break;
    }
    if (stale) {
      state_.clearPending(p->target_node_id, p->control_key);
      continue;
    }

    DeltaFrame f;
    f.type = FrameType::ControlDesired;
    copyBounded(f.node_id, sizeof(f.node_id), p->target_node_id);
    copyBounded(f.cluster_id, sizeof(f.cluster_id), target->cluster_id);
    copyBounded(f.key, sizeof(f.key), p->control_key);
    f.mode = p->mode;
    f.value = p->value;
    f.duration_ms = p->duration_ms;
    f.stamp = p->stamp;

    if (strEqual(target->cluster_id, cfg_->cluster_id)) {
      emitFrameLocal(f);
    }
    notifyRemoteBridge(f, nowMs);
  }
}

bool MeshNodeEngine::applyLocalControlAndReport(const char* key,
                                                ControlMode mode,
                                                float value,
                                                uint32_t durationMs,
                                                const LamportStamp& appliedDesiredStamp,
                                                uint32_t nowMs,
                                                bool emitDesiredAlso) {
  const ControlSpec* spec = hw_.findControl(key);
  if (!spec) return false;

  float appliedVal = 0.0f;
  if (!hw_.applyControl(key, mode, value, &appliedVal)) {
    return false;
  }

  uint32_t remMs = 0;
  if (mode == ControlMode::Timed && durationMs > 0) {
    timers_.startOrReplace(key, durationMs, spec->post_timer_value, nowMs);
    remMs = durationMs;
  } else {
    timers_.cancel(key);
  }

  LamportStamp repStamp;
  state_.commitLocalControlApplied(key, mode, appliedVal, remMs, appliedDesiredStamp, &repStamp);

  if (emitDesiredAlso) {
    DeltaFrame df;
    df.type = FrameType::ControlDesired;
    copyBounded(df.node_id, sizeof(df.node_id), cfg_->node_id);
    copyBounded(df.cluster_id, sizeof(df.cluster_id), cfg_->cluster_id);
    copyBounded(df.key, sizeof(df.key), key);
    df.mode = mode;
    df.value = value;
    df.duration_ms = (mode == ControlMode::Timed) ? durationMs : 0;
    df.stamp = appliedDesiredStamp;
    emitFrameLocal(df);
    notifyRemoteBridge(df, nowMs);
  }

  DeltaFrame rf;
  rf.type = FrameType::ControlReported;
  copyBounded(rf.node_id, sizeof(rf.node_id), cfg_->node_id);
  copyBounded(rf.cluster_id, sizeof(rf.cluster_id), cfg_->cluster_id);
  copyBounded(rf.key, sizeof(rf.key), key);
  rf.mode = mode;
  rf.value = appliedVal;
  rf.remaining_ms = remMs;
  rf.stamp = repStamp;
  rf.applied_stamp = appliedDesiredStamp;
  emitFrameLocal(rf);
  notifyRemoteBridge(rf, nowMs);
  return true;
}

bool MeshNodeEngine::emitFrameLocal(const DeltaFrame& frame) {
  if (!localBus_) return false;
  char buf[kEspNowMaxPayload + 1];
  size_t len = 0;
  if (!DeltaCodec::encode(frame, buf, sizeof(buf), &len)) {
    return false;
  }
  if (localBus_->broadcast(reinterpret_cast<const uint8_t*>(buf), len)) {
    ++txLocalCount_;
    return true;
  }
  return false;
}

void MeshNodeEngine::notifyRemoteBridge(const DeltaFrame& frame, uint32_t nowMs) {
  if (remoteObserver_ && cfg_ && cfg_->role == NodeRole::Gateway) {
    remoteObserver_->onLocalDeltaToBridge(frame, nowMs);
  }
}

void MeshNodeEngine::onTimerExpireStatic(const char* controlKey, float postValue, void* ctx) {
  auto* self = static_cast<MeshNodeEngine*>(ctx);
  if (self) {
    self->onTimerExpire(controlKey, postValue, self->currentLoopMs_);
  }
}

void MeshNodeEngine::onTimerExpire(const char* controlKey, float postValue, uint32_t nowMs) {
  const ControlSpec* spec = hw_.findControl(controlKey);
  if (!spec) return;

  float appliedVal = 0.0f;
  hw_.applyControl(controlKey, spec->capability, postValue, &appliedVal);

  LamportStamp desStamp;
  LamportStamp repStamp;
  state_.commitLocalTimerExpired(controlKey, appliedVal, &desStamp, &repStamp);

  DeltaFrame df;
  df.type = FrameType::ControlDesired;
  copyBounded(df.node_id, sizeof(df.node_id), cfg_->node_id);
  copyBounded(df.cluster_id, sizeof(df.cluster_id), cfg_->cluster_id);
  copyBounded(df.key, sizeof(df.key), controlKey);
  df.mode = spec->capability;
  df.value = appliedVal;
  df.stamp = desStamp;
  emitFrameLocal(df);
  notifyRemoteBridge(df, nowMs);

  DeltaFrame rf;
  rf.type = FrameType::ControlReported;
  copyBounded(rf.node_id, sizeof(rf.node_id), cfg_->node_id);
  copyBounded(rf.cluster_id, sizeof(rf.cluster_id), cfg_->cluster_id);
  copyBounded(rf.key, sizeof(rf.key), controlKey);
  rf.mode = spec->capability;
  rf.value = appliedVal;
  rf.stamp = repStamp;
  rf.applied_stamp = desStamp;
  emitFrameLocal(rf);
  notifyRemoteBridge(rf, nowMs);
}

}  // namespace meshcore
