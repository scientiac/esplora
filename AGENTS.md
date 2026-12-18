# AGENTS.md — Multi-Cluster ESP32 & LoRa Control Library

## 1. Document Role & Requirement Keywords
This file is the authoritative engineering guide and complete specification for building, testing, and maintaining the **Multi-Cluster ESP32 & LoRa Control & Monitoring System**.

* **SHALL:** Mandatory requirement that the implementation **must** satisfy.
* **SHOULD:** Recommended practice for robustness, maintainability, or longevity unless constrained.
* **MAY:** Optional capability.

---

## 2. Executive Summary & Evolution Context
* **Target Hardware:** ESP32 V1 DevKit (Type-C) nodes, with external LoRa radio modules mounted on Gateway Nodes.
* **Build & Monitor Toolchain:** PlatformIO Core CLI (`pio run`, `pio run -t upload`, `pio device monitor`).
* **Architectural Goal:** Build a reusable, library-first C++ framework (for example, `lib/MeshClusterCore`) that abstracts low-level synchronization, delta serialization, deduplication, multi-hop LoRa forwarding, offline hold-and-apply queues, timers, and AP/mDNS web serving behind a clean declarative API.
* **Design Lineage:** Evolved from an initial `painlessMesh` + `Preferences` serial chat node (`sixsense`, port `5555`) and unified `clusterMap` + 5-second onboard LED diagnostic prototype into a clean-slate, library-first multi-cluster architecture.
* **Explicit Non-Goals (Out of Scope):**
  * Captive portal DNS catch-all hijacking or HTTPS probe spoofing **SHALL NOT** be used.
  * Routing laptop internet traffic through the ESP32 AP while connected to that AP is out of scope.
  * Raw/undeclared runtime GPIO pin control **SHALL NOT** be allowed.

---

## 3. Definitions & Exact Terminology
* **Cluster:** A local group of ESP32 V1 DevKit nodes operating in one physical zone, containing one Gateway Node and zero or more Edge Nodes.
* **Gateway Node (Cluster Head):** A designated ESP32 V1 DevKit in a cluster that hosts the cluster Wi-Fi Access Point (AP), serves the local web dashboard (`http://mesh.local` and `http://192.168.4.1`), and bridges state and control traffic over LoRa across clusters.
* **Edge Node (Leaf Node):** An ESP32 V1 DevKit in a cluster that reads pre-configured sensors and executes pre-configured output/actuator controls without hosting the web dashboard or LoRa radio.
* **LoRa Link:** The wireless sub-GHz radio connection between Gateway Nodes of different clusters.
* **Multi-Hop / Relay LoRa Forwarding:** Forwarding a state or command update across one or more intermediate Gateway Nodes when source and destination clusters are not within direct single-hop LoRa range.
* **Pre-Named Control Item:** A named actuator, relay, motor, or pin capability explicitly defined in a node's single per-node configuration file.
* **State Entry:** The complete record for a single node, including identity, cluster ID, Lamport logical clock, writer ID, reachability (`online`/`offline`), freshness/source metadata, sensor values, and control states.
* **Cluster State Table:** The unified collection of all known State Entries across all clusters, including the local node's own State Entry.
* **Desired State:** The target control setting requested by a user, API call, or automation rule.
* **Reported State:** The actual hardware state confirmed by the owning node.
* **Pending Desired State:** A Desired State held for an `offline` node; only the most recent Desired State for a given `(node_id, control_key)` is retained (newest-wins).
* **Delta Sync:** Transmitting only changed State Entries (or changed fields) rather than full cluster dumps to preserve LoRa airtime, timing margins, and reliability.
* **Lamport Logical Clock:** A monotonic integer counter (`max(local_clock, incoming_clock) + 1`) paired with a `writer_id` tie-breaker to order state updates without wall-clock time or timer synchronization.
* **Loop (Broadcast Storm):** Repeatedly re-sending the same or older state update back and forth between nodes or across the Wi-Fi/cluster and LoRa boundary.
* **Deadlock:** A condition in which two or more tasks, callbacks, mutexes, or hardware actions wait indefinitely for each other and halt progress.
* **Node Registry / Fleet Map:** A human-maintained mapping record (manifest/table outside firmware logic) linking each physical ESP32's eFuse MAC/label to its cluster, role, and configuration file.

---

## 4. Official-First Dependency & Library Policy
1. **Core ESP32 & Networking SHALL** rely on official `arduino-esp32` / ESP-IDF primitives (`WiFi`, `esp_now.h`, `ESPmDNS`, `WebServer`, `Preferences`/NVS, `esp_timer`, FreeRTOS queues/mutexes).
2. **Local Cluster Bus SHALL** default to **ESP-NOW** (`esp_now.h`) behind an internal adapter interface so local transport can still be swapped in tests or future revisions without changing state logic.
3. **Serialization SHALL** use `ArduinoJson` (v7+ API conventions) encapsulated behind internal helpers.
4. **LoRa Transport SHALL** sit behind a thin driver interface (defaulting to **RadioLib** or an official/vendor-supported transceiver driver).
5. **Schema Versioning:** Every serialized state/delta frame **SHALL** include a compact protocol/schema version for rolling upgrades.

---

## 5. System Architecture & Scaling Rules
* **Fixed-Channel Coexistence:** On every Gateway Node, the SoftAP and ESP-NOW bus **SHALL** share the same fixed 2.4 GHz Wi-Fi channel; Edge Nodes **SHALL** lock to that same channel for ESP-NOW TX/RX.
* **Callback Safety:** ESP-NOW receive/send callbacks **SHALL** only enqueue/flag bounded data and **SHALL NOT** perform flash I/O, blocking calls, or direct LoRa SPI transactions.
* **Frame Budget:** Local ESP-NOW deltas **SHALL** stay within the 250-byte payload limit.

---

## 6. State Synchronization, Control Modes & Offline Semantics

### 6.1 Lamport Ordering & Loop Prevention
* **Delta Sync SHALL be the default** over both ESP-NOW (within a cluster) and LoRa (across clusters).
* Every local state change **SHALL** increment the originating node's Lamport clock before emitting a delta.
* Incoming state/delta updates for `target_id` **SHALL** be accepted only if `(incoming.clock, incoming.writer_id) > (stored.clock, stored.writer_id)`.
* Equal, duplicate, or older updates **SHALL** be discarded immediately without re-broadcasting across ESP-NOW or LoRa.

### 6.2 Control Modes
1. **Binary Switching:** On/off control for relays, lights, and digital outputs.
2. **Timed Execution:** Active for duration `T`, then returns to configured post-timer state and increments the Lamport clock. Timers **SHALL** execute on the **owning ESP node** so expiration still occurs during dashboard/LoRa outages. **Cancel/Replace SHALL apply** when a new command arrives during an active timer.
3. **Range / Proportional Control:** Normalized **`0–100%`** scale in state and APIs, mapped internally to hardware limits.
4. **Extensibility:** Command schemas **SHALL** accommodate future control modes cleanly.

### 6.3 Offline Hold-and-Apply (Newest-Wins)
1. Commands targeting an `offline` node **SHALL** be stored as **Pending Desired State** rather than failing.
2. Multiple commands targeting the same `(node_id, control_key)` while offline **SHALL** replace earlier pending entries so **only the newest Desired State is held and applied**.
3. On reconnection, pending Desired States **SHALL** be delivered and applied subject to Lamport ordering so newer authoritative states are never clobbered by stale pending entries.

---

## 7. Dashboard Access & Health Visibility
* Each Gateway Node **SHALL** expose a Wi-Fi AP reachable by phones, tablets, and laptops across operating systems without captive portal interception.
* Each Gateway Node **SHALL** use the same local access identity—`http://mesh.local` (mDNS) with `http://192.168.4.1` fallback—since clusters are spatially separated members of the same network.
* Connecting to **any** cluster's AP **SHALL** provide unified multi-cluster visibility (subject to current LoRa connectivity).
* The dashboard **SHALL** display (within ESP32 memory limits):
  * `online` / `offline` reachability per node.
  * Distinct **Pending Desired State** vs. **Last Reported State** indicators.
  * Sync freshness/source indicators (local vs. LoRa/hop origin and age).
  * A **Forget Node** action for permanently decommissioned nodes.
* **Diagnostic LED Guidance (Optional/Reference):** Where onboard LED diagnostics are enabled, non-blocking patterns may indicate fault/disconnect states or connected peer counts without using `delay()`.

---

## 8. Complete Operational Casebook (Required Test Scenarios)

| Case | Scenario | Required Behavior |
| :--- | :--- | :--- |
| **C-01** | Local sensor change beyond deadband | Update own entry, increment Lamport clock, emit delta; Gateway relays over LoRa; peers merge if newer. Unchanged values do not transmit. |
| **C-02** | Duplicate / stale / echoed packet | Discard immediately; no re-broadcast, no clock regression. |
| **C-03** | Concurrent conflicting commands across clusters | Deterministic `(clock, writer_id)` ordering converges all nodes without deadlock or oscillation. |
| **C-04** | Edge Node power loss or crash | Other nodes and Gateway keep running; dead node becomes `offline` after timeout while keeping last-known reported state. |
| **C-05** | Command to offline node + overwrite before recovery | Newest-wins replaces earlier pending command; UI shows Pending vs. Reported; applies on reconnect if Lamport-valid. |
| **C-06** | Stale pending command vs. newer state | Lamport check prevents older pending entry from overwriting newer authoritative state. |
| **C-07** | LoRa link disconnect / radio unplugged | Autonomous local mode per cluster; local AP/dashboard and local I/O continue; remote nodes marked `offline`/`stale`; non-blocking backoff reconnect runs. |
| **C-08** | LoRa reconnect across 2 to N clusters | Delta + deduplicated sync converges clusters without broadcast storms. |
| **C-09** | Timed control + disconnect + replacement command | Owning node expires timer on time during outage; new command cancels and replaces active timer. |
| **C-10** | Out-of-range value or undeclared pin/key | Reject or clamp safely; undeclared pins/keys never mutate hardware. |
| **C-11** | Add/remove sensor, relay, or motor | Edit only that node's config file; verify Fleet Registry; flash via PlatformIO Core CLI. |
| **C-12** | Decommission node | Node ages to `offline`; operator uses Forget Node; Fleet Registry updated. |
| **C-13** | mDNS delay/failure on client OS | Fallback to `http://192.168.4.1` serves the identical dashboard. |
| **C-14** | Multi-day uptime & heap stability | Bounded queues, fixed tables, reused JSON buffers, and non-blocking handlers prevent leaks/watchdog resets. |

---

## 9. Agent Build Workflow, Commits & Handoffs
1. **Build in Incremental Slices:**
   * **Slice 1:** Host-testable Core State, Lamport merge, delta diffing, newest-wins pending queue, cancel/replace timers.
   * **Slice 2:** Single-file per-node config, pin allow-list, safe boot defaults, binary/timed/normalized-range hardware driver.
   * **Slice 3:** Local cluster discovery, heartbeats, `online`/`offline` timeouts, forget-node support.
   * **Slice 4:** Gateway AP, mDNS (`mesh.local`), `192.168.4.1` fallback, JSON API, web UI with Pending/Reported/freshness badges.
   * **Slice 5:** LoRa bridge adapter (`RadioLib`-first), delta framing, deduplication, backoff reconnect, 2-to-N cluster scaling.
2. **PlatformIO Core CLI Discipline:** Support swapping/selecting the active per-node config before `pio run -t upload`, paired with a Fleet Registry mapping eFuse MAC/label -> cluster -> role -> config file.
3. **State Tracking & Git Hygiene:** Keep `PROGRESS.md` updated alongside `AGENTS.md`. Use small, incremental git commits scoped to one slice/change, and **do NOT add AI co-authored trailers** (`Co-Authored-By`).
4. **Pre-Completion Verification:** Confirm hardware isolation, pin safety, Edge Node crash resilience, LoRa disconnect/reconnect autonomy, storm-free deduplication, and all Casebook scenarios `C-01` through `C-14`.
