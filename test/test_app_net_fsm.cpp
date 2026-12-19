// test/test_app_net_fsm.cpp - the WiFi state machine of core/app_core/NetFsm (cycle 20 rev 4,
// plan 20 §21.2 rules 1-12; row N.2). Station first, SoftAP as the fallback, every attempt a join
// identity, every request ended by the clock, forget preempts. Mutation targets: a join without a
// deadline, ApOff while a client is connected, CommitCreds for a stale identity, an auto-reconnect
// in Fallback.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app_core/NetFsm.h"

using namespace app;

static int g_fail = 0, g_checks = 0, g_cases = 0, g_illegal = 0, g_mark = 0;
static int g_ill[5] = {0, 0, 0, 0, 0};   // which rule: ApOff with a client, commit, join + SoftAP, join in Fallback, release when idle
#define CHECK(c) do { ++g_checks; if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
#define CASE() (++g_cases)
using K = NetRequest::Kind;

static const char* modeName(LinkMode m) {
  switch (m) {
    case LinkMode::Off: return "Off"; case LinkMode::Connecting: return "Connecting"; case LinkMode::Sta: return "Sta";
    case LinkMode::Ap: return "Ap"; case LinkMode::Disconnected: return "Disconnected";
    case LinkMode::Unavailable: return "Unavailable"; case LinkMode::Fallback: return "Fallback";
  }
  return "?";
}
static const char* failName(StaFail f) {
  switch (f) { case StaFail::NoNetwork: return "NoNetwork"; case StaFail::AuthFailed: return "AuthFailed";
    case StaFail::BeaconLost: return "BeaconLost"; case StaFail::Other: return "Other"; default: return "None"; }
}
static const char* errName(NetErr e) {
  switch (e) { case NetErr::None: return "None"; case NetErr::ScanFailed: return "ScanFailed"; default: return "Other"; }
}

struct H {
  NetFsm f;
  uint32_t now = 1000;
  uint32_t acts = 0;
  H() { netFsmInit(&f); g_mark = g_fail; }   // g_mark: failures before this block
  uint32_t run(NetEvent e) {
    e.now_ms = now;
    const NetFsm pre = f;
    const uint32_t a = netFsmStep(&f, e);
    // Rule 12: no step returns an action its rules do not allow.
    if ((a & kActApOff) && (f.stations || f.link)) { ++g_illegal; ++g_ill[0]; }
    if ((a & kActCommitCreds) && !(e.ev == NetEv::GotIp && e.join_id == pre.cur_join && pre.cur_join != 0 &&
                                   (pre.join == JoinKind::Lcd || pre.join == JoinKind::Provision))) { ++g_illegal; ++g_ill[1]; }
    if ((a & (kActJoinSaved | kActJoinPending)) && (a & (kActApOn | kActApOff))) { ++g_illegal; ++g_ill[2]; }   // rule 6
    if ((a & kActJoinSaved) && pre.mode == LinkMode::Fallback && !(e.ev == NetEv::ScanDone && e.ok && e.found)) { ++g_illegal; ++g_ill[3]; }   // rule 3
    if ((a & kActReleaseBusy) && !pre.busy && e.ev != NetEv::Request) { ++g_illegal; ++g_ill[4]; }   // only a request may complete at once
    acts = a;
    return a;
  }
  uint32_t ev(NetEv x) { NetEvent e{}; e.ev = x; return run(e); }
  uint32_t boot(bool creds) { NetEvent e{}; e.ev = NetEv::Boot; e.has_creds = creds; return run(e); }
  uint32_t gotIpId(uint8_t id) { NetEvent e{}; e.ev = NetEv::GotIp; e.join_id = id; return run(e); }
  uint32_t gotIp() { return gotIpId(netFsmJoinId(&f)); }
  uint32_t lostId(uint8_t id, StaFail fl) { NetEvent e{}; e.ev = NetEv::StaLost; e.join_id = id; e.fail = fl; return run(e); }
  uint32_t lost(StaFail fl) { return lostId(netFsmJoinId(&f), fl); }
  uint32_t scanDoneId(uint8_t id, bool ok, bool found) { NetEvent e{}; e.ev = NetEv::ScanDone; e.scan_id = id; e.ok = ok; e.found = found; return run(e); }
  uint32_t scanDone(bool ok, bool found) { return scanDoneId(netFsmScanId(&f), ok, found); }
  uint32_t clients(uint8_t st, uint8_t lk) { NetEvent e{}; e.ev = NetEv::ApClients; e.stations = st; e.link = lk; return run(e); }
  uint32_t req(K k, uint8_t seq) { NetEvent e{}; e.ev = NetEv::Request; e.kind = k; e.seq = seq; return run(e); }
  uint32_t tick(uint32_t dt) { now += dt; return ev(NetEv::Tick); }
  LinkReport fill() { LinkReport r; memset(&r, 0, sizeof r); netFsmFill(&f, now, &r); return r; }
  LinkMode mode() const { return f.mode; }
  void toFallback(StaFail fl = StaFail::NoNetwork) { boot(true); lost(fl); }
  void toSta() { boot(true); gotIp(); }
};

static uint32_t g_rng = 12345;
static uint32_t rnd() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }

// Rule 10: 10,000 random events, then 60 s of ticks: no request is left open.
static int randomRun(uint32_t seed) {
  g_rng = seed * 2654435761u + 1;
  H h;
  h.boot(rnd() & 1);
  uint8_t seq = 0;
  for (int i = 0; i < 10000; ++i) {
    switch (rnd() % 14) {
      case 0: h.gotIpId((rnd() & 3) ? netFsmJoinId(&h.f) : (uint8_t)rnd()); break;
      case 1: h.lostId((rnd() & 3) ? netFsmJoinId(&h.f) : (uint8_t)rnd(), (StaFail)(rnd() % 5)); break;
      case 2: h.scanDoneId((rnd() & 3) ? netFsmScanId(&h.f) : (uint8_t)rnd(), rnd() & 1, rnd() & 1); break;
      case 3: h.clients(rnd() % 3, rnd() % 2); break;
      case 4: case 5: if (!netFsmBusy(&h.f)) h.req((K)(rnd() % 6), ++seq ? seq : (seq = 1)); break;
      case 6: if (!netFsmBusy(&h.f)) h.ev(NetEv::Provision); break;
      case 7: if (!netFsmBusy(&h.f)) h.ev(NetEv::ScanFrame); break;
      case 8: if ((rnd() % 40) == 0) h.ev(NetEv::ForgetFrame); break;
      default: h.tick(rnd() % 12000); break;
    }
  }
  for (int i = 0; i < 600; ++i) h.tick(100);
  return netFsmBusy(&h.f) ? 1 : 0;
}

int main() {
  // staFailFromReason
  CASE(); CHECK(staFailFromReason(201) == StaFail::NoNetwork && staFailFromReason(202) == StaFail::AuthFailed &&
                staFailFromReason(15) == StaFail::AuthFailed && staFailFromReason(204) == StaFail::AuthFailed &&
                staFailFromReason(200) == StaFail::BeaconLost && staFailFromReason(8) == StaFail::Other &&
                staFailFromReason(0) == StaFail::Other);
  CHECK(kActAbortJoin < kActScanAbort && kActPublishScan < kActEmitScanRes && kActReport < kActReleaseBusy && kActReleaseBusy < kActReboot);

  // ---- rule 1: boot ----
  { H h; uint32_t a = h.boot(false); CASE();
    CHECK(h.mode() == LinkMode::Ap && h.f.reason == FallbackReason::NoCredentials && (a & kActApOn) && (a & kActReport));
    CHECK(h.fill().ap_on == 1 && h.fill().fallback == FallbackReason::NoCredentials);
    printf("boot_nocreds=%s\n", modeName(h.mode())); }
  { H h; uint32_t a = h.boot(true); CASE();
    CHECK(h.mode() == LinkMode::Connecting && (a & kActJoinSaved) && !(a & kActApOn) && h.fill().ap_on == 0 && netFsmJoinId(&h.f) != 0);
    h.tick(1000); a = h.gotIp(); CHECK(h.mode() == LinkMode::Sta && h.fill().fallback == FallbackReason::None);
    printf("boot_creds_ok=%s\n", modeName(h.mode())); }
  { H h; h.boot(true); uint32_t a = h.lost(StaFail::NoNetwork); CASE();
    CHECK(h.mode() == LinkMode::Fallback && h.f.reason == FallbackReason::NoNetwork && (a & kActApOn));
    printf("boot_creds_absent=%s\n", modeName(h.mode())); }
  { H h; h.boot(true); uint32_t a = h.lost(StaFail::AuthFailed); CASE();
    CHECK(h.mode() == LinkMode::Fallback && h.f.reason == FallbackReason::AuthFailed && (a & kActApOn));
    printf("boot_creds_wrong=%s\n", modeName(h.mode())); }
  { H h; h.boot(true); h.tick(kStaJoinMs - 1); CASE(); CHECK(h.mode() == LinkMode::Connecting);
    uint32_t a = h.tick(1); CHECK(h.mode() == LinkMode::Fallback && h.f.reason == FallbackReason::JoinTimeout && (a & kActAbortJoin) && (a & kActApOn)); }
  { H h; h.boot(true); h.lost(StaFail::Other); CASE(); CHECK(h.f.reason == FallbackReason::JoinTimeout && h.mode() == LinkMode::Fallback); }
  { H h; h.tick(100); CASE(); CHECK(h.mode() == LinkMode::Off && h.fill().retry_s == 0); }

  // ---- rule 2: link lost in Sta ----
  { H h; h.toSta(); const uint8_t old = netFsmJoinId(&h.f); uint32_t a = h.lost(StaFail::Other); CASE();
    CHECK(h.mode() == LinkMode::Disconnected && h.fill().ap_on == 0 && (a & kActJoinSaved) && netFsmJoinId(&h.f) != old);
    h.tick(kStaLostGraceMs - 1); CHECK(h.mode() == LinkMode::Disconnected);
    const bool aborted_early = (h.acts & kActAbortJoin) != 0;     // the rejoin's own 15 s deadline may have cut it
    a = h.tick(1); CHECK(h.mode() == LinkMode::Fallback && h.f.reason == FallbackReason::LinkLost && (a & kActApOn));
    CHECK(aborted_early || (a & kActAbortJoin));
    printf("router_off=%s\n", modeName(h.mode())); }
  { H h; h.toSta(); h.lost(StaFail::Other); CASE(); uint32_t t0 = h.now;      // a StaLost every 3 s: Fallback at 20 s, not later
    while (h.mode() == LinkMode::Disconnected && h.now - t0 < 40000) { h.tick(3000 - 0); if (h.mode() == LinkMode::Disconnected) h.lost(StaFail::NoNetwork); }
    // the grace ends at the first tick at or after 20 s; ticks are 3 s apart, so allow one step of slack
    CHECK(h.mode() == LinkMode::Fallback && h.now - t0 <= kStaLostGraceMs + 3000);
    printf("router_off_repeated=%s\n", modeName(h.mode())); }
  { H h; h.toSta(); h.lost(StaFail::Other); CASE(); h.tick(1000);                // a failed rejoin: the next one 2 s later
    h.lost(StaFail::NoNetwork); uint32_t a = h.tick(kStaRejoinPauseMs - 1); CHECK(!(a & kActJoinSaved));
    a = h.tick(1); CHECK(a & kActJoinSaved); }
  { H h; h.toSta(); h.lost(StaFail::Other); h.tick(5000); CASE(); h.gotIp();      // the rejoin succeeds inside the grace
    CHECK(h.mode() == LinkMode::Sta); h.tick(60000); CHECK(h.mode() == LinkMode::Sta); }

  // ---- rule 3: Fallback ----
  { H h; h.toFallback(); CASE();
    h.tick(kStaRetryMs - 1); CHECK(!(h.acts & kActScanSaved));
    uint32_t a = h.tick(1); CHECK(a & kActScanSaved);
    a = h.scanDone(true, true); CHECK((a & kActJoinSaved) && h.fill().ap_on == 1);   // the SoftAP stays on
    a = h.gotIp(); CHECK(h.mode() == LinkMode::Sta && !(a & kActApOff));
    h.tick(kApLingerMs - 1); CHECK(!(h.acts & kActApOff) && h.fill().ap_on == 1);
    a = h.tick(1); CHECK((a & kActApOff) && h.fill().ap_on == 0);
    printf("router_on=%s\n", modeName(h.mode())); }
  { H h; h.toFallback(); CASE(); int joins = 0;                                     // no automatic join, whatever the ticks and clients
    for (int i = 0; i < 400; ++i) { if (h.tick(1000) & kActJoinSaved) ++joins; if (i == 100) h.clients(1, 0); if (i == 200) h.clients(0, 0); }
    CHECK(joins == 0 && h.mode() == LinkMode::Fallback);
    printf("fallback_no_auto_join=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.toFallback(); h.tick(kStaRetryMs); CASE(); uint32_t a = h.scanDone(true, false);
    CHECK(h.mode() == LinkMode::Fallback && !(a & kActJoinSaved) && h.fill().retry_s >= 29 && h.fill().retry_s <= 30);
    h.tick(kStaRetryMs - 1); CHECK(!(h.acts & kActScanSaved)); CHECK(h.tick(1) & kActScanSaved); }
  { H h; h.toFallback(); h.tick(kStaRetryMs); CASE(); uint32_t a = h.scanDone(false, false);   // the scan could not start
    CHECK((a & kActScanAbort) && h.mode() == LinkMode::Fallback && h.fill().retry_s > 0); }
  { H h; h.toFallback(); h.tick(kStaRetryMs); CASE(); uint32_t a = h.tick(kScanSavedMs);        // a search that never ends is cut
    CHECK((a & kActScanAbort) && h.fill().retry_s > 0); }
  static const struct { uint16_t reason; const char* key; } kReasons[3] = {{201, "reason_201"}, {200, "reason_200"}, {15, "reason_15"}};
  for (int i = 0; i < 3; ++i) {
    H h; h.toFallback(); h.tick(kStaRetryMs); h.scanDone(true, true); CASE();
    const StaFail fl = staFailFromReason(kReasons[i].reason);
    h.lost(fl);
    CHECK(h.mode() == LinkMode::Fallback && h.fill().ap_on == 1);
    printf("%s=%s/%u\n", kReasons[i].key, failName(fl), (unsigned)h.fill().retry_s);
    CHECK(h.fill().retry_s == (fl == StaFail::AuthFailed ? 300 : 30));
  }
  { H h; h.toFallback(); h.tick(kStaRetryMs); h.scanDone(true, true); h.tick(kStaJoinMs); CASE();      // a retry join is bounded
    CHECK(h.mode() == LinkMode::Fallback && (h.acts & kActAbortJoin) && h.fill().ap_on == 1); }
  { H h; h.toFallback(); CASE(); h.clients(1, 0);                                    // postponed: a phone is associated
    CHECK(h.fill().retry_s == 65535);
    uint32_t a = h.tick(kStaRetryMs * 3); CHECK(!(a & (kActScanSaved | kActJoinSaved)) && h.mode() == LinkMode::Fallback);
    h.clients(0, 1); CHECK(h.fill().retry_s == 65535); h.clients(0, 0); CHECK(h.fill().retry_s != 65535);
    a = h.tick(kStaRetryMs); CHECK(a & kActScanSaved);
    printf("retry_postponed=%d\n", g_fail == g_mark ? 1 : 0); }

  // ---- rule 8: RETRY NOW ----
  { H h; h.toFallback(); h.clients(1, 0); CASE(); uint32_t a = h.req(K::Retry, 5);   // overrides the postponement
    CHECK((a & kActScanSaved) && netFsmBusy(&h.f) && h.fill().started_seq == 5);
    printf("retry_now_overrides=%d\n", g_fail == g_mark ? 1 : 0);
    a = h.scanDone(true, false); CHECK((a & kActReleaseBusy) && !netFsmBusy(&h.f) && h.fill().done_seq == 5 && h.fill().done_err == NetErr::NoNetwork); }
  { H h; h.toFallback(); h.req(K::Retry, 6); CASE(); uint32_t a = h.scanDone(true, true); CHECK((a & kActJoinSaved) && netFsmBusy(&h.f));
    a = h.gotIp(); CHECK((a & kActReleaseBusy) && h.mode() == LinkMode::Sta && h.fill().done_seq == 6 && h.fill().done_err == NetErr::None);
    printf("retry_now_completes=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.toFallback(); h.req(K::Retry, 6); h.scanDone(true, true); CASE(); h.lost(StaFail::AuthFailed);   // the join's result
    CHECK(!netFsmBusy(&h.f) && h.fill().done_err == NetErr::AuthFailed && h.mode() == LinkMode::Fallback); }
  { H h; h.toFallback(); h.req(K::Retry, 6); CASE(); h.tick(kScanSavedMs);        // by the clock
    CHECK(!netFsmBusy(&h.f) && h.fill().done_err == NetErr::NoNetwork); }
  { H h; h.toSta(); CASE(); uint32_t a = h.req(K::Retry, 7);                        // outside Fallback: at once
    CHECK((a & kActReleaseBusy) && !netFsmBusy(&h.f) && h.fill().done_seq == 7 && h.fill().done_err == NetErr::None && !(a & kActScanSaved)); }

  // ---- rule 4: join request (LCD) ----
  { H h; h.boot(false); CASE(); uint32_t a = h.req(K::Join, 3);
    CHECK((a & kActJoinPending) && !(a & kActCommitCreds) && netFsmBusy(&h.f) && h.fill().ap_on == 1 && h.fill().started_seq == 3);
    a = h.gotIp(); CHECK((a & kActCommitCreds) && (a & kActReleaseBusy) && h.mode() == LinkMode::Sta);
    CHECK(h.fill().done_seq == 3 && h.fill().done_err == NetErr::None);
    printf("join_ok=%s\n", modeName(h.mode())); printf("commit_only_current=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.toSta(); CASE(); const uint8_t old = netFsmJoinId(&h.f); uint32_t a = h.req(K::Join, 4);   // a second network from Sta
    CHECK((a & kActJoinPending) && netFsmJoinId(&h.f) != old && h.fill().ap_on == 0);
    h.lostId(old, StaFail::Other);                                                   // the old association's leave event: ignored
    CHECK(netFsmBusy(&h.f) && h.mode() == LinkMode::Connecting);
    a = h.gotIp(); CHECK((a & kActCommitCreds) && h.mode() == LinkMode::Sta);
    printf("join_second_net_from_sta=%s\n", modeName(h.mode())); }
  { H h; h.toSta(); h.req(K::Join, 4); CASE(); uint32_t a = h.lost(StaFail::AuthFailed);   // a wrong password typed
    CHECK(h.fill().done_seq == 4 && h.fill().done_err == NetErr::AuthFailed && !(a & kActCommitCreds) && !(a & kActEraseCreds) && (a & kActReleaseBusy));
    CHECK((a & kActJoinSaved) && h.mode() == LinkMode::Connecting && h.fill().ap_on == 0);   // the return, in the background
    h.gotIp(); CHECK(h.mode() == LinkMode::Sta);
    printf("join_fail_returns=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.boot(false); h.req(K::Join, 4); CASE(); h.lost(StaFail::NoNetwork);
    CHECK(h.fill().done_err == NetErr::NoNetwork && h.mode() == LinkMode::Ap && h.fill().ap_on == 1 && !netFsmBusy(&h.f)); }
  { H h; h.boot(false); h.req(K::Join, 4); CASE(); h.lost(StaFail::Other); CHECK(h.fill().done_err == NetErr::JoinFailed); }
  { H h; h.boot(false); h.req(K::Join, 4); CASE(); h.tick(kStaJoinMs - 1); CHECK(netFsmBusy(&h.f));
    uint32_t a = h.tick(1); CHECK((a & kActAbortJoin) && (a & kActReleaseBusy) && h.fill().done_err == NetErr::JoinFailed && h.mode() == LinkMode::Ap); }
  { H h; h.toFallback(); CASE(); h.req(K::Join, 4);                                  // from Fallback: the SoftAP stays on, also for the return
    CHECK(h.fill().ap_on == 1); uint32_t a = h.lost(StaFail::NoNetwork);
    CHECK((a & kActJoinSaved) && h.fill().ap_on == 1 && !(a & (kActApOn | kActApOff)));
    h.lost(StaFail::NoNetwork); CHECK(h.mode() == LinkMode::Fallback && h.fill().ap_on == 1);
    printf("join_from_fallback_ap_stays=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.toFallback(); h.tick(kStaRetryMs); CASE(); uint32_t a = h.req(K::Join, 4);   // a running background search is aborted first
    CHECK((a & kActScanAbort) && (a & kActJoinPending)); }
  { H h; h.toSta(); h.lost(StaFail::Other); CASE(); uint32_t a = h.req(K::Join, 4);   // a running rejoin is aborted first
    CHECK((a & kActAbortJoin) && (a & kActJoinPending) && h.mode() == LinkMode::Connecting); h.tick(kStaLostGraceMs * 2); CHECK(h.mode() == LinkMode::Connecting || !netFsmBusy(&h.f)); }

  // ---- rule 5: stale events ----
  { H h; h.boot(true); const uint8_t id = netFsmJoinId(&h.f); CASE(); uint32_t a = h.gotIpId((uint8_t)(id + 1));
    CHECK(a == 0 && h.mode() == LinkMode::Connecting); a = h.gotIpId(0); CHECK(a == 0);
    printf("stale_gotip_dropped=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.boot(true); const uint8_t id = netFsmJoinId(&h.f); CASE(); uint32_t a = h.lostId((uint8_t)(id + 1), StaFail::NoNetwork);
    CHECK(a == 0 && h.mode() == LinkMode::Connecting);
    printf("stale_lost_dropped=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.toSta(); const uint8_t old = netFsmJoinId(&h.f); h.req(K::Join, 5); CASE();
    uint32_t a = h.lostId(old, StaFail::Other);                                       // the leave of the old association
    CHECK(a == 0 && netFsmBusy(&h.f) && h.mode() == LinkMode::Connecting);
    a = h.gotIpId(old); CHECK(a == 0);
    printf("leave_after_join_ignored=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.toFallback(); h.tick(kStaRetryMs); const uint8_t sid = netFsmScanId(&h.f); CASE();
    CHECK(h.scanDoneId((uint8_t)(sid + 1), true, true) == 0 && h.scanDoneId(0, true, true) == 0);
    CHECK((h.scanDoneId(sid, true, true) & kActJoinSaved)); }

  // ---- rule 6 and 7: SoftAP ----
  { H h; h.toFallback(); h.tick(kStaRetryMs); h.scanDone(true, true); h.gotIp(); CASE();
    CHECK(h.mode() == LinkMode::Sta && h.fill().ap_on == 1);
    h.clients(1, 0); h.tick(60000); CHECK(h.fill().ap_on == 1 && !(h.acts & kActApOff));   // never while a client is there
    h.clients(0, 0); h.tick(kApIdleOffMs - 1); CHECK(h.fill().ap_on == 1);
    uint32_t a = h.tick(1); CHECK((a & kActApOff) && h.fill().ap_on == 0);
    printf("sta_ap_off_after_client=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.toFallback(); h.clients(0, 1); h.req(K::Retry, 9); h.scanDone(true, true); h.gotIp(); CASE();   // a link client holds the SoftAP too
    h.tick(120000); CHECK(h.fill().ap_on == 1); }

  // ---- rule 4 and 11: provision, busy ----
  { H h; h.boot(false); CASE(); uint32_t a = h.ev(NetEv::Provision);
    CHECK((a & kActJoinPending) && !(a & kActCommitCreds) && netFsmBusy(&h.f) && h.f.has_creds == 0);
    a = h.gotIp(); CHECK((a & kActCommitCreds) && (a & kActReleaseBusy) && h.mode() == LinkMode::Sta && h.f.has_creds == 1);
    printf("provision_commit_on_gotip=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.toSta(); h.ev(NetEv::Provision); CASE(); h.tick(kStaJoinMs - 1); CHECK(netFsmBusy(&h.f));
    uint32_t a = h.tick(1); CHECK(!netFsmBusy(&h.f) && (a & kActReleaseBusy) && !(a & kActCommitCreds));
    CHECK((a & kActJoinSaved) && h.f.has_creds == 1);                                // the return: the old credentials
    printf("provision_join_bounded=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.boot(false); h.ev(NetEv::Provision); CASE();
    const bool refused = netFsmBusy(&h.f);                                          // the driver's try-acquire fails
    CHECK(h.req(K::Scan, 9) == 0 && h.ev(NetEv::ScanFrame) == 0 && h.ev(NetEv::Provision) == 0);
    printf("provision_then_request=%s\n", refused ? "Busy" : "Accepted"); }
  { H h; h.toSta(); h.req(K::Scan, 2); CASE(); CHECK(netFsmBusy(&h.f) && h.req(K::Join, 3) == 0 && h.req(K::ApPassNew, 4) == 0); }

  // ---- rule 11: forget ----
  { H h; h.toSta(); h.req(K::Join, 3); CASE(); uint32_t a = h.req(K::Forget, 4);
    CHECK((a & kActAbortJoin) && (a & kActEraseCreds) && (a & kActApOn) && (a & kActReleaseBusy) && !(a & kActReboot));
    CHECK(h.mode() == LinkMode::Ap && h.f.has_creds == 0 && !netFsmBusy(&h.f) && h.fill().done_seq == 4 && h.fill().done_err == NetErr::None);
    printf("forget_preempts=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.toSta(); h.req(K::Scan, 3); CASE(); uint32_t a = h.req(K::Forget, 4); CHECK((a & kActScanAbort) && !netFsmBusy(&h.f)); }
  { H h; h.boot(true); CASE(); uint32_t a = h.ev(NetEv::ForgetFrame);
    CHECK((a & kActEraseCreds) && (a & kActReboot) && (a & kActApOn) && h.mode() == LinkMode::Ap); }
  { H h; h.boot(false); h.ev(NetEv::Provision); CASE(); uint32_t a = h.ev(NetEv::ForgetFrame); CHECK((a & kActAbortJoin) && (a & kActEraseCreds) && !netFsmBusy(&h.f)); }
  { H h; h.toFallback(); CASE(); uint32_t a = h.req(K::Forget, 8); CHECK((a & kActEraseCreds) && !netFsmBusy(&h.f) && h.mode() == LinkMode::Ap); }

  // ---- other requests ----
  { H h; h.boot(false); CASE(); uint32_t a = h.req(K::ApPassNew, 5);
    CHECK((a & kActNewApPass) && (a & kActReleaseBusy) && !netFsmBusy(&h.f) && h.fill().done_seq == 5); }
  { H h; h.boot(false); CASE(); uint32_t a = h.req(K::ApPassSet, 6); CHECK((a & kActSetApPass) && (a & kActReleaseBusy) && h.fill().done_seq == 6); }

  // ---- rule 9: scans ----
  { H h; h.boot(false); CASE(); uint32_t a = h.req(K::Scan, 7);
    CHECK((a & kActScanAll) && netFsmBusy(&h.f) && h.fill().started_seq == 7 && h.fill().done_seq == 0);
    a = h.scanDone(true, false);
    CHECK((a & kActPublishScan) && (a & kActReport) && (a & kActReleaseBusy) && !(a & kActEmitScanRes));
    CHECK(kActPublishScan < kActReport && kActPublishScan < kActReleaseBusy && h.fill().done_seq == 7 && !netFsmBusy(&h.f));
    printf("scan_action_order=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.boot(false); CASE(); uint32_t a = h.ev(NetEv::ScanFrame);
    CHECK((a & kActScanAll) && netFsmBusy(&h.f) && h.f.frame_req);
    a = h.scanDone(true, false); CHECK((a & kActEmitScanRes) && (a & kActReleaseBusy) && !(a & kActPublishScan) && !netFsmBusy(&h.f) && h.fill().done_seq == 0);
    printf("scan_frame_releases=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.boot(false); h.req(K::Scan, 7); CASE(); uint32_t a = h.scanDone(false, false);
    CHECK((a & kActScanAbort) && (a & kActReleaseBusy) && h.fill().done_err == NetErr::ScanFailed);
    printf("scan_start_failed=%s\n", errName(h.fill().done_err)); }
  { H h; h.boot(false); h.req(K::Scan, 7); CASE(); h.tick(kScanAllMs - 1); CHECK(netFsmBusy(&h.f));
    uint32_t a = h.tick(1); CHECK((a & kActScanAbort) && (a & kActReleaseBusy) && h.fill().done_err == NetErr::ScanFailed);
    printf("scan_timeout=%s\n", errName(h.fill().done_err)); }
  { H h; h.toFallback(); h.tick(kStaRetryMs); CASE(); uint32_t a = h.req(K::Scan, 8);   // a request scan during the background search waits
    CHECK(!(a & kActScanAll) && netFsmBusy(&h.f));
    a = h.scanDone(true, false); CHECK((a & kActScanAll) && netFsmBusy(&h.f));
    a = h.scanDone(true, false); CHECK((a & kActPublishScan) && !netFsmBusy(&h.f));
    printf("scan_during_bg_scan=deferred\n"); }
  // F4: the driver refuses a scan while the station connects, so no scan action is issued while a join is open
  { H h; h.toFallback(); h.tick(kStaRetryMs); h.scanDone(true, true); CASE();         // a retry join is open
    CHECK(h.f.join == JoinKind::Retry && !netFsmBusy(&h.f));
    uint32_t a = h.req(K::Scan, 9); CHECK(!(a & kActScanAll) && netFsmBusy(&h.f) && h.f.scan == ScanKind::None);
    a = h.tick(1000); CHECK(!(a & kActScanAll));
    a = h.lost(StaFail::NoNetwork); CHECK((a & kActScanAll) && h.f.join == JoinKind::None && netFsmBusy(&h.f));   // the join ended
    a = h.scanDone(true, false); CHECK((a & kActPublishScan) && (a & kActReleaseBusy) && !netFsmBusy(&h.f) && h.fill().done_seq == 9);
    printf("scan_during_join=deferred\n"); }
  { H h; h.toSta(); h.lost(StaFail::NoNetwork); CASE();                                 // a rejoin is open
    CHECK(h.f.join == JoinKind::Rejoin);
    uint32_t a = h.req(K::Scan, 4); CHECK(!(a & kActScanAll) && netFsmBusy(&h.f));
    a = h.gotIp(); CHECK((a & kActScanAll) && netFsmBusy(&h.f));
    a = h.scanDone(true, false); CHECK((a & kActPublishScan) && !netFsmBusy(&h.f)); }
  { H h; h.toSta(); h.lost(StaFail::NoNetwork); CASE();                                 // frame scan during a join
    uint32_t a = h.ev(NetEv::ScanFrame); CHECK(!(a & kActScanAll) && netFsmBusy(&h.f));
    a = h.gotIp(); CHECK((a & kActScanAll));
    a = h.scanDone(true, false); CHECK((a & kActEmitScanRes) && !netFsmBusy(&h.f)); }
  { H h; h.toFallback(); h.tick(kStaRetryMs); CASE(); h.req(K::Scan, 8);               // deferred by the search, which then finds the network
    uint32_t a = h.scanDone(true, true); CHECK(!(a & kActScanAll) && (a & kActJoinSaved) && netFsmBusy(&h.f));
    a = h.gotIp(); CHECK((a & kActScanAll) && netFsmBusy(&h.f)); }
  { H h; h.toSta(); h.lost(StaFail::NoNetwork); CASE();                                 // the join outlasts the scan deadline
    h.req(K::Scan, 5); h.tick(kScanAllMs - 1); CHECK(netFsmBusy(&h.f));
    uint32_t a = h.tick(1);
    CHECK(!(a & kActScanAll) && (a & kActReleaseBusy) && !netFsmBusy(&h.f) && h.fill().done_err == NetErr::ScanFailed && h.fill().done_seq == 5);
    CHECK(h.f.join == JoinKind::Rejoin);                                                // the join itself goes on
    a = h.tick(kStaJoinMs); CHECK(!(a & kActScanAll) && !netFsmBusy(&h.f));
    printf("scan_during_join_deadline=%s\n", errName(h.fill().done_err)); }
  { H h; h.toFallback(); h.tick(kStaRetryMs); CASE(); h.req(K::Scan, 8); h.tick(kScanSavedMs);   // the deferred scan starts when the search is cut
    CHECK(netFsmBusy(&h.f) && (h.acts & kActScanAll)); h.tick(kScanAllMs); CHECK(!netFsmBusy(&h.f)); }

  // ---- rule 12 ----
  { H h; h.ev(NetEv::RadioFailed); CASE(); CHECK(h.mode() == LinkMode::Unavailable && h.fill().ap_on == 0);
    h.tick(100000); CHECK(h.mode() == LinkMode::Unavailable);
    printf("radio_failed=%s\n", modeName(h.mode())); }
  { H h; h.boot(true); h.ev(NetEv::RadioFailed); CASE(); CHECK(h.mode() == LinkMode::Unavailable && h.f.join == JoinKind::None); }
  { H h; h.boot(false); h.req(K::ApPassNew, 5); CASE(); h.gotIpId(1); h.tick(100000); h.clients(2, 1);   // sticky
    LinkReport r = h.fill(); CHECK(r.done_seq == 5 && r.started_seq == 5 && r.done_err == NetErr::None);
    h.req(K::Scan, 6); r = h.fill(); CHECK(r.done_seq == 5 && r.started_seq == 6);
    printf("sticky_done=%d\n", g_fail == g_mark ? 1 : 0); }
  { H h; h.boot(false); CASE(); LinkReport r; memset(&r, 0x7E, sizeof r); netFsmFill(&h.f, h.now, &r);
    CHECK(r.ap_clients == 0x7E && r.rssi == 0x7E && r.sta_ssid[0] == 0x7E); }

  // ---- rule 10: every request ends by the clock ----
  int stuck = 0;
  for (uint32_t seed = 1; seed <= 24; ++seed) stuck += randomRun(seed);
  CASE(); CHECK(stuck == 0);
  printf("busy_stuck_cases=%d\n", stuck);
  printf("fsm_cases=%d\n", g_cases);
  printf("illegal_actions=%d\n", g_illegal);
  if (g_illegal) fprintf(stderr, "illegal by rule: apoff=%d commit=%d join+softap=%d join_in_fallback=%d release_idle=%d\n", g_ill[0], g_ill[1], g_ill[2], g_ill[3], g_ill[4]);
  CHECK(g_illegal == 0);
  printf("%s checks=%d failures=%d\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
