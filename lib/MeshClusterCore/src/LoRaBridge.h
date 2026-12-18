#pragma once

#include <cstdint>
#include "DeltaCodec.h"
#include "GatewayApi.h"
#include "LoRaTransport.h"
#include "MeshNodeEngine.h"

namespace meshcore {

class LoRaBridge : public IRemoteSyncObserver {
 public:
  static constexpr size_t kTxQueueSize = 48;
  static constexpr uint32_t kInitialBackoffMs = 2000;
  static constexpr uint32_t kMaxBackoffMs = 30000;
  static constexpr uint32_t kMinTxIntervalMs = 50;

  void begin(MeshNodeEngine& engine, ILoRaTransport& transport, uint32_t nowMs);
  void loop(uint32_t nowMs);

  void onLocalDeltaToBridge(const DeltaFrame& frame, uint32_t nowMs) override;

  LoRaHealthStatus health(uint32_t nowMs) const;

 private:
  struct DedupKey {
    bool in_use = false;
    char origin_cluster[kMaxIdLen] = {0};
    uint32_t msg_id = 0;
  };

  bool enqueueTx(const DeltaFrame& frame);
  void enqueueLocalOriginFrame(const DeltaFrame& frame, uint8_t hops);
  void processRx(uint32_t nowMs);
  void processTx(uint32_t nowMs);
  void enqueueClusterSnapshot(bool requestPeerSync, uint32_t nowMs);

  bool seenBefore(const char* originCluster, uint32_t msgId) const;
  void recordSeen(const char* originCluster, uint32_t msgId);
  uint32_t nextMsgId();

  MeshNodeEngine* engine_ = nullptr;
  ILoRaTransport* transport_ = nullptr;

  bool enabled_ = false;
  bool wasConnected_ = false;
  uint32_t backoffMs_ = kInitialBackoffMs;
  uint32_t nextConnectAttemptMs_ = 0;
  uint32_t disconnectSinceMs_ = 0;
  uint32_t lastTxMs_ = 0;
  uint32_t lastHealthCheckMs_ = 0;
  uint32_t lastRecoverySnapshotMs_ = 0;
  bool hasSentRecoverySnapshot_ = false;
  uint32_t msgSeq_ = 1;

  DeltaFrame txQueue_[kTxQueueSize];
  size_t txHead_ = 0;
  size_t txTail_ = 0;
  size_t txCount_ = 0;

  DedupKey dedup_[kMaxLoRaDedup];
  size_t dedupCursor_ = 0;

  uint32_t txCountTotal_ = 0;
  uint32_t rxCountTotal_ = 0;
  uint32_t relayCountTotal_ = 0;
  uint32_t dedupDrops_ = 0;
};

}  // namespace meshcore
