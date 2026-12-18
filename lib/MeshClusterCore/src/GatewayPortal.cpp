#ifdef ARDUINO

#include "GatewayPortal.h"

#include <ESPmDNS.h>
#include <WiFi.h>
#include "GatewayDashboardHtml.h"

namespace meshcore {

bool GatewayPortal::begin(MeshNodeEngine& engine) {
  engine_ = &engine;
  const NodeConfig* cfg = engine.config();
  if (!cfg || cfg->role != NodeRole::Gateway) {
    return false;
  }

  // Coexistence rule: AP + STA mode on the exact fixed channel used by ESP-NOW.
  WiFi.mode(WIFI_AP_STA);
  const IPAddress apIp(192, 168, 4, 1);
  const IPAddress netmask(255, 255, 255, 0);
  WiFi.softAPConfig(apIp, apIp, netmask);

  const char* pw = (cfg->ap_password && cfg->ap_password[0] != '\0') ? cfg->ap_password : nullptr;
  if (!WiFi.softAP(cfg->ap_ssid, pw, cfg->wifi_channel, 0, 4)) {
    return false;
  }

  // mDNS: http://mesh.local alongside http://192.168.4.1 fallback (no captive portal hijacking).
  if (MDNS.begin("mesh")) {
    MDNS.addService("http", "tcp", 80);
  }

  server_.on("/", HTTP_GET, [this]() { handleRoot(); });
  server_.on("/api/state", HTTP_GET, [this]() { handleState(); });
  server_.on("/api/command", HTTP_POST, [this]() { handleCommand(); });
  server_.on("/api/forget", HTTP_POST, [this]() { handleForget(); });
  server_.onNotFound([this]() { server_.send(404, "application/json", "{\"error\":\"not_found\"}"); });
  server_.begin();

  bootMs_ = millis();
  started_ = true;
  return true;
}

void GatewayPortal::loop(const LoRaHealthStatus& loraHealth, uint32_t nowMs) {
  if (!started_) return;
  lastLora_ = loraHealth;
  lastNowMs_ = nowMs;
  server_.handleClient();
}

void GatewayPortal::handleRoot() {
  server_.send_P(200, "text/html", kGatewayDashboardHtml);
}

void GatewayPortal::handleState() {
  if (!engine_) {
    server_.send(500, "application/json", "{\"error\":\"uninitialized\"}");
    return;
  }
  const uint32_t nowMs = millis();
  const ApiResponseMeta meta = GatewayApi::buildStateJson(
      *engine_, lastLora_, nowMs, ESP.getFreeHeap(), nowMs - bootMs_, respBuf_, sizeof(respBuf_));
  server_.send(meta.http_status, "application/json", respBuf_);
}

void GatewayPortal::handleCommand() {
  if (!engine_) {
    server_.send(500, "application/json", "{\"error\":\"uninitialized\"}");
    return;
  }
  String body = server_.arg("plain");
  const ApiResponseMeta meta = GatewayApi::handleCommandJson(
      *engine_, body.c_str(), body.length(), millis(), respBuf_, sizeof(respBuf_));
  server_.send(meta.http_status, "application/json", respBuf_);
}

void GatewayPortal::handleForget() {
  if (!engine_) {
    server_.send(500, "application/json", "{\"error\":\"uninitialized\"}");
    return;
  }
  String body = server_.arg("plain");
  const ApiResponseMeta meta = GatewayApi::handleForgetJson(
      *engine_, body.c_str(), body.length(), respBuf_, sizeof(respBuf_));
  server_.send(meta.http_status, "application/json", respBuf_);
}

}  // namespace meshcore

#endif  // ARDUINO
