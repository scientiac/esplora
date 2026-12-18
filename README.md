# espmesh

Multi-Cluster ESP32 & LoRa Control & Monitoring System (`lib/MeshClusterCore`).

## Architecture
- **Cluster Bus:** Fixed-channel ESP-NOW (`EspNowTransport`) with `<= 250`-byte schema-v1 JSON deltas (`DeltaCodec`).
- **Inter-Cluster Bridge:** `LoRaBridge` + `RadioLibLoRaTransport` (SX1278/SX1276/SX1262) with multi-hop relay, deduplication, and exponential backoff reconnect.
- **State & Safety:** Lamport logical clocks `(clock, writer_id)`, newest-wins offline hold-and-apply queue, owning-node cancel/replace timers, and pin allow-list / safe boot validation (`ConfigValidator`, `HardwareDriver`).
- **Gateway Dashboard:** SoftAP + mDNS (`http://mesh.local`) + `http://192.168.4.1` fallback (`GatewayPortal`, `GatewayApi`).

## Per-Node Config & Fleet Registry
- Node configs live in `include/configs/*.h`.
- Map physical ESP32 eFuse MACs to configs in `fleet_registry.csv`.

## Build, Flash & Host Tests
```bash
# Build a specific node firmware
pio run -e gw_cluster1
pio run -e edge_cluster1_a

# Or via helper script
./esp build gw_cluster1
./esp push edge_cluster1_a /dev/ttyUSB0
./esp monitor /dev/ttyUSB0
```
