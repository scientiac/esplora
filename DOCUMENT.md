# DOCUMENT.md — Using the Multi-Cluster ESP32 & LoRa Control & Monitoring System

This document explains how to configure, build, flash, operate, and troubleshoot the `espmesh` system in this repository.

It is a practical companion to `AGENTS.md` (the authoritative design/spec) and `PROGRESS.md` (slice status).

---

## 1. What this system is

A library-first ESP32 firmware (`lib/MeshClusterCore`) for **multi-cluster control and monitoring**:

- **Cluster** = one physical zone with one **Gateway Node** and zero or more **Edge Nodes**.
- **Gateway Node** hosts:
  - Wi-Fi Access Point (SoftAP) for local access
  - Web dashboard at `http://mesh.local` and `http://192.168.4.1`
  - ESP-NOW local cluster bus
  - LoRa bridge to other gateways/clusters
- **Edge Node** hosts:
  - Pre-configured sensors and actuators/controls
  - ESP-NOW local cluster bus (no AP, no LoRa)

### Key behaviors (as implemented)
- **Delta sync** (only changed state is transmitted) with schema versioning.
- **Lamport logical clocks** (`(clock, writer_id)`) for deterministic conflict resolution.
- **Duplicate/stale suppression** to prevent loops/broadcast storms.
- **Offline hold-and-apply (newest-wins)** for commands to unreachable nodes.
- **Timers execute on the owning node** (survive dashboard/LoRa outages); new command cancels/replaces active timer.
- **Safe control surface**: only pre-declared config keys/pins are allowed (no raw runtime pin control).
- **Multi-hop LoRa forwarding** with deduplication and reconnect backoff.

---

## 2. Repository layout (important paths)

- `AGENTS.md` — full engineering spec and casebook (`C-01`..`C-14`)
- `PROGRESS.md` — implementation status and verification log
- `platformio.ini` — PlatformIO environments (per-node build targets)
- `esp` — helper script for build/push/monitor
- `fleet_registry.csv` — human-maintained mapping of physical nodes to configs
- `include/configs/` — **single per-node config files** (one file per physical node)
- `src/main.cpp` — firmware entrypoint (wires config, engine, AP/portal, LoRa bridge, NVS clock floor)
- `lib/MeshClusterCore/` — reusable core library
- `test/host/` — host-side unit/integration tests (`test_slice1.cpp`..`test_slice5.cpp`, `test_casebook.cpp`)

---

## 3. Prerequisites

### Hardware
- ESP32 V1 DevKit (Type-C) boards (Gateways and Edges)
- LoRa radio module on **Gateway** nodes (supported in code: SX1278/SX1276/SX1262; default configs use SX1278)
- Sensors/actuators wired only to GPIOs declared in the node config

### Software / tools
- **PlatformIO Core CLI** (`pio`) installed and on PATH
- USB serial access to ESP32 boards
- For serial monitor via helper script: `picocom` (or use `pio device monitor`)
- For host tests: a native C++ toolchain supported by PlatformIO (`g++`/`clang++` on Linux)

> Note: This project is built/flashed with PlatformIO CLI (`pio run ...`), not Arduino IDE.

---

## 4. Quick start (build, flash, monitor)

From the project root:

```bash
# Build a gateway firmware
pio run -e gw_cluster1

# Build an edge firmware
pio run -e edge_cluster1_a

# Upload (replace port as needed)
pio run -e gw_cluster1 -t upload --upload-port /dev/ttyUSB0

# Serial monitor
pio device monitor -p /dev/ttyUSB0 -b 115200
```

### Using the included helper script (`./esp`)

```bash
# Build
./esp build gw_cluster1

# Build + upload
./esp push edge_cluster1_a /dev/ttyUSB0

# Monitor (picocom)
./esp monitor /dev/ttyUSB0

# Build + upload + monitor
./esp run gw_cluster1 /dev/ttyUSB0
```

Defaults (can be overridden via env/args):
- `ESP_ENV` (default `esp32doit-devkit-v1`)
- `ESP_PORT` (default `/dev/ttyUSB0`)
- `ESP_BAUD` (default `115200`)

Examples:
```bash
ESP_PORT=/dev/ttyACM0 ./esp run gw_cluster2
./esp push edge_cluster2_a /dev/ttyUSB1
```

---

## 5. Per-node configuration (the main customization point)

Each physical node has **one config file** in `include/configs/`. PlatformIO environments select which config is compiled via `-DMESH_NODE_CONFIG=...`.

### 5.1 Existing example configs
- `include/configs/gw_cluster1.h` (Gateway, cluster `c1`, node `gw_c1`, LoRa enabled)
- `include/configs/edge_cluster1_a.h` (Edge, cluster `c1`, node `edge_c1_a`)
- `include/configs/gw_cluster2.h` (Gateway, cluster `c2`, node `gw_c2`, LoRa enabled)
- `include/configs/edge_cluster2_a.h` (Edge, cluster `c2`, node `edge_c2_a`)

### 5.2 What to edit in a node config

Open the node's config file and adjust the fields in `buildNodeConfig()`.

#### Identity and role
- `cfg.node_id` — unique node ID (max 15 chars recommended; system uses bounded IDs)
- `cfg.cluster_id` — cluster ID (e.g., `c1`)
- `cfg.role` — `meshcore::NodeRole::Gateway` or `meshcore::NodeRole::Edge`

#### Wi-Fi / cluster bus
- `cfg.wifi_channel` — **fixed channel** used for ESP-NOW and (on gateway) SoftAP coexistence.
  - All nodes in the same cluster **must use the same channel**.
- `cfg.ap_ssid` — Gateway AP SSID (default example: `MeshCluster`)
- `cfg.ap_password` — `""` for open AP, or >= 8 chars for WPA2

#### Timing
- `cfg.heartbeat_ms` — local heartbeat interval
- `cfg.local_timeout_ms` — local peer offline timeout
- `cfg.remote_timeout_ms` — remote (LoRa-synced) node stale/offline timeout

#### Sensors (`SensorSpec`)
Each sensor entry defines a named, readable value:
- `key` — unique sensor key on that node (pre-declared name used by API/UI)
- `kind` — `DigitalInput`, `AnalogRaw`, `AnalogPercent`, `Simulated`
- `pin` — GPIO pin (must be allowed/safe for the role)
- `pullup` — enable pullup for digital inputs (as applicable)
- `deadband` — minimum change required before emitting a delta
- `poll_ms` — polling interval
- `scale`, `offset` — conversion parameters (implementation-specific usage)

#### Controls (`ControlSpec`)
Each control entry defines a named actuator/capability:
- `key` — unique control key on that node
- `capability` — `ControlMode::Binary` or `ControlMode::Range`
  - Timed behavior is supported as a command mode on controls (see API section); the owning node handles timer expiry.
- `pin` — GPIO pin (must be declared/allowed)
- `active_low` — invert logic for binary outputs
- `safe_boot_value` — value applied at boot (safe default)
- `post_timer_value` — value applied when a timed command expires
- `pwm_channel`, `pwm_freq_hz`, `min_duty`, `max_duty` — PWM/range settings
- `max_duration_ms` — max allowed timed duration (validated)

#### LoRa (Gateway only)
- `cfg.lora.enabled = true/false`
- `cfg.lora.chip` — `SX1278` / `SX1276` / `SX1262`
- Radio params: `freq_mhz`, `bandwidth_khz`, `spreading_factor`, `coding_rate`, `tx_power_dbm`
- SPI/pins: `sck`, `miso`, `mosi`, `ss`, `dio0`, `rst`, `busy` (needed for SX1262)

### 5.3 Safety/validation rules (important)
The firmware validates config at boot (`ConfigValidator` / engine init). If invalid, the node enters a fault state (status LED fault blink pattern) and logs the reason over serial.

Enforced safety expectations include:
- Only declared sensor/control keys are controllable
- Only allowed GPIO pins are used (ESP32 constraints respected)
- Duplicate keys/pins/PWM channels are rejected
- Input-only / unsafe pins are rejected for outputs
- Out-of-range command values are rejected/clamped by validation rules (per implementation/spec)

**Do not** attempt to control undeclared/raw GPIOs at runtime; the API will reject unknown keys.

---

## 6. Fleet registry (map hardware to configs)

`fleet_registry.csv` is the human-maintained manifest that maps physical boards to firmware configs.

Current columns:
`node_id,cluster_id,role,efuse_mac,config_file,pio_env,notes`

### Recommended workflow
1. Flash a node with its intended config.
2. Open serial monitor at `115200`.
3. Read the boot banner line showing the eFuse MAC (e.g. `Wi-Fi Ch: ... | eFuse MAC: ...`).
4. Record that MAC in `fleet_registry.csv` for the physical board label.
5. Keep the CSV updated whenever a board is repurposed or decommissioned.

This avoids flashing the wrong config to the wrong physical ESP32.

---

## 7. Add a new node / cluster (step-by-step)

### 7.1 Add an Edge Node to an existing cluster
1. Copy an existing edge config, e.g.:
   - `include/configs/edge_cluster1_a.h` -> `include/configs/edge_cluster1_b.h`
2. Edit:
   - `node_id` (unique)
   - `cluster_id` (same cluster)
   - `wifi_channel` (must match cluster gateway)
   - sensor/control specs and pins
3. Add a PlatformIO env in `platformio.ini`:
   ```ini
   [env:edge_cluster1_b]
   build_flags =
     -DMESH_NODE_CONFIG=configs/edge_cluster1_b.h
   ```
4. Add a row to `fleet_registry.csv`.
5. Build/flash:
   ```bash
   pio run -e edge_cluster1_b -t upload --upload-port /dev/ttyUSBX
   ```

### 7.2 Add a new cluster (Gateway + Edges)
1. Create a gateway config (copy `gw_cluster1.h`) and set:
   - new `cluster_id` / `node_id`
   - cluster AP/channel settings
   - LoRa config (enabled on gateway)
2. Create one or more edge configs for that cluster (same `cluster_id` and `wifi_channel`).
3. Add PlatformIO envs for each node.
4. Update `fleet_registry.csv`.
5. Flash gateway first, then edges.

### 7.3 Build with a one-off config override (without adding an env)
You can override the config at build time:
```bash
PLATFORMIO_BUILD_FLAGS="-DMESH_NODE_CONFIG=configs/edge_cluster2_a.h" pio run -e esp32doit-devkit-v1
```
(Prefer dedicated envs for repeatability; the override is useful for quick experiments.)

---

## 8. Operating the system (dashboard)

## 8.1 Connect to a Gateway AP
- Power a Gateway node.
- On your phone/laptop, connect to the gateway Wi-Fi AP (default SSID in sample configs: `MeshCluster`).
- If the AP is open in config, no password is required.

> The dashboard is served locally by the gateway. This system does **not** use captive portal DNS hijacking and does **not** route your internet through the ESP32.

## 8.2 Open the dashboard
Try:
- `http://mesh.local` (mDNS)
- Fallback: `http://192.168.4.1`

Both should serve the same dashboard.

## 8.3 What the dashboard shows
The UI polls `/api/state` and displays:
- Gateway/cluster identity, clock, pending count, heap
- LoRa status (`enabled/connected`, tx/rx/relay/dedup counters)
- Per-node cards with:
  - `ONLINE` / `OFFLINE`
  - `STALE` marker (when applicable)
  - Sync freshness/source/hops/age
  - Sensor values
  - Control reported state
  - **Pending Desired State** badge when a command is queued for an offline node
- Controls:
  - Binary controls: `ON`, `OFF`, `Timed`
  - Range controls: slider + `Set`
- **Forget Node** button for offline, decommissioned nodes

The dashboard is designed to be lightweight (no CDN dependencies) for ESP32-hosted use.

---

## 9. HTTP JSON API (Gateway)

The gateway serves a small JSON API (used by the dashboard). You can also call it directly.

### 9.1 `GET /api/state`
Returns the current cluster/gateway snapshot, including known nodes, sensors, controls, pending commands, and LoRa health.

Example:
```bash
curl http://192.168.4.1/api/state
```

Useful fields (high level):
- `gateway_id`, `cluster_id`, `uptime_ms`, `free_heap`, `clock`, `pending_count`
- `lora`: `enabled`, `connected`, `tx`, `rx`, `relay`, `dedup_drops`, `next_retry_ms`
- `nodes[]`: identity, reachability, freshness/source/hops/age, sensors, controls
- `controls[]` entries include reported state and either pending desired state or last desired state

### 9.2 `POST /api/command`
Sends a control command to a target node/control key.

Request body:
```json
{
  "node_id": "edge_c1_a",
  "key": "pump",
  "mode": "binary",
  "value": 1,
  "duration_ms": 0
}
```

Fields:
- `node_id` (string, required)
- `key` (string, required) — must exist in the target node config
- `mode` (string, required): `"binary"`, `"timed"`, or `"range"`
- `value` (number, required)
  - binary: typically `0` or `1`
  - range: `0..100` (percent)
  - timed: value to apply during the timed period (commonly `1` for binary actuators)
- `duration_ms` (number, optional; required/meaningful for timed mode)

Responses (typical):
- `200` + `"status":"applied"` (local target applied)
- `200` + `"status":"dispatched"` (sent toward target)
- `202` + `"status":"pending"` (target offline; newest-wins pending stored)
- `400` invalid mode/value/payload
- `404` unknown node/key

Examples:
```bash
# Turn pump ON
curl -X POST http://192.168.4.1/api/command \
  -H 'Content-Type: application/json' \
  -d '{"node_id":"edge_c1_a","key":"pump","mode":"binary","value":1}'

# Timed pump ON for 10 seconds (owner node will auto-expire)
curl -X POST http://192.168.4.1/api/command \
  -H 'Content-Type: application/json' \
  -d '{"node_id":"edge_c1_a","key":"pump","mode":"timed","value":1,"duration_ms":10000}'

# Set range control to 60%
curl -X POST http://192.168.4.1/api/command \
  -H 'Content-Type: application/json' \
  -d '{"node_id":"edge_c1_a","key":"fan","mode":"range","value":60}'
```

### 9.3 `POST /api/forget`
Forgets a **decommissioned/offline** node from the local state view (and propagates forget/tombstone semantics through the system).

Request body:
```json
{"node_id":"edge_c1_a"}
```

Notes:
- Only valid for nodes that are safe to forget (e.g., offline/unknown per engine rules).
- Use this after physically removing/replacing a node to keep the dashboard/state clean.

Example:
```bash
curl -X POST http://192.168.4.1/api/forget \
  -H 'Content-Type: application/json' \
  -d '{"node_id":"edge_c1_a"}'
```

---

## 10. Runtime behavior you should expect (operational semantics)

### 10.1 State sync and conflict resolution
- Every emitted local change increments the node Lamport clock.
- Incoming updates are accepted only if `(clock, writer_id)` is newer.
- Duplicates/older packets are discarded (and not rebroadcast), preventing loops.

### 10.2 Offline commands (newest-wins)
- If a target is offline, the gateway stores a **Pending Desired State**.
- If multiple commands are issued for the same `(node_id, control_key)` while offline, only the **latest** is kept.
- When the node comes back online, pending commands are flushed/applied if still valid.
- Stale pending commands do not override newer authoritative state.

### 10.3 Timers
- Timed commands run on the **owning node**.
- If a new command arrives during an active timer, it **cancels/replaces** the timer.
- On expiry, the node applies the configured `post_timer_value` and reports the new state.

### 10.4 LoRa disconnect/reconnect
- If LoRa is disconnected, local cluster operation continues (AP/dashboard/local control still work).
- Remote nodes may become `stale/offline` based on timeouts.
- Bridge uses backoff reconnect and deduplicated delta sync on recovery.

### 10.5 Config/boot safety
- Invalid config causes boot fault (logged on serial; status LED fault blink pattern).
- Only declared keys/pins are accepted.
- Safe boot values are applied to controls at startup.

---

## 11. Testing and verification

### 11.1 Host (native) tests
The repo includes host tests under `test/host/` covering slices and the casebook.

If you have a PlatformIO `native` test setup configured in your environment, run the specific test files/environments used by your workflow. (This repo's `platformio.ini` currently defines ESP32 build envs; host tests are compiled/run via PlatformIO test tooling in the project's development workflow.)

Typical pattern (if/when a native env is configured):
```bash
pio test -e native
```

The project progress log records passing host suites for:
- `test_slice1.cpp` .. `test_slice5.cpp`
- `test_casebook.cpp` (`C-01`..`C-14`)

### 11.2 Firmware build verification
Build all configured node environments:
```bash
pio run -e gw_cluster1
pio run -e edge_cluster1_a
pio run -e gw_cluster2
pio run -e edge_cluster2_a
```

---

## 12. Troubleshooting

### `pio: command not found`
- Install PlatformIO Core CLI and ensure `pio` is on your PATH.

### Upload fails / wrong serial port
- Check the port (`/dev/ttyUSB0`, `/dev/ttyACM0`, etc.).
- Verify USB cable supports data.
- Ensure your user has serial device permissions (Linux udev/groups).
- Try specifying the port explicitly:
  ```bash
  pio run -e gw_cluster1 -t upload --upload-port /dev/ttyUSB0
  ```

### Dashboard does not open on `mesh.local`
- Use the fallback IP: `http://192.168.4.1`
- Confirm you are connected to the gateway AP (not your normal Wi-Fi)
- Some client OSes delay mDNS; fallback is expected to work

### Node boots to fault / controls not working
- Open serial monitor at `115200` and read the boot banner/error.
- Common causes:
  - invalid GPIO/pin assignment
  - duplicate key/pin/PWM channel
  - bad config values
- Fix the node's config file in `include/configs/` and rebuild/flash.

### Commands return `unknown_node` / `unknown_key`
- Check `/api/state` for the exact `node_id` and control `key`.
- Only pre-declared config keys are valid.

### Command accepted as `pending` but not applied immediately
- Target node is offline/stale.
- This is expected: newest-wins pending state will apply on reconnect.

### LoRa shows disconnected
- Verify gateway LoRa wiring/pins match the config.
- Verify radio chip/frequency/SF/BW/CR settings match across gateways.
- Check serial logs for LoRa init/connect status.
- Local cluster control should still continue while LoRa is down.

### ESP-NOW nodes not discovering each other
- Ensure all nodes in the same cluster use the same `wifi_channel`.
- Ensure gateway and edges are on the same cluster config/channel and within RF range.
- Confirm nodes are booted with the intended config (`Config:` line in serial banner).

---

## 13. Operational checklist (recommended)

Before field use:
- [ ] Assign unique `node_id`s and correct `cluster_id`s
- [ ] Confirm fixed Wi-Fi channel per cluster
- [ ] Validate all sensor/control pins and safe boot values
- [ ] Flash each board with the correct env/config
- [ ] Record eFuse MACs in `fleet_registry.csv`
- [ ] Verify dashboard access via `mesh.local` and `192.168.4.1`
- [ ] Verify command path (local + remote/LoRa if used)
- [ ] Verify offline pending + reconnect behavior
- [ ] Verify timed command expiry on owning node

---

## 14. Minimal LED demo: one Gateway + one Leaf/Esp (no LoRa)

This is the smallest working setup: one Gateway serves the web page, and one Leaf/Edge is controlled over ESP-NOW. Both boards use the ESP32 DevKit onboard LED (GPIO 2), exposed as a control key named `led`. LoRa is disabled.

Files prepared for this:
- `include/configs/led_gateway.h` — node `led_gw`, cluster `led_cluster`, Gateway role, AP `MeshCluster`, LoRa disabled
- `include/configs/led_leaf.h` — node `led_leaf`, cluster `led_cluster`, Edge/Leaf role, LoRa disabled
- `platformio.ini` environments `led_gateway` and `led_leaf`

Note: `status_led_pin` is set to `-1` in both configs because the built-in LED on GPIO 2 is used as a controllable `led` output.

### Step 1 — Build and flash the Gateway
```bash
pio run -e led_gateway -t upload --upload-port /dev/ttyUSB0
pio device monitor -p /dev/ttyUSB0 -b 115200
```

Confirm in the serial boot banner:
- `Node ID: led_gw`
- `Cluster: led_cluster`
- `Role: Gateway`
- `Config: configs/led_gateway.h`

### Step 2 — Build and flash the Leaf/Edge
```bash
pio run -e led_leaf -t upload --upload-port /dev/ttyUSB1
pio device monitor -p /dev/ttyUSB1 -b 115200
```

Confirm:
- `Node ID: led_leaf`
- `Cluster: led_cluster`
- `Role: Edge`
- `Config: configs/led_leaf.h`

> Use the correct USB ports for your machine (e.g. `/dev/ttyACM0`). If only one board is connected at a time, flash one, then the other.

### Step 3 — Power both boards and connect to the Gateway AP
1. Keep both boards powered.
2. On your phone/laptop, open Wi-Fi settings and connect to AP:
   - SSID: `MeshCluster`
   - Password: none (open AP by default)
3. Open the dashboard:
   - `http://192.168.4.1` (most reliable)
   - or `http://mesh.local` (mDNS, if supported by your OS)

### Step 4 — Confirm both nodes are visible
On the dashboard, you should see two node cards:
- `led_gw` — the Gateway itself (`local`)
- `led_leaf` — the Leaf/Edge (should show `ONLINE` after a few seconds)

If `led_leaf` shows `OFFLINE`, wait a few seconds and refresh; ensure it is powered and both use the same Wi-Fi channel (configs use channel `6`).

### Step 5 — Turn LEDs ON/OFF from the web page
For each node card:
- Find the control row named `led`
- Click `ON` to turn that board's built-in LED on
- Click `OFF` to turn it off

Repeat for both `led_gw` and `led_leaf`.

### Step 6 — Optional: control via API
From a device connected to the gateway AP:
```bash
# Gateway onboard LED ON
curl -X POST http://192.168.4.1/api/command \
  -H 'Content-Type: application/json' \
  -d '{"node_id":"led_gw","key":"led","mode":"binary","value":1}'

# Gateway onboard LED OFF
curl -X POST http://192.168.4.1/api/command \
  -H 'Content-Type: application/json' \
  -d '{"node_id":"led_gw","key":"led","mode":"binary","value":0}'

# Leaf onboard LED ON
curl -X POST http://192.168.4.1/api/command \
  -H 'Content-Type: application/json' \
  -d '{"node_id":"led_leaf","key":"led","mode":"binary","value":1}'

# Leaf onboard LED OFF
curl -X POST http://192.168.4.1/api/command \
  -H 'Content-Type: application/json' \
  -d '{"node_id":"led_leaf","key":"led","mode":"binary","value":0}'
```

### LED polarity note
The sample configs set `active_low = false`, which assumes the LED turns on when GPIO 2 is HIGH (typical DOIT ESP32 DevKit V1 onboard LED behavior for many boards). If your board's onboard LED appears inverted (ON when you click OFF), set `active_low = true` in both config files, rebuild, and reflash:
```cpp
{"led", meshcore::ControlMode::Binary, 2, true, 0.0f, 0.0f, 0, 5000, 0, 255, 3600000UL},
```

---

## 15. Extending the system (developer notes)

When adding features, preserve the core invariants from `AGENTS.md`:
- Delta-only sync by default
- Lamport ordering + dedup/tombstones
- No raw runtime pin control
- Timers owned by the node
- Bounded queues/buffers (ESP32 memory constraints)
- No captive portal hijacking / no internet routing through AP

Typical extension points:
- `include/configs/*.h` for node capabilities
- `lib/MeshClusterCore/src/*` for protocol/state/transport/portal logic
- `test/host/*` for host-side regression coverage
