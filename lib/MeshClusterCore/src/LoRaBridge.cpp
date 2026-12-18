#include "LoRaBridge.h"

namespace meshcore {

void LoRaBridge::begin(MeshNodeEngine& engine, ILoRaTransport& transport, uint32_t nowMs) {
  engine_ = &engine;
  transport_ = &transport;

  const NodeConfig* cfg = engine.config();
  enabled_ = (cfg && cfg->role == NodeRole::Gateway && cfg->lora.enabled);
  wasConnected_ = false;
  backoffMs_ = kInitialBackoffMs;
  nextConnectAttemptMs_ = nowMs;
  disconnectSinceMs_ = nowMs;
  lastTxMs_ = nowMs;
  lastHealthCheckMs_ = nowMs;
  lastRecoverySnapshotMs_ = nowMs;
  hasSentRecoverySnapshot_ = false;
  txHead_ = txTail_ = txCount_ = 0;
  dedupCursor_ = 0;
  txCountTotal_ = rxCountTotal_ = relayCountTotal_ = dedupDrops_ = 0;

  for (size_t i = 0; i < kMaxLoRaDedup; ++i) {
    dedup_[i] = DedupKey{};
  }

  if (!enabled_) return;

  engine.setRemoteObserver(this);
  if (transport_->begin(cfg->lora)) {
    wasConnected_ = true;
    hasSentRecoverySnapshot_ = true;
    lastRecoverySnapshotMs_ = nowMs;
    enqueueClusterSnapshot(true, nowMs);
  } else {
    wasConnected_ = false;
    nextConnectAttemptMs_ = nowMs + backoffMs_;
  }
}

void LoRaBridge::loop(uint32_t nowMs) {
  if (!enabled_ || !engine_ || !transport_) return;
  const NodeConfig* cfg = engine_->config();
  if (!cfg) return;

  if (transport_->isConnected() && (nowMs - lastHealthCheckMs_) >= 2000UL) {
    lastHealthCheckMs_ = nowMs;
    if (!transport_->checkLinkHealthy()) {
      transport_->end();
    }
  }

  if (!transport_->isConnected()) {
    if (wasConnected_) {
      wasConnected_ = false;
      disconnectSinceMs_ = nowMs;
      backoffMs_ = kInitialBackoffMs;
      nextConnectAttemptMs_ = nowMs + backoffMs_;
    }

    if ((nowMs - disconnectSinceMs_) >= cfg->remote_timeout_ms) {
      engine_->stateMutable().markClusterNodesStale(cfg->cluster_id, true);
    }

    if (static_cast<int32_t>(nowMs - nextConnectAttemptMs_) >= 0) {
      if (transport_->begin(cfg->lora)) {
        wasConnected_ = true;
        backoffMs_ = kInitialBackoffMs;
        hasSentRecoverySnapshot_ = true;
        lastRecoverySnapshotMs_ = nowMs;
        enqueueClusterSnapshot(true, nowMs);
      } else {
        backoffMs_ = (backoffMs_ * 2 > kMaxBackoffMs) ? kMaxBackoffMs : (backoffMs_ * 2);
        nextConnectAttemptMs_ = nowMs + backoffMs_;
      }
    }
    return;
  }

  if (!wasConnected_) {
    wasConnected_ = true;
    backoffMs_ = kInitialBackoffMs;
    hasSentRecoverySnapshot_ = true;
    lastRecoverySnapshotMs_ = nowMs;
    enqueueClusterSnapshot(true, nowMs);
  }

  processRx(nowMs);
  processTx(nowMs);
}

void LoRaBridge::onLocalDeltaToBridge(const DeltaFrame& frame, uint32_t) {
  enqueueLocalOriginFrame(frame, 0);
}

void LoRaBridge::enqueueLocalOriginFrame(const DeltaFrame& frame, uint8_t hops) {
  if (!enabled_ || !engine_ || !transport_ || !transport_->isConnected()) return;
  const NodeConfig* cfg = engine_->config();
  if (!cfg) return;

  DeltaFrame out = frame;
  out.has_lora_meta = true;
  copyBounded(out.origin_cluster, sizeof(out.origin_cluster), cfg->cluster_id);
  copyBounded(out.via_cluster, sizeof(out.via_cluster), cfg->cluster_id);
  out.hops = hops;
  out.max_hops = 3;
  out.msg_id = nextMsgId();

  recordSeen(out.origin_cluster, out.msg_id);
  enqueueTx(out);
}

LoRaHealthStatus LoRaBridge::health(uint32_t nowMs) const {
  LoRaHealthStatus s;
  s.enabled = enabled_;
  s.connected = (enabled_ && transport_ && transport_->isConnected());
  s.tx_count = txCountTotal_;
  s.rx_count = rxCountTotal_;
  s.relay_count = relayCountTotal_;
  s.dedup_drops = dedupDrops_;
  if (enabled_ && !s.connected && static_cast<int32_t>(nextConnectAttemptMs_ - nowMs) > 0) {
    s.next_retry_ms = nextConnectAttemptMs_ - nowMs;
  }
  return s;
}

bool LoRaBridge::enqueueTx(const DeltaFrame& frame) {
  if (txCount_ >= kTxQueueSize) {
    // Drop oldest non-control or drop oldest to preserve bounded queue without stalling.
    txHead_ = (txHead_ + 1) % kTxQueueSize;
    --txCount_;
  }
  txQueue_[txTail_] = frame;
  txTail_ = (txTail_ + 1) % kTxQueueSize;
  ++txCount_;
  return true;
}

void LoRaBridge::processTx(uint32_t nowMs) {
  if (txCount_ == 0) return;
  if ((nowMs - lastTxMs_) < kMinTxIntervalMs) return;

  const DeltaFrame& f = txQueue_[txHead_];
  char buf[kLoRaMaxPayload + 1];
  size_t len = 0;
  if (DeltaCodec::encode(f, buf, sizeof(buf), &len)) {
    if (transport_->sendPacket(reinterpret_cast<const uint8_t*>(buf), len)) {
      ++txCountTotal_;
    }
  }
  txHead_ = (txHead_ + 1) % kTxQueueSize;
  --txCount_;
  lastTxMs_ = nowMs;
}

void LoRaBridge::processRx(uint32_t nowMs) {
  const NodeConfig* cfg = engine_->config();
  if (!cfg) return;

  uint8_t raw[kLoRaMaxPayload + 1];
  size_t len = 0;
  uint8_t budget = 8;
  while (budget-- > 0 && transport_->pollReceive(raw, kLoRaMaxPayload, &len)) {
    ++rxCountTotal_;
    raw[len] = '\0';
    DeltaFrame f;
    if (!DeltaCodec::decode(reinterpret_cast<const char*>(raw), len, f) || !f.has_lora_meta) {
      continue;
    }

    if (strEqual(f.origin_cluster, cfg->cluster_id) ||
        seenBefore(f.origin_cluster, f.msg_id)) {
      ++dedupDrops_;
      continue;
    }
    recordSeen(f.origin_cluster, f.msg_id);

    const NodeEntry* existing = engine_->state().findNode(f.node_id);
    const bool wasOfflineOrNew = (!existing || !existing->online);
    const bool peerSyncTrigger =
        (f.type == FrameType::Heartbeat && f.role == NodeRole::Gateway &&
         (wasOfflineOrNew || f.sync_req));

    const bool accepted = engine_->ingestExternalFrame(f, SyncSource::LoRa, nowMs);
    if (peerSyncTrigger &&
        (!hasSentRecoverySnapshot_ || (nowMs - lastRecoverySnapshotMs_) >= 5000UL)) {
      hasSentRecoverySnapshot_ = true;
      lastRecoverySnapshotMs_ = nowMs;
      enqueueClusterSnapshot(false, nowMs);
    }
    const bool relayHeartbeat =
        (f.type == FrameType::Heartbeat) &&
        (accepted || wasOfflineOrNew || f.sync_req ||
         (existing && existing->source == SyncSource::LoRa));
    if ((accepted || relayHeartbeat) && (f.hops + 1) < f.max_hops) {
      DeltaFrame relay = f;
      copyBounded(relay.via_cluster, sizeof(relay.via_cluster), cfg->cluster_id);
      relay.hops = static_cast<uint8_t>(f.hops + 1);
      if (enqueueTx(relay)) {
        ++relayCountTotal_;
      }
    }
  }
}

void LoRaBridge::enqueueClusterSnapshot(bool requestPeerSync, uint32_t) {
  if (!engine_) return;
  const NodeConfig* cfg = engine_->config();
  const StateTable& st = engine_->state();
  if (!cfg) return;

  for (size_t i = 0; i < kMaxNodes; ++i) {
    const NodeEntry* n = st.nodeAt(i);
    if (!n || !n->online) continue;

    uint8_t baseHops = 0;
    if (!strEqual(n->cluster_id, cfg->cluster_id)) {
      if (n->source != SyncSource::LoRa || (n->hops + 1) >= 3) continue;
      baseHops = static_cast<uint8_t>(n->hops + 1);
    }

    DeltaFrame hb;
    hb.type = FrameType::Heartbeat;
    copyBounded(hb.node_id, sizeof(hb.node_id), n->node_id);
    copyBounded(hb.cluster_id, sizeof(hb.cluster_id), n->cluster_id);
    hb.role = n->role;
    hb.stamp = n->node_stamp;
    hb.sync_req = requestPeerSync && n->is_local;
    enqueueLocalOriginFrame(hb, baseHops);

    for (size_t s = 0; s < kMaxSensorsPerNode; ++s) {
      const SensorState& sen = n->sensors[s];
      if (!sen.in_use || sen.stamp.isZero()) continue;
      DeltaFrame sf;
      sf.type = FrameType::SensorDelta;
      copyBounded(sf.node_id, sizeof(sf.node_id), n->node_id);
      copyBounded(sf.cluster_id, sizeof(sf.cluster_id), n->cluster_id);
      copyBounded(sf.key, sizeof(sf.key), sen.key);
      sf.value = sen.value;
      sf.stamp = sen.stamp;
      enqueueLocalOriginFrame(sf, baseHops);
    }

    for (size_t c = 0; c < kMaxControlsPerNode; ++c) {
      const ControlState& ctrl = n->controls[c];
      if (!ctrl.in_use) continue;
      if (!ctrl.desired_stamp.isZero() && ctrl.desired_stamp > ctrl.applied_desired_stamp) {
        DeltaFrame df;
        df.type = FrameType::ControlDesired;
        copyBounded(df.node_id, sizeof(df.node_id), n->node_id);
        copyBounded(df.cluster_id, sizeof(df.cluster_id), n->cluster_id);
        copyBounded(df.key, sizeof(df.key), ctrl.key);
        df.mode = ctrl.desired_mode;
        df.value = ctrl.desired_value;
        df.duration_ms = ctrl.desired_duration_ms;
        df.stamp = ctrl.desired_stamp;
        enqueueLocalOriginFrame(df, baseHops);
      }
      if (!ctrl.reported_stamp.isZero()) {
        DeltaFrame rf;
        rf.type = FrameType::ControlReported;
        copyBounded(rf.node_id, sizeof(rf.node_id), n->node_id);
        copyBounded(rf.cluster_id, sizeof(rf.cluster_id), n->cluster_id);
        copyBounded(rf.key, sizeof(rf.key), ctrl.key);
        rf.mode = ctrl.reported_mode;
        rf.value = ctrl.reported_value;
        rf.remaining_ms = ctrl.reported_remaining_ms;
        rf.stamp = ctrl.reported_stamp;
        rf.applied_stamp = ctrl.applied_desired_stamp;
        enqueueLocalOriginFrame(rf, baseHops);
      }
    }
  }
}

bool LoRaBridge::seenBefore(const char* originCluster, uint32_t msgId) const {
  for (size_t i = 0; i < kMaxLoRaDedup; ++i) {
    if (dedup_[i].in_use &&
        dedup_[i].msg_id == msgId &&
        strEqual(dedup_[i].origin_cluster, originCluster)) {
      return true;
    }
  }
  return false;
}

void LoRaBridge::recordSeen(const char* originCluster, uint32_t msgId) {
  dedup_[dedupCursor_].in_use = true;
  copyBounded(dedup_[dedupCursor_].origin_cluster,
              sizeof(dedup_[dedupCursor_].origin_cluster), originCluster);
  dedup_[dedupCursor_].msg_id = msgId;
  dedupCursor_ = (dedupCursor_ + 1) % kMaxLoRaDedup;
}

uint32_t LoRaBridge::nextMsgId() {
  uint32_t id = msgSeq_++;
  if (msgSeq_ == 0) msgSeq_ = 1;
  return id;
}

}  // namespace meshcore
