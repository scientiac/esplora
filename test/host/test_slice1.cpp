#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "DeltaCodec.h"
#include "MeshTypes.h"
#include "StateTable.h"
#include "TimerManager.h"

using namespace meshcore;

static int g_testsRun = 0;

#define RUN_TEST(fn)                                    \
  do {                                                  \
    std::printf("  [RUN ] %s\n", #fn);                  \
    fn();                                               \
    ++g_testsRun;                                       \
    std::printf("  [PASS] %s\n", #fn);                  \
  } while (0)

void test_lamport_ordering_and_tiebreak() {
  LamportStamp a, b, c;
  a.set(10, "gw1");
  b.set(10, "gw2");
  c.set(11, "gw1");

  assert(b > a);
  assert(!(a > b));
  assert(c > b);
  assert(a == a);
  assert(a != b);

  LamportClock clk("node1", 5);
  LamportStamp s1 = clk.tick();
  assert(s1.clock == 6);
  assert(strEqual(s1.writer_id, "node1"));

  LamportStamp s2 = clk.tickAfter(20);
  assert(s2.clock == 21);
  assert(clk.current() == 21);
}

void test_sensor_deadband_and_delta_c01_c02() {
  StateTable tbl;
  assert(tbl.initLocalNode("edge1", "cl1", NodeRole::Edge, 1000));
  assert(tbl.registerLocalSensor("temp", 0.5f));

  LamportStamp st1;
  // First reading always emits
  assert(tbl.updateLocalSensor("temp", 22.0f, &st1));
  assert(st1.clock == 1);

  // Within deadband (|22.3 - 22.0| = 0.3 < 0.5): suppressed
  assert(!tbl.updateLocalSensor("temp", 22.3f));
  assert(tbl.clock().current() == 1);

  // Cumulative drift beyond deadband (|22.6 - 22.0| = 0.6 >= 0.5): emits
  LamportStamp st2;
  assert(tbl.updateLocalSensor("temp", 22.6f, &st2));
  assert(st2.clock == 2);

  // Peer merging (C-01 & C-02)
  StateTable peer;
  assert(peer.initLocalNode("gw1", "cl1", NodeRole::Gateway, 1000));
  assert(peer.mergeSensorDelta("edge1", "cl1", "temp", 22.6f, st2,
                               SyncSource::EspNow, 0, 1200) == DeltaMergeResult::Accepted);

  // Duplicate or older packet discarded immediately (C-02)
  assert(peer.mergeSensorDelta("edge1", "cl1", "temp", 22.6f, st2,
                               SyncSource::EspNow, 0, 1300) ==
         DeltaMergeResult::DiscardedDuplicateOrStale);
  assert(peer.mergeSensorDelta("edge1", "cl1", "temp", 22.0f, st1,
                               SyncSource::EspNow, 0, 1400) ==
         DeltaMergeResult::DiscardedDuplicateOrStale);
  const NodeEntry* e = peer.findNode("edge1");
  assert(e != nullptr);
  assert(std::fabs(e->sensors[0].value - 22.6f) < 1e-4f);
}

void test_concurrent_conflict_convergence_c03() {
  StateTable nodeA1;
  StateTable nodeA2;
  assert(nodeA1.initLocalNode("edge1", "cl1", NodeRole::Edge, 1000));
  assert(nodeA1.registerLocalControl("pump", ControlMode::Binary, 0.0f));
  assert(nodeA2.initLocalNode("edge1", "cl1", NodeRole::Edge, 1000));
  assert(nodeA2.registerLocalControl("pump", ControlMode::Binary, 0.0f));

  LamportStamp cmdGw1;
  cmdGw1.set(10, "gw1");
  LamportStamp cmdGw2;
  cmdGw2.set(10, "gw2");

  // Node 1 receives gw1 then gw2
  bool apply = false;
  assert(nodeA1.mergeControlDesired("edge1", "cl1", "pump", ControlMode::Binary, 1.0f, 0,
                                    cmdGw1, SyncSource::EspNow, 0, 1100, &apply) ==
         DeltaMergeResult::Accepted);
  assert(apply);
  assert(nodeA1.mergeControlDesired("edge1", "cl1", "pump", ControlMode::Binary, 0.0f, 0,
                                    cmdGw2, SyncSource::LoRa, 1, 1150, &apply) ==
         DeltaMergeResult::Accepted);
  assert(apply);

  // Node 2 receives gw2 then gw1 -> gw1 must be discarded
  assert(nodeA2.mergeControlDesired("edge1", "cl1", "pump", ControlMode::Binary, 0.0f, 0,
                                    cmdGw2, SyncSource::LoRa, 1, 1100, &apply) ==
         DeltaMergeResult::Accepted);
  assert(apply);
  assert(nodeA2.mergeControlDesired("edge1", "cl1", "pump", ControlMode::Binary, 1.0f, 0,
                                    cmdGw1, SyncSource::EspNow, 0, 1150, &apply) ==
         DeltaMergeResult::DiscardedDuplicateOrStale);
  assert(!apply);

  assert(nodeA1.localNode()->controls[0].desired_value == 0.0f);
  assert(nodeA2.localNode()->controls[0].desired_value == 0.0f);
}

void test_offline_pending_newest_wins_and_stale_guard_c05_c06() {
  StateTable gw;
  assert(gw.initLocalNode("gw1", "cl1", NodeRole::Gateway, 1000, 10));

  // Discover edge1 and its pump control
  LamportStamp rep1;
  rep1.set(5, "edge1");
  assert(gw.mergeControlReported("edge1", "cl1", "pump", ControlMode::Binary, 0.0f, 0,
                                 rep1, LamportStamp{}, SyncSource::EspNow, 0, 1100) ==
         DeltaMergeResult::Accepted);

  // Edge1 times out -> offline (C-04)
  gw.sweepReachability(9000, 7000, 15000);
  assert(!gw.findNode("edge1")->online);
  assert(gw.findNode("edge1")->controls[0].reported_value == 0.0f);

  // Issue command 1 while offline, then command 2 (newest-wins, C-05)
  LamportStamp p1, p2;
  assert(gw.issueControlCommand("edge1", "pump", ControlMode::Binary, 1.0f, 0, 9100, &p1) ==
         CommandResult::QueuedPending);
  assert(gw.pendingCount() == 1);

  assert(gw.issueControlCommand("edge1", "pump", ControlMode::Range, 50.0f, 0, 9200) ==
         CommandResult::RejectedInvalidMode);  // binary control rejects range (C-10)

  assert(gw.issueControlCommand("edge1", "pump", ControlMode::Timed, 1.0f, 5000, 9300, &p2) ==
         CommandResult::QueuedPending);
  assert(gw.pendingCount() == 1);
  const PendingCommand* pend = gw.findPending("edge1", "pump");
  assert(pend != nullptr);
  assert(pend->mode == ControlMode::Timed);
  assert(pend->duration_ms == 5000);
  assert(pend->stamp == p2);

  // Simulate delivery and applied report from edge1 -> pending clears
  LamportStamp rep2;
  rep2.set(20, "edge1");
  assert(gw.mergeControlReported("edge1", "cl1", "pump", ControlMode::Timed, 1.0f, 4900,
                                 rep2, p2, SyncSource::EspNow, 0, 10000) ==
         DeltaMergeResult::Accepted);
  assert(gw.pendingCount() == 0);

  // Now test C-06: stale pending command vs newer authoritative desired state
  gw.sweepReachability(20000, 7000, 15000);
  assert(!gw.findNode("edge1")->online);
  LamportStamp stalePend;
  assert(gw.issueControlCommand("edge1", "pump", ControlMode::Binary, 1.0f, 0, 20100, &stalePend) ==
         CommandResult::QueuedPending);
  assert(gw.pendingCount() == 1);

  // Meanwhile gw2 issued a newer authoritative command with higher clock
  LamportStamp newerAuth;
  newerAuth.set(stalePend.clock + 5, "gw2");
  assert(gw.mergeControlDesired("edge1", "cl1", "pump", ControlMode::Binary, 0.0f, 0,
                                newerAuth, SyncSource::LoRa, 1, 20500) ==
         DeltaMergeResult::Accepted);
  assert(gw.pendingCount() == 0);
}

struct TimerTestCtx {
  int expiredCount = 0;
  char lastKey[kMaxKeyLen] = {0};
  float lastPostVal = -1.0f;
};

static void onTimerExpire(const char* key, float postVal, void* rawCtx) {
  auto* ctx = static_cast<TimerTestCtx*>(rawCtx);
  ++ctx->expiredCount;
  copyBounded(ctx->lastKey, sizeof(ctx->lastKey), key);
  ctx->lastPostVal = postVal;
}

void test_timers_cancel_replace_and_wraparound_c09() {
  TimerManager tm;
  TimerTestCtx ctx;

  assert(tm.startOrReplace("valve", 5000, 0.0f, 1000));
  assert(tm.isActive("valve"));
  assert(tm.remainingMs("valve", 3000) == 3000);

  // Cancel and replace before expiry
  assert(tm.startOrReplace("valve", 4000, 0.0f, 4000));
  tm.tick(6500, onTimerExpire, &ctx);
  assert(ctx.expiredCount == 0);  // old 1000+5000=6000 did NOT fire!
  assert(tm.remainingMs("valve", 6500) == 1500);

  // Expires at 4000 + 4000 = 8000
  tm.tick(8000, onTimerExpire, &ctx);
  assert(ctx.expiredCount == 1);
  assert(strEqual(ctx.lastKey, "valve"));
  assert(ctx.lastPostVal == 0.0f);
  assert(!tm.isActive("valve"));

  // Explicit cancel by non-timed command
  assert(tm.startOrReplace("valve", 5000, 0.0f, 9000));
  assert(tm.cancel("valve"));
  tm.tick(20000, onTimerExpire, &ctx);
  assert(ctx.expiredCount == 1);

  // uint32_t millis wraparound test
  const uint32_t nearWrap = 0xFFFFFF00UL;
  assert(tm.startOrReplace("valve", 1000, 0.0f, nearWrap));
  tm.tick(nearWrap + 500, onTimerExpire, &ctx);
  assert(ctx.expiredCount == 1);
  tm.tick(nearWrap + 1000, onTimerExpire, &ctx);
  assert(ctx.expiredCount == 2);
}

void test_validation_and_forget_c10_c12() {
  StateTable tbl;
  assert(tbl.initLocalNode("edge1", "cl1", NodeRole::Edge, 1000));
  assert(tbl.registerLocalControl("fan", ControlMode::Range, 0.0f, 0.0f));

  // Out-of-range & invalid keys rejected (C-10)
  assert(tbl.issueControlCommand("unknown", "fan", ControlMode::Range, 50.0f, 0, 1000) ==
         CommandResult::RejectedUnknownNode);
  assert(tbl.issueControlCommand("edge1", "raw_pin_13", ControlMode::Binary, 1.0f, 0, 1000) ==
         CommandResult::RejectedUnknownKey);
  assert(tbl.issueControlCommand("edge1", "fan", ControlMode::Range, 105.0f, 0, 1000) ==
         CommandResult::RejectedInvalidValue);
  assert(tbl.issueControlCommand("edge1", "fan", ControlMode::Range, -1.0f, 0, 1000) ==
         CommandResult::RejectedInvalidValue);
  assert(tbl.issueControlCommand("edge1", "fan", ControlMode::Range, 75.0f, 0, 1000) ==
         CommandResult::Applied);

  // Forget node (C-12)
  LamportStamp peerStamp;
  peerStamp.set(3, "edge2");
  assert(tbl.mergeHeartbeat("edge2", "cl1", NodeRole::Edge, peerStamp,
                            SyncSource::EspNow, 0, 2000) == DeltaMergeResult::Accepted);
  // Cannot forget online node
  assert(!tbl.forgetNode("edge2"));

  // Timeout -> offline -> forget succeeds
  tbl.sweepReachability(10000, 7000, 15000);
  LamportStamp tomb;
  assert(tbl.forgetNode("edge2", &tomb));
  assert(tbl.findNode("edge2") == nullptr);

  // Stale packet for edge2 must be blocked by tombstone
  assert(tbl.mergeSensorDelta("edge2", "cl1", "temp", 20.0f, peerStamp,
                              SyncSource::LoRa, 1, 10500) ==
         DeltaMergeResult::DiscardedDuplicateOrStale);
}

void test_delta_codec_roundtrip_and_budget() {
  char buf[256];
  size_t len = 0;

  // Worst-case 15-char IDs and keys must stay <= 250 bytes (ESP-NOW) and <= 230 bytes (LoRa)
  DeltaFrame f;
  f.type = FrameType::ControlReported;
  copyBounded(f.node_id, sizeof(f.node_id), "node_1234567890");
  copyBounded(f.cluster_id, sizeof(f.cluster_id), "cluster_1234567");
  copyBounded(f.key, sizeof(f.key), "ctrl_1234567890");
  f.mode = ControlMode::Timed;
  f.value = 100.0f;
  f.remaining_ms = 3600000UL;
  f.stamp.set(4294967295ULL, "node_1234567890");
  f.applied_stamp.set(4294967294ULL, "gw_123456789012");

  assert(DeltaCodec::encode(f, buf, sizeof(buf), &len));
  assert(len <= kEspNowMaxPayload);
  std::printf("    worst-case ESP-NOW ControlReported len = %zu bytes\n", len);

  DeltaFrame decoded;
  assert(DeltaCodec::decode(buf, len, decoded));
  assert(decoded.schema_version == kSchemaVersion);
  assert(decoded.type == FrameType::ControlReported);
  assert(strEqual(decoded.node_id, f.node_id));
  assert(strEqual(decoded.cluster_id, f.cluster_id));
  assert(strEqual(decoded.key, f.key));
  assert(decoded.mode == ControlMode::Timed);
  assert(decoded.remaining_ms == 3600000UL);
  assert(decoded.stamp == f.stamp);
  assert(decoded.applied_stamp == f.applied_stamp);

  // LoRa frame with multi-hop envelope
  f.has_lora_meta = true;
  copyBounded(f.origin_cluster, sizeof(f.origin_cluster), "cluster_1234567");
  copyBounded(f.via_cluster, sizeof(f.via_cluster), "cluster_relay01");
  f.hops = 2;
  f.max_hops = 4;
  f.msg_id = 987654321UL;
  assert(DeltaCodec::encode(f, buf, sizeof(buf), &len));
  assert(len <= kLoRaMaxPayload);
  std::printf("    worst-case LoRa ControlReported len = %zu bytes\n", len);

  assert(DeltaCodec::decode(buf, len, decoded));
  assert(decoded.has_lora_meta);
  assert(decoded.hops == 2);
  assert(decoded.msg_id == 987654321UL);
}

int main() {
  std::printf("Running MeshClusterCore Slice 1 host tests...\n");
  RUN_TEST(test_lamport_ordering_and_tiebreak);
  RUN_TEST(test_sensor_deadband_and_delta_c01_c02);
  RUN_TEST(test_concurrent_conflict_convergence_c03);
  RUN_TEST(test_offline_pending_newest_wins_and_stale_guard_c05_c06);
  RUN_TEST(test_timers_cancel_replace_and_wraparound_c09);
  RUN_TEST(test_validation_and_forget_c10_c12);
  RUN_TEST(test_delta_codec_roundtrip_and_budget);
  std::printf("ALL %d SLICE 1 TESTS PASSED.\n", g_testsRun);
  return 0;
}
