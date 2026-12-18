#pragma once

#include <cstddef>
#include <cstdint>
#include "MeshTypes.h"

namespace meshcore {

class ILocalTransport {
 public:
  virtual ~ILocalTransport() = default;
  virtual bool begin(uint8_t wifiChannel, bool isGateway) = 0;
  virtual bool broadcast(const uint8_t* data, size_t len) = 0;
  virtual bool pollReceive(uint8_t* outBuf, size_t maxLen, size_t* outLen) = 0;
  virtual uint32_t droppedRxCount() const = 0;
};

}  // namespace meshcore
