#pragma once

#ifdef ARDUINO

#include <RadioLib.h>
#include <SPI.h>
#include "LoRaTransport.h"

namespace meshcore {

class RadioLibLoRaTransport : public ILoRaTransport {
 public:
  ~RadioLibLoRaTransport() override;

  bool begin(const LoRaConfig& cfg) override;
  bool isConnected() const override { return connected_; }
  bool sendPacket(const uint8_t* data, size_t len) override;
  bool pollReceive(uint8_t* outBuf, size_t maxLen, size_t* outLen) override;
  bool checkLinkHealthy() override;
  void end() override;

 private:
  static RadioLibLoRaTransport* instance_;
  static void onDio0Rise();

  volatile bool rxFlag_ = false;
  bool connected_ = false;
  LoRaConfig cfg_;

  Module* module_ = nullptr;
  SX1278* sx1278_ = nullptr;
  SX1276* sx1276_ = nullptr;
  SX1262* sx1262_ = nullptr;

  int16_t startReceive();
};

}  // namespace meshcore

#endif  // ARDUINO
