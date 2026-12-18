# PROGRESS.md — Multi-Cluster ESP32 & LoRa Control & Monitoring System

Tracks implementation progress against [AGENTS.md](AGENTS.md) in incremental slices.

## Slice Status
- [x] **Slice 1:** Host-testable Core State, Lamport merge, delta diffing, newest-wins pending queue, cancel/replace timers
- [x] **Slice 2:** Single-file per-node config, pin allow-list, safe boot defaults, binary/timed/normalized-range hardware driver
- [x] **Slice 3:** Local cluster discovery, heartbeats, `online`/`offline` timeouts, forget-node support
- [x] **Slice 4:** Gateway AP, mDNS (`mesh.local`), `192.168.4.1` fallback, JSON API, web UI with Pending/Reported/freshness badges
- [x] **Slice 5:** LoRa bridge adapter (`RadioLib`-first), delta framing, deduplication, backoff reconnect, 2-to-N cluster scaling
- [x] **Verification:** Casebook `C-01` through `C-14`, host unit/integration tests, and PlatformIO firmware builds

## Log
- **Init:** Starting clean-slate `lib/MeshClusterCore` library-first implementation per `AGENTS.md`.
- **Slice 1:** Implemented `MeshTypes.h`, `LamportClock`, `TimerManager`, `StateTable`, and `DeltaCodec` (`ArduinoJson` v7, schema v1, `<= 250`-byte budget). All 7 host unit tests in `test/host/test_slice1.cpp` pass (`C-01`, `C-02`, `C-03`, `C-05`, `C-06`, `C-09`, `C-10`, `C-12`).
- **Slice 2:** Implemented `NodeConfig.h`, `ConfigValidator` (ESP32 GPIO allow-list, input-only/flash pin guards, duplicate pin/key/PWM channel checks), and `HardwareDriver` (safe boot defaults, binary/normalized 0-100% range PWM, non-blocking status LED). All host tests in `test/host/test_slice2.cpp` pass.
- **Slice 3:** Implemented `ILocalTransport`, `EspNowTransport` (fixed-channel coexistence, bounded FreeRTOS RX queue in callback), and `MeshNodeEngine` (discovery, heartbeats, deadband polling, timer expiry, offline pending flush, forget-node). All host tests in `test/host/test_slice3.cpp` pass (`C-04`, `C-05`, `C-09`, `C-12`).
- **Slice 4:** Implemented `GatewayApi` (host-testable `/api/state`, `/api/command`, `/api/forget` JSON handlers), `GatewayDashboardHtml.h` (zero-CDN mobile UI with Pending/Reported/freshness badges & Forget Node), and `GatewayPortal` (SoftAP + mDNS `mesh.local` + `192.168.4.1` fallback without captive portal DNS hijacking). All host tests in `test/host/test_slice4.cpp` pass (`C-10`, `C-12`, `C-13`).
- **Slice 5:** Implemented `ILoRaTransport`, `RadioLibLoRaTransport` (`SX1278`/`SX1276`/`SX1262`), and `LoRaBridge` (delta framing, `(origin_cluster, msg_id)` deduplication, multi-hop relay with `sync_req` recovery snapshots across 2-to-N clusters, rate-limited remote heartbeat liveness, and exponential backoff reconnect). All host tests in `test/host/test_slice5.cpp` pass (`C-07`, `C-08`).
- **Firmware & Verification:** Wired `src/main.cpp` (per-node config selection via `-DMESH_NODE_CONFIG`, NVS Lamport floor persistence, AP/mDNS/ESP-NOW/LoRa integration), added `include/configs/*.h`, `fleet_registry.csv`, PlatformIO per-node environments in `platformio.ini`, and `esp` helper updates. Verified all 6 host test suites (`test_slice1`..`test_slice5`, `test_casebook` covering `C-01`..`C-14`) and compiled all 4 PlatformIO environments (`gw_cluster1`, `edge_cluster1_a`, `gw_cluster2`, `edge_cluster2_a`).
