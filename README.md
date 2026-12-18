# espmesh

Multi-Cluster ESP32 & LoRa Control & Monitoring System (`lib/MeshClusterCore`).

## Architecture
- **Cluster Bus:** Fixed-channel ESP-NOW (`EspNowTransport`) with `<= 250`-byte schema-v1 JSON deltas (`DeltaCodec`).
- **Inter-Cluster Bridge:** `LoRaBridge` + `RadioLibLoRaTransport` (SX1278/SX1276/SX1262) with multi-hop relay, deduplication, and exponential backoff reconnect.
- **State & Safety:** Lamport logical clocks `(clock, writer_id)`, newest-wins offline hold-and-apply queue, owning-node cancel/replace timers, and pin allow-list / safe boot validation (`ConfigValidator`, `HardwareDriver`).
- **Gateway Dashboard:** SoftAP + mDNS (`http://mesh.local`) + `http://192.168.4.1` fallback (`GatewayPortal`, `GatewayApi`).

## Guided WebUI Setup, Flashing & Serial Monitor
All configuration and flashing happens through the local step-by-step WebUI:
```bash
./esp ui
# or: python3 webui/server.py
```
Open `http://127.0.0.1:8765` in Chrome, Edge, or Brave:
1. Choose **Gateway** or **Edge** role and select your USB port (or click **Detect via Browser USB** via WebSerial).
2. Configure Node ID, Cluster ID, Wi-Fi channel, Gateway AP, and optional LoRa settings.
3. Add sensors (`DHT11`, `DHT22`, `BMP280`, `BME280`, `HC-SR04`, digital, analog) with wiring instructions.
4. Add controls (switches or 0–100% PWM sliders).
5. Review and click **Build & Flash ESP32** (runs `pio run -t upload --upload-port ...`) and monitor live UART output via WebSerial.
