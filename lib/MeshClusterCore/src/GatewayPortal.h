#pragma once

#ifdef ARDUINO

#include <WebServer.h>
#include "GatewayApi.h"
#include "MeshNodeEngine.h"

namespace meshcore {

class GatewayPortal {
 public:
  bool begin(MeshNodeEngine& engine);
  void loop(const LoRaHealthStatus& loraHealth, uint32_t nowMs);

 private:
  void handleRoot();
  void handleState();
  void handleCommand();
  void handleForget();

  MeshNodeEngine* engine_ = nullptr;
  WebServer server_{80};
  LoRaHealthStatus lastLora_;
  uint32_t lastNowMs_ = 0;
  uint32_t bootMs_ = 0;
  bool started_ = false;
  char respBuf_[8192] = {0};
};

}  // namespace meshcore

#endif  // ARDUINO
