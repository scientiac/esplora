#include "TimerManager.h"

namespace meshcore {

bool TimerManager::startOrReplace(const char* controlKey,
                                  uint32_t durationMs,
                                  float postValue,
                                  uint32_t nowMs) {
  if (!controlKey || controlKey[0] == '\0' || durationMs == 0) {
    return false;
  }

  int freeIdx = -1;
  for (size_t i = 0; i < kMaxTimers; ++i) {
    if (timers_[i].active && strEqual(timers_[i].control_key, controlKey)) {
      timers_[i].start_ms = nowMs;
      timers_[i].duration_ms = durationMs;
      timers_[i].post_value = postValue;
      return true;
    }
    if (!timers_[i].active && freeIdx < 0) {
      freeIdx = static_cast<int>(i);
    }
  }

  if (freeIdx < 0) {
    return false;
  }

  ActiveTimer& t = timers_[freeIdx];
  t.active = true;
  copyBounded(t.control_key, sizeof(t.control_key), controlKey);
  t.start_ms = nowMs;
  t.duration_ms = durationMs;
  t.post_value = postValue;
  return true;
}

bool TimerManager::cancel(const char* controlKey) {
  if (!controlKey || controlKey[0] == '\0') {
    return false;
  }
  for (size_t i = 0; i < kMaxTimers; ++i) {
    if (timers_[i].active && strEqual(timers_[i].control_key, controlKey)) {
      timers_[i].active = false;
      timers_[i].control_key[0] = '\0';
      return true;
    }
  }
  return false;
}

void TimerManager::cancelAll() {
  for (size_t i = 0; i < kMaxTimers; ++i) {
    timers_[i].active = false;
    timers_[i].control_key[0] = '\0';
  }
}

bool TimerManager::isActive(const char* controlKey) const {
  if (!controlKey) return false;
  for (size_t i = 0; i < kMaxTimers; ++i) {
    if (timers_[i].active && strEqual(timers_[i].control_key, controlKey)) {
      return true;
    }
  }
  return false;
}

uint32_t TimerManager::remainingMs(const char* controlKey, uint32_t nowMs) const {
  if (!controlKey) return 0;
  for (size_t i = 0; i < kMaxTimers; ++i) {
    if (timers_[i].active && strEqual(timers_[i].control_key, controlKey)) {
      const uint32_t elapsed = nowMs - timers_[i].start_ms;
      if (elapsed >= timers_[i].duration_ms) {
        return 0;
      }
      return timers_[i].duration_ms - elapsed;
    }
  }
  return 0;
}

uint8_t TimerManager::activeCount() const {
  uint8_t count = 0;
  for (size_t i = 0; i < kMaxTimers; ++i) {
    if (timers_[i].active) ++count;
  }
  return count;
}

void TimerManager::tick(uint32_t nowMs, TimerExpireCallback onExpire, void* ctx) {
  for (size_t i = 0; i < kMaxTimers; ++i) {
    if (!timers_[i].active) continue;
    const uint32_t elapsed = nowMs - timers_[i].start_ms;
    if (elapsed >= timers_[i].duration_ms) {
      char keyCopy[kMaxKeyLen];
      copyBounded(keyCopy, sizeof(keyCopy), timers_[i].control_key);
      const float postVal = timers_[i].post_value;

      timers_[i].active = false;
      timers_[i].control_key[0] = '\0';

      if (onExpire) {
        onExpire(keyCopy, postVal, ctx);
      }
    }
  }
}

}  // namespace meshcore
