#pragma once

#include <cstddef>
#include <cstdint>
#include "NodeConfig.h"

namespace meshcore {

class ILoRaTransport {
 public:
  virtual ~ILoRaTransport() = default;
  virtual bool begin(const LoRaConfig& cfg) = 0;
  virtual bool isConnected() const = 0;
  virtual bool sendPacket(const uint8_t* data, size_t len) = 0;
  virtual bool pollReceive(uint8_t* outBuf, size_t maxLen, size_t* outLen) = 0;
  virtual bool checkLinkHealthy() = 0;
  virtual void end() = 0;
};

}  // namespace meshcore
