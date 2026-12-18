#pragma once

#include <cstddef>
#include <cstdint>
#include "MeshNodeEngine.h"

namespace meshcore {

struct LoRaHealthStatus {
  bool enabled = false;
  bool connected = false;
  uint32_t tx_count = 0;
  uint32_t rx_count = 0;
  uint32_t relay_count = 0;
  uint32_t dedup_drops = 0;
  uint32_t next_retry_ms = 0;
};

struct ApiResponseMeta {
  int http_status = 200;
  size_t body_len = 0;
};

class GatewayApi {
 public:
  static ApiResponseMeta buildStateJson(const MeshNodeEngine& engine,
                                      const LoRaHealthStatus& lora,
                                      uint32_t nowMs,
                                      uint32_t freeHeapBytes,
                                      uint32_t uptimeMs,
                                      char* outBuf,
                                      size_t outBufSize);

  static ApiResponseMeta handleCommandJson(MeshNodeEngine& engine,
                                           const char* body,
                                           size_t bodyLen,
                                           uint32_t nowMs,
                                           char* outBuf,
                                           size_t outBufSize);

  static ApiResponseMeta handleForgetJson(MeshNodeEngine& engine,
                                          const char* body,
                                          size_t bodyLen,
                                          char* outBuf,
                                          size_t outBufSize);
};

}  // namespace meshcore
