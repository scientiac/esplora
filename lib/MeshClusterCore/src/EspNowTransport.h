#pragma once

#ifdef ARDUINO

#include <Arduino.h>
#include <atomic>
#include <esp_now.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "LocalTransport.h"

namespace meshcore {

class EspNowTransport : public ILocalTransport {
 public:
  static constexpr size_t kRxQueueDepth = 20;

  bool begin(uint8_t wifiChannel, bool isGateway) override;
  bool broadcast(const uint8_t* data, size_t len) override;
  bool pollReceive(uint8_t* outBuf, size_t maxLen, size_t* outLen) override;
  uint32_t droppedRxCount() const override { return droppedRx_.load(std::memory_order_relaxed); }

 private:
  struct RxSlot {
    uint16_t len = 0;
    uint8_t data[kEspNowMaxPayload] = {0};
  };

  static EspNowTransport* instance_;
  QueueHandle_t rxQueue_ = nullptr;
  std::atomic<uint32_t> droppedRx_{0};
  bool initialized_ = false;

  void enqueueFromCallback(const uint8_t* data, int len);

#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  static void onDataRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len);
#else
  static void onDataRecv(const uint8_t* mac, const uint8_t* data, int len);
#endif
};

}  // namespace meshcore

#endif  // ARDUINO
