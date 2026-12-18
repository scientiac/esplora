#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace meshcore {

static constexpr uint8_t kSchemaVersion = 1;
static constexpr size_t kEspNowMaxPayload = 250;
static constexpr size_t kLoRaMaxPayload = 250;

static constexpr size_t kMaxIdLen = 16;      // 15 chars + NUL
static constexpr size_t kMaxKeyLen = 16;     // 15 chars + NUL
static constexpr size_t kMaxNodes = 24;
static constexpr size_t kMaxSensorsPerNode = 8;
static constexpr size_t kMaxControlsPerNode = 8;
static constexpr size_t kMaxPendingCommands = 32;
static constexpr size_t kMaxLoRaDedup = 64;
static constexpr size_t kMaxTombstones = 16;
static constexpr size_t kMaxTimers = 8;

enum class NodeRole : uint8_t {
  Edge = 0,
  Gateway = 1,
};

enum class ControlMode : uint8_t {
  Binary = 0,
  Timed = 1,
  Range = 2,
};

enum class SyncSource : uint8_t {
  Local = 0,
  EspNow = 1,
  LoRa = 2,
};

enum class CommandResult : uint8_t {
  Applied = 0,
  Dispatched = 1,
  QueuedPending = 2,
  RejectedUnknownNode = 3,
  RejectedUnknownKey = 4,
  RejectedInvalidValue = 5,
  RejectedInvalidMode = 6,
  RejectedStale = 7,
  RejectedQueueFull = 8,
};

enum class DeltaMergeResult : uint8_t {
  Accepted = 0,
  DiscardedDuplicateOrStale = 1,
  DiscardedInvalid = 2,
  TableFull = 3,
};

inline void copyBounded(char* dst, size_t dstSize, const char* src) {
  if (dstSize == 0) return;
  if (!src) {
    dst[0] = '\0';
    return;
  }
  size_t i = 0;
  for (; i + 1 < dstSize && src[i] != '\0'; ++i) {
    dst[i] = src[i];
  }
  dst[i] = '\0';
}

inline bool strEqual(const char* a, const char* b) {
  if (!a || !b) return false;
  return std::strcmp(a, b) == 0;
}

struct LamportStamp {
  uint64_t clock = 0;
  char writer_id[kMaxIdLen] = {0};

  void set(uint64_t c, const char* writer) {
    clock = c;
    copyBounded(writer_id, sizeof(writer_id), writer);
  }

  bool isZero() const { return clock == 0 && writer_id[0] == '\0'; }

  bool operator==(const LamportStamp& other) const {
    return clock == other.clock && std::strcmp(writer_id, other.writer_id) == 0;
  }

  bool operator!=(const LamportStamp& other) const { return !(*this == other); }

  bool operator>(const LamportStamp& other) const {
    if (clock != other.clock) return clock > other.clock;
    return std::strcmp(writer_id, other.writer_id) > 0;
  }

  bool operator>=(const LamportStamp& other) const {
    return (*this > other) || (*this == other);
  }

  bool operator<(const LamportStamp& other) const { return other > *this; }
};

class LamportClock {
 public:
  explicit LamportClock(const char* nodeId = "", uint64_t initialClock = 0)
      : clock_(initialClock) {
    copyBounded(nodeId_, sizeof(nodeId_), nodeId);
  }

  void setNodeId(const char* nodeId) {
    copyBounded(nodeId_, sizeof(nodeId_), nodeId);
  }

  const char* nodeId() const { return nodeId_; }

  uint64_t current() const { return clock_; }

  void setFloor(uint64_t floorClock) {
    if (floorClock > clock_) {
      clock_ = floorClock;
    }
  }

  void observe(uint64_t incomingClock) {
    if (incomingClock > clock_) {
      clock_ = incomingClock;
    }
  }

  LamportStamp tick() {
    ++clock_;
    LamportStamp s;
    s.set(clock_, nodeId_);
    return s;
  }

  LamportStamp tickAfter(uint64_t incomingClock) {
    observe(incomingClock);
    return tick();
  }

 private:
  uint64_t clock_ = 0;
  char nodeId_[kMaxIdLen] = {0};
};

}  // namespace meshcore
