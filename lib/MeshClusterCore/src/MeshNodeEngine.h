#pragma once

#include <cstdint>
#include "DeltaCodec.h"
#include "HardwareDriver.h"
#include "LocalTransport.h"
#include "NodeConfig.h"
#include "StateTable.h"
#include "TimerManager.h"

namespace meshcore {

class IRemoteSyncObserver {
 public:
  virtual ~IRemoteSyncObserver() = default;
  virtual void onLocalDeltaToBridge(const DeltaFrame& frame, uint32_t nowMs) = 0;
};

class MeshNodeEngine {
 public:
  bool begin(const NodeConfig& cfg,
             IGpioBackend& gpio,
             ILocalTransport& localBus,
             uint32_t nowMs,
             uint64_t initialClock = 0);

  void setRemoteObserver(IRemoteSyncObserver* observer) { remoteObserver_ = observer; }

  void loop(uint32_t nowMs);

  CommandResult sendCommand(const char* targetNodeId,
                            const char* key,
                            ControlMode mode,
                            float value,
                            uint32_t durationMs,
                            uint32_t nowMs);

  bool forgetPeerNode(const char* nodeId);

  bool ingestExternalFrame(const DeltaFrame& frame, SyncSource source, uint32_t nowMs);

  const StateTable& state() const { return state_; }
  StateTable& stateMutable() { return state_; }
  const HardwareDriver& hardware() const { return hw_; }
  HardwareDriver& hardwareMutable() { return hw_; }
  const TimerManager& timers() const { return timers_; }
  const NodeConfig* config() const { return cfg_; }
  bool isFaulted() const { return faulted_; }

  uint32_t txLocalCount() const { return txLocalCount_; }
  uint32_t rxLocalCount() const { return rxLocalCount_; }

 private:
  void pollSensors(uint32_t nowMs);
  void drainLocalBus(uint32_t nowMs);
  void emitHeartbeat(uint32_t nowMs);
  void emitInitialOrSnapshot(uint32_t nowMs);
  void flushPendingForNode(const char* nodeId, uint32_t nowMs);

  bool applyLocalControlAndReport(const char* key,
                                  ControlMode mode,
                                  float value,
                                  uint32_t durationMs,
                                  const LamportStamp& appliedDesiredStamp,
                                  uint32_t nowMs,
                                  bool emitDesiredAlso);

  bool emitFrameLocal(const DeltaFrame& frame);
  void notifyRemoteBridge(const DeltaFrame& frame, uint32_t nowMs);

  static void onTimerExpireStatic(const char* controlKey, float postValue, void* ctx);
  void onTimerExpire(const char* controlKey, float postValue, uint32_t nowMs);

  const NodeConfig* cfg_ = nullptr;
  IGpioBackend* gpio_ = nullptr;
  ILocalTransport* localBus_ = nullptr;
  IRemoteSyncObserver* remoteObserver_ = nullptr;

  StateTable state_;
  TimerManager timers_;
  HardwareDriver hw_;

  bool faulted_ = false;
  bool pendingSnapshotEmit_ = false;
  bool hasSentLocalRemoteHb_ = false;
  uint32_t lastHeartbeatMs_ = 0;
  uint32_t lastLocalRemoteHbMs_ = 0;
  uint32_t lastSweepMs_ = 0;
  uint32_t lastSensorPollMs_[kMaxSensorsPerNode] = {0};
  uint32_t currentLoopMs_ = 0;

  uint32_t txLocalCount_ = 0;
  uint32_t rxLocalCount_ = 0;
};

}  // namespace meshcore
