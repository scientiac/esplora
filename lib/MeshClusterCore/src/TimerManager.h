#pragma once

#include <cstdint>
#include "MeshTypes.h"

namespace meshcore {

struct ActiveTimer {
  bool active = false;
  char control_key[kMaxKeyLen] = {0};
  uint32_t start_ms = 0;
  uint32_t duration_ms = 0;
  float post_value = 0.0f;
};

using TimerExpireCallback = void (*)(const char* controlKey, float postValue, void* ctx);

class TimerManager {
 public:
  bool startOrReplace(const char* controlKey,
                      uint32_t durationMs,
                      float postValue,
                      uint32_t nowMs);

  bool cancel(const char* controlKey);

  void cancelAll();

  bool isActive(const char* controlKey) const;

  uint32_t remainingMs(const char* controlKey, uint32_t nowMs) const;

  uint8_t activeCount() const;

  void tick(uint32_t nowMs, TimerExpireCallback onExpire, void* ctx);

 private:
  ActiveTimer timers_[kMaxTimers];
};

}  // namespace meshcore
