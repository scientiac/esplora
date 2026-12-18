#pragma once

#include <cstdint>
#include "MeshTypes.h"

namespace meshcore {

struct SensorState {
  bool in_use = false;
  char key[kMaxKeyLen] = {0};
  float value = 0.0f;
  float deadband = 0.0f;
  float last_tx_value = 0.0f;
  bool has_tx = false;
  LamportStamp stamp;
};

struct ControlState {
  bool in_use = false;
  char key[kMaxKeyLen] = {0};
  ControlMode capability = ControlMode::Binary;  // Binary or Range (Timed applies to either)
  float post_timer_value = 0.0f;
  uint32_t max_duration_ms = 86400000UL;  // 24h default upper bound

  // Reported state (confirmed by owning node)
  ControlMode reported_mode = ControlMode::Binary;
  float reported_value = 0.0f;
  uint32_t reported_remaining_ms = 0;
  LamportStamp reported_stamp;

  // Desired state (target command)
  ControlMode desired_mode = ControlMode::Binary;
  float desired_value = 0.0f;
  uint32_t desired_duration_ms = 0;
  LamportStamp desired_stamp;

  // Highest desired_stamp confirmed applied by owning node
  LamportStamp applied_desired_stamp;
};

struct NodeEntry {
  bool in_use = false;
  bool is_local = false;
  char node_id[kMaxIdLen] = {0};
  char cluster_id[kMaxIdLen] = {0};
  NodeRole role = NodeRole::Edge;

  bool online = false;
  bool stale = false;
  uint32_t last_seen_ms = 0;
  uint32_t last_rx_ms = 0;
  uint32_t last_remote_hb_ms = 0;
  SyncSource source = SyncSource::Local;
  uint8_t hops = 0;

  LamportStamp node_stamp;
  SensorState sensors[kMaxSensorsPerNode];
  ControlState controls[kMaxControlsPerNode];
};

struct PendingCommand {
  bool in_use = false;
  char target_node_id[kMaxIdLen] = {0};
  char control_key[kMaxKeyLen] = {0};
  ControlMode mode = ControlMode::Binary;
  float value = 0.0f;
  uint32_t duration_ms = 0;
  LamportStamp stamp;
  uint32_t created_ms = 0;
};

struct ForgetTombstone {
  bool in_use = false;
  char node_id[kMaxIdLen] = {0};
  LamportStamp stamp;
};

class StateTable {
 public:
  void reset();

  bool initLocalNode(const char* nodeId,
                     const char* clusterId,
                     NodeRole role,
                     uint32_t nowMs,
                     uint64_t initialClock = 0);

  bool registerLocalSensor(const char* key, float deadband);

  bool registerLocalControl(const char* key,
                            ControlMode capability,
                            float safeBootValue,
                            float postTimerValue = 0.0f,
                            uint32_t maxDurationMs = 86400000UL);

  LamportClock& clock() { return clock_; }
  const LamportClock& clock() const { return clock_; }

  const NodeEntry* localNode() const;
  NodeEntry* localNodeMutable();

  const NodeEntry* findNode(const char* nodeId) const;
  NodeEntry* findNodeMutable(const char* nodeId);

  const NodeEntry* nodeAt(size_t index) const {
    return (index < kMaxNodes && nodes_[index].in_use) ? &nodes_[index] : nullptr;
  }

  size_t nodeCount() const;
  size_t onlineNodeCount() const;

  const PendingCommand* findPending(const char* nodeId, const char* key) const;
  const PendingCommand* pendingAt(size_t index) const {
    return (index < kMaxPendingCommands && pending_[index].in_use) ? &pending_[index] : nullptr;
  }
  size_t pendingCount() const;

  // Local sensor update with deadband check; returns true if delta should be emitted.
  bool updateLocalSensor(const char* key, float rawValue, LamportStamp* outStamp = nullptr);

  // Validates command value/mode against control capability and limits.
  static bool validateCommand(const ControlState& ctrl,
                              ControlMode mode,
                              float value,
                              uint32_t durationMs,
                              float* normalizedValue = nullptr);

  // Issues a control command (from local UI/API/logic) targeting local or remote node.
  CommandResult issueControlCommand(const char* targetNodeId,
                                    const char* key,
                                    ControlMode mode,
                                    float value,
                                    uint32_t durationMs,
                                    uint32_t nowMs,
                                    LamportStamp* outStamp = nullptr,
                                    bool* outIsLocal = nullptr);

  // Marks local hardware application complete and ticks reported state.
  bool commitLocalControlApplied(const char* key,
                                 ControlMode activeMode,
                                 float reportedValue,
                                 uint32_t remainingMs,
                                 const LamportStamp& appliedDesiredStamp,
                                 LamportStamp* outReportedStamp = nullptr);

  // Called when an owning node's local timer expires; returns control to post-timer state.
  bool commitLocalTimerExpired(const char* key,
                               float postValue,
                               LamportStamp* outDesiredStamp = nullptr,
                               LamportStamp* outReportedStamp = nullptr);

  // Merge incoming network deltas (returns Accepted only when strictly newer).
  DeltaMergeResult mergeHeartbeat(const char* nodeId,
                                  const char* clusterId,
                                  NodeRole role,
                                  const LamportStamp& stamp,
                                  SyncSource source,
                                  uint8_t hops,
                                  uint32_t nowMs);

  DeltaMergeResult mergeSensorDelta(const char* nodeId,
                                    const char* clusterId,
                                    const char* key,
                                    float value,
                                    const LamportStamp& stamp,
                                    SyncSource source,
                                    uint8_t hops,
                                    uint32_t nowMs);

  DeltaMergeResult mergeControlDesired(const char* targetNodeId,
                                       const char* clusterId,
                                       const char* key,
                                       ControlMode mode,
                                       float value,
                                       uint32_t durationMs,
                                       const LamportStamp& stamp,
                                       SyncSource source,
                                       uint8_t hops,
                                       uint32_t nowMs,
                                       bool* outApplyLocal = nullptr);

  DeltaMergeResult mergeControlReported(const char* nodeId,
                                        const char* clusterId,
                                        const char* key,
                                        ControlMode reportedMode,
                                        float reportedValue,
                                        uint32_t remainingMs,
                                        const LamportStamp& reportedStamp,
                                        const LamportStamp& appliedDesiredStamp,
                                        SyncSource source,
                                        uint8_t hops,
                                        uint32_t nowMs);

  // Reachability maintenance & node forgetting
  void sweepReachability(uint32_t nowMs, uint32_t localTimeoutMs, uint32_t remoteTimeoutMs);
  void markClusterNodesStale(const char* localClusterId, bool markOffline);

  bool forgetNode(const char* nodeId, LamportStamp* outTombstoneStamp = nullptr);
  DeltaMergeResult mergeForget(const char* nodeId, const LamportStamp& stamp);

  bool clearPending(const char* nodeId, const char* key);

 private:
  NodeEntry* findOrCreateNode(const char* nodeId,
                              const char* clusterId,
                              SyncSource source,
                              uint8_t hops,
                              uint32_t nowMs);
  SensorState* findOrCreateSensor(NodeEntry& node, const char* key);
  ControlState* findOrCreateControl(NodeEntry& node, const char* key, ControlMode defaultCap);

  bool isTombstoned(const char* nodeId, const LamportStamp& incomingStamp) const;
  void clearTombstone(const char* nodeId);
  void recordTombstone(const char* nodeId, const LamportStamp& stamp);
  void reconcilePending(const char* nodeId,
                        const char* key,
                        const LamportStamp& desiredStamp,
                        const LamportStamp& appliedDesiredStamp);
  bool upsertPending(const char* nodeId,
                     const char* key,
                     ControlMode mode,
                     float value,
                     uint32_t durationMs,
                     const LamportStamp& stamp,
                     uint32_t nowMs);

  LamportClock clock_;
  NodeEntry nodes_[kMaxNodes];
  PendingCommand pending_[kMaxPendingCommands];
  ForgetTombstone tombstones_[kMaxTombstones];
  int localIdx_ = -1;
};

}  // namespace meshcore
