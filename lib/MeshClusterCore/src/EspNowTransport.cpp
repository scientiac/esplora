#ifdef ARDUINO

#include "EspNowTransport.h"

#include <WiFi.h>
#include <cstring>
#include <esp_now.h>
#include <esp_wifi.h>

namespace meshcore {

namespace {
constexpr uint8_t kBroadcastMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
}

EspNowTransport* EspNowTransport::instance_ = nullptr;

bool EspNowTransport::begin(uint8_t wifiChannel, bool isGateway) {
  if (wifiChannel < 1 || wifiChannel > 13) return false;

  if (!rxQueue_) {
    rxQueue_ = xQueueCreate(kRxQueueDepth, sizeof(RxSlot));
    if (!rxQueue_) return false;
  }

  if (!isGateway) {
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
  } else if (WiFi.getMode() != WIFI_AP_STA) {
    WiFi.mode(WIFI_AP_STA);
  }
  // Lock primary 2.4 GHz channel to match Gateway SoftAP + ESP-NOW coexistence rule.
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(wifiChannel, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);

  if (initialized_) {
    esp_now_deinit();
    initialized_ = false;
  }

  if (esp_now_init() != ESP_OK) {
    return false;
  }

  instance_ = this;
  esp_now_register_recv_cb(&EspNowTransport::onDataRecv);

  esp_now_peer_info_t peer{};
  std::memcpy(peer.peer_addr, kBroadcastMac, 6);
  peer.channel = 0;  // Use current Wi-Fi channel
  peer.encrypt = false;
  if (!isGateway) {
    peer.ifidx = WIFI_IF_STA;
  } else {
    peer.ifidx = WIFI_IF_STA;
  }
  if (!esp_now_is_peer_exist(kBroadcastMac)) {
    if (esp_now_add_peer(&peer) != ESP_OK) {
      return false;
    }
  }

  initialized_ = true;
  return true;
}

bool EspNowTransport::broadcast(const uint8_t* data, size_t len) {
  if (!initialized_ || !data || len == 0 || len > kEspNowMaxPayload) {
    return false;
  }
  return esp_now_send(kBroadcastMac, data, len) == ESP_OK;
}

bool EspNowTransport::pollReceive(uint8_t* outBuf, size_t maxLen, size_t* outLen) {
  if (!rxQueue_ || !outBuf || maxLen == 0) return false;
  RxSlot slot;
  if (xQueueReceive(rxQueue_, &slot, 0) != pdTRUE) {
    return false;
  }
  if (slot.len > maxLen) {
    return false;
  }
  std::memcpy(outBuf, slot.data, slot.len);
  if (outLen) *outLen = slot.len;
  return true;
}

void EspNowTransport::enqueueFromCallback(const uint8_t* data, int len) {
  if (!rxQueue_ || !data || len <= 0 || len > static_cast<int>(kEspNowMaxPayload)) {
    return;
  }
  RxSlot slot;
  slot.len = static_cast<uint16_t>(len);
  std::memcpy(slot.data, data, static_cast<size_t>(len));
  if (xQueueSend(rxQueue_, &slot, 0) != pdTRUE) {
    droppedRx_.fetch_add(1, std::memory_order_relaxed);
  }
}

#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
void EspNowTransport::onDataRecv(const esp_now_recv_info_t*, const uint8_t* data, int len) {
  if (instance_) {
    instance_->enqueueFromCallback(data, len);
  }
}
#else
void EspNowTransport::onDataRecv(const uint8_t*, const uint8_t* data, int len) {
  if (instance_) {
    instance_->enqueueFromCallback(data, len);
  }
}
#endif

}  // namespace meshcore

#endif  // ARDUINO
