// test/test_app_net_exec.cpp - owner rules of the network commands (cycle 20, plan 20 §6.2 table,
// F3, F4, F6, D-W12, D-W13; row N.1; mutation M21). Plain fakes, no mock of the code under test.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "app_core/Executor.h"
#include "app_core/NetExec.h"

using namespace app;

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

struct Fake {
  uint32_t now = 0;
  bool have_report = false; LinkReport waiting{};
  bool have_scan = false;   NetScan wait_scan{};
  std::string order;                    // 'S' scan published, 'L' link published, in order
  std::vector<LinkState> pubs;
  std::vector<NetScan> scans;
  int request_calls = 0; bool accept = true;
  std::vector<NetRequest> reqs;
  int log_calls = 0, ui_calls = 0;
  std::map<const char*, size_t> owned;   // text -> bytes it held
  int frees = 0, unwiped = 0;
};
#define F(c) static_cast<Fake*>(c)

static ExecPorts makePorts(Fake* f) {
  ExecPorts p{};
  p.engine.ctx = f;
  p.engine.healthPoll = [](void*, uint32_t, Health*) { return false; };
  p.clock = {f, [](void* c) { return F(c)->now; }, [](void*) { return (uint32_t)0; }};
  p.settings.ctx = f;
  p.settings.tick = [](void*) {};
  p.capture.ctx = f;
  p.capture.loopbackPoll = [](void*, uint32_t) -> const char* { return nullptr; };
  p.owner.ctx = f;
  p.owner.textFree = [](void* c, const char* t) {
    Fake* f = F(c);
    if (!t) return;
    ++f->frees;
    auto it = f->owned.find(t);
    if (it != f->owned.end()) {
      for (size_t i = 0; i < it->second; ++i) if (t[i] != 0) { ++f->unwiped; break; }
      f->owned.erase(it);
    }
    free(const_cast<char*>(t));
  };
  p.owner.takeLinkReport = [](void* c, LinkReport* out) {
    Fake* f = F(c); if (!f->have_report) return false; *out = f->waiting; f->have_report = false; return true; };
  p.owner.takeNetScan = [](void* c, NetScan* out) {
    Fake* f = F(c); if (!f->have_scan) return false; *out = f->wait_scan; f->have_scan = false; return true; };
  p.owner.publishLink = [](void* c, const LinkState& s) { F(c)->pubs.push_back(s); F(c)->order += 'L'; };
  p.owner.publishScan = [](void* c, const NetScan& s) { F(c)->scans.push_back(s); F(c)->order += 'S'; };
  p.ui.ctx = f;
  p.ui.error = [](void* c, const char*) { ++F(c)->ui_calls; };
  p.log.ctx = f;
  p.log.line = [](void* c, LogId, const LogArgs&) { ++F(c)->log_calls; };
  p.net.ctx = f;
  p.net.request = [](void* c, const NetRequest& r) {
    Fake* f = F(c); ++f->request_calls; if (!f->accept) return false; f->reqs.push_back(r); return true; };
  return p;
}

struct Rig {
  Fake f; Exec x; ExecPorts p;
  Rig() { p = makePorts(&f); execInit(&x); }
  const LinkState& L() const { return x.net.link; }
  void report(LinkMode m, uint8_t done_seq = 0, NetErr done_err = NetErr::None) {
    memset(&f.waiting, 0, sizeof f.waiting);
    f.waiting.mode = m; f.waiting.done_seq = done_seq; f.waiting.done_err = done_err;
    snprintf(f.waiting.sta_ssid, sizeof f.waiting.sta_ssid, "net-%d", (int)done_seq);
    f.have_report = true;
  }
  void wake() { Command c{}; c.type = CmdType::LinkReport; execCommand(&x, p, c, nullptr); }
  void tick() { execTick(&x, p); }
  char* own(const char* s) { char* t = strdup(s); f.owned[t] = strlen(s); return t; }
  void join(const char* ssid, const char* pass) {
    Command c{}; c.type = CmdType::NetJoin; c.u.net.ssid = own(ssid); c.u.net.pass = pass ? own(pass) : nullptr;
    execCommand(&x, p, c, nullptr);
  }
  void plain(CmdType t) { Command c{}; c.type = t; execCommand(&x, p, c, nullptr); }
  void ready() { report(LinkMode::Ap); wake(); f.pubs.clear(); }   // a WiFi that has reported
};

static int merge_cases = 0, pickup_cases = 0, run_cases = 0, late_kept = 1, take_first = 1, scan_first = 1, forget_sent = 1, refused_seen = 0, unavailable_calls = 0, busy_violation = 0;

int main() {
  // ---- merge ----
  { Rig r; ++merge_cases;   // a report in an idle state replaces r and publishes once
    r.report(LinkMode::Sta); r.f.waiting.rssi = -50; r.wake();
    CHECK(r.L().r.mode == LinkMode::Sta && r.L().r.rssi == -50);
    CHECK(r.f.pubs.size() == 1 && r.f.pubs[0].r.mode == LinkMode::Sta); }
  { Rig r; ++merge_cases; r.ready();   // wake-up with nothing waiting: no publish
    r.wake(); CHECK(r.f.pubs.empty()); }
  { Rig r; ++merge_cases; r.ready();   // a completion that matches clears busy and sets last_err
    r.plain(CmdType::NetForget);
    CHECK(r.L().busy == 1 && r.L().last_err == NetErr::None && r.L().req_seq == 1);
    r.report(LinkMode::Ap, 1, NetErr::JoinFailed); r.wake();
    CHECK(r.L().busy == 0 && r.L().last_err == NetErr::JoinFailed); }
  { Rig r; ++merge_cases; r.ready();   // an older done_seq neither clears busy nor writes last_err (M21)
    r.plain(CmdType::NetForget);
    r.report(LinkMode::Ap, 7, NetErr::BadPass); r.wake();
    if (r.L().busy != 1 || r.L().last_err != NetErr::None) ++busy_violation;
    CHECK(r.L().busy == 1 && r.L().last_err == NetErr::None);
    CHECK(r.L().r.done_seq == 7); }          // the report itself is kept unchanged
  { Rig r; ++merge_cases; r.ready();   // idle: a report that carries an error does not write last_err
    r.report(LinkMode::Ap, 3, NetErr::BadPass); r.wake();
    if (r.L().busy != 0 || r.L().last_err != NetErr::None) ++busy_violation;
    CHECK(r.L().busy == 0 && r.L().last_err == NetErr::None); }
  { Rig r; ++merge_cases;   // Unavailable is a reported mode; Off means nothing reported yet
    CHECK(r.L().r.mode == LinkMode::Off);
    r.report(LinkMode::Unavailable); r.wake();
    CHECK(r.L().r.mode == LinkMode::Unavailable); }
  { Rig r; ++merge_cases;   // the tick takes a report without a wake-up (a wake-up lost to a full queue)
    r.report(LinkMode::Ap); r.tick();
    CHECK(r.L().r.mode == LinkMode::Ap && r.f.pubs.size() == 1); }
  { Rig r; ++merge_cases;   // a scan result is merged and published; the tick takes it too
    r.f.wait_scan.count = 2; r.f.wait_scan.truncated = 1; snprintf(r.f.wait_scan.nets[0].ssid, 33, "A"); r.f.have_scan = true;
    Command c{}; c.type = CmdType::NetScanReport; execCommand(&r.x, r.p, c, nullptr);
    CHECK(r.x.net.scan.count == 2 && r.f.scans.size() == 1 && r.f.scans[0].truncated == 1);
    r.f.wait_scan.count = 5; r.f.have_scan = true; r.tick();
    CHECK(r.x.net.scan.count == 5 && r.f.scans.size() == 2); }

  // ---- commands ----
  { Rig r; r.ready(); r.join("home", "password1");   // accepted: request seen, busy, seq 1, published
    CHECK(r.f.reqs.size() == 1 && r.f.reqs[0].kind == NetRequest::Kind::Join && r.f.reqs[0].seq == 1);
    CHECK(!strcmp(r.f.reqs[0].ssid, "home") && !strcmp(r.f.reqs[0].pass, "password1"));
    CHECK(r.L().busy == 1 && r.L().req_seq == 1 && r.L().last_err == NetErr::None);
    CHECK(r.f.pubs.size() == 1 && r.f.frees == 2 && r.f.unwiped == 0 && r.f.owned.empty()); }
  { Rig r; r.ready(); r.join("home", nullptr);      // an open network: pass nullptr
    CHECK(r.f.reqs.size() == 1 && r.f.reqs[0].pass[0] == '\0'); CHECK(r.f.frees == 1); }
  { Rig r; r.ready(); r.join("", "password1");
    CHECK(r.L().last_err == NetErr::BadSsid && r.f.request_calls == 0 && r.L().busy == 0 && r.f.frees == 2); }
  { Rig r; r.ready(); r.join("home", "short");
    CHECK(r.L().last_err == NetErr::BadPass && r.f.request_calls == 0 && r.f.unwiped == 0); }
  { Rig r; r.ready(); Command c{}; c.type = CmdType::NetJoin; execCommand(&r.x, r.p, c, nullptr);   // null ssid
    CHECK(r.L().last_err == NetErr::BadSsid); }
  { Rig r; r.ready(); Command c{}; c.type = CmdType::NetApPassSet; c.u.text = r.own("1234567");
    execCommand(&r.x, r.p, c, nullptr);
    CHECK(r.L().last_err == NetErr::BadPass && r.f.request_calls == 0 && r.f.frees == 1 && r.f.unwiped == 0); }
  { Rig r; r.ready(); Command c{}; c.type = CmdType::NetApPassSet; c.u.text = r.own("12345678");
    execCommand(&r.x, r.p, c, nullptr);
    CHECK(r.f.reqs.size() == 1 && r.f.reqs[0].kind == NetRequest::Kind::ApPassSet && !strcmp(r.f.reqs[0].pass, "12345678"));
    CHECK(r.f.unwiped == 0); }
  { Rig r; r.ready(); r.plain(CmdType::NetApPassNew);
    CHECK(r.f.reqs.size() == 1 && r.f.reqs[0].kind == NetRequest::Kind::ApPassNew); }
  { Rig r; r.ready(); r.plain(CmdType::NetScan);
    CHECK(r.f.reqs.size() == 1 && r.f.reqs[0].kind == NetRequest::Kind::Scan); }
  { Rig r; r.ready(); r.f.accept = false; r.plain(CmdType::NetForget);   // the platform did not accept
    CHECK(r.L().last_err == NetErr::Busy && r.L().busy == 0 && r.L().req_seq == 0 && r.f.request_calls == 1);
    CHECK(r.L().refused == 1); }   // F2: the page watches refused, so the driver's refusal must count

  // ---- unavailable, off (F3, D-W12) ----
  { Rig r; r.report(LinkMode::Unavailable); r.wake(); r.f.pubs.clear();
    r.plain(CmdType::NetForget); r.join("home", "password1"); r.plain(CmdType::NetScan);
    unavailable_calls += r.f.request_calls;
    CHECK(r.L().last_err == NetErr::Unsupported && r.f.request_calls == 0 && r.f.pubs.size() == 3 && r.f.owned.empty()); }
  { Rig r; r.ready(); r.p.net.request = nullptr; r.plain(CmdType::NetScan);   // a build without the control
    CHECK(r.L().last_err == NetErr::Unsupported && r.f.request_calls == 0); }
  { Rig r; r.plain(CmdType::NetForget);   // Off: nothing reported yet
    unavailable_calls += r.f.request_calls;
    CHECK(r.L().last_err == NetErr::Busy && r.f.request_calls == 0 && r.f.pubs.size() == 1); }

  // ---- refused while busy (F4, F6) ----
  { Rig r; r.ready(); r.plain(CmdType::NetForget); r.f.pubs.clear();
    r.plain(CmdType::NetScan); r.join("a", "password1"); r.plain(CmdType::NetApPassNew);
    refused_seen += r.L().refused;
    CHECK(r.L().refused == 3 && r.f.request_calls == 1 && r.L().busy == 1 && r.L().last_err == NetErr::None);
    CHECK(r.f.pubs.size() == 3 && r.f.owned.empty() && r.f.unwiped == 0); }
  { Rig r; r.ready(); r.plain(CmdType::NetForget); r.x.net.link.refused = 255; r.plain(CmdType::NetScan);
    CHECK(r.L().refused == 0); }   // wraps

  // ---- sequence numbers ----
  { Rig r; r.ready(); r.x.net.link.req_seq = 255; r.plain(CmdType::NetForget);
    CHECK(r.L().req_seq == 1 && r.f.reqs[0].seq == 1); }   // 0 is skipped

  // ---- timers (D-W20, §20.3.3): pickup 10 s from acceptance; run 60 s from the start; req_seq is kept ----
  { Rig r; r.ready(); r.f.now = 1000; r.plain(CmdType::NetForget); r.plain(CmdType::NetForget);   // (second is sent too: forget preempts)
    CHECK(r.L().busy == 1); }
  { Rig r; r.ready(); r.f.now = 1000; r.plain(CmdType::NetScan); ++pickup_cases;
    r.f.now = 1000 + kNetPickupTimeoutMs; r.tick();                      // exactly the limit: still waiting
    CHECK(r.L().busy == 1);
    r.f.now = 1000 + kNetPickupTimeoutMs + 1; r.f.pubs.clear(); r.tick();
    CHECK(r.L().busy == 0 && r.L().last_err == NetErr::Timeout && r.x.net.timed_out == 1 && r.L().req_seq == 1 && r.f.pubs.size() == 1);
    r.plain(CmdType::NetScan);                                           // a new request is accepted again, with the next seq
    CHECK(r.L().busy == 1 && r.L().req_seq == 2 && r.x.net.timed_out == 0); }
  { Rig r; r.ready(); r.f.now = 1000; r.plain(CmdType::NetScan); ++run_cases;   // started: the pickup timer no longer applies
    r.f.now = 5000; r.report(LinkMode::Ap); r.f.waiting.started_seq = 1; r.wake();
    CHECK(r.x.net.started == 1 && r.L().busy == 1);
    r.f.now = 5000 + kNetPickupTimeoutMs + 1000; r.tick(); CHECK(r.L().busy == 1);       // 16 s after acceptance, 11 s after the start
    r.f.now = 5000 + kNetRunTimeoutMs; r.tick(); CHECK(r.L().busy == 1);
    r.f.now = 5000 + kNetRunTimeoutMs + 1; r.tick();
    CHECK(r.L().busy == 0 && r.L().last_err == NetErr::Timeout && r.x.net.timed_out == 1 && r.L().req_seq == 1); }
  { Rig r; r.ready(); r.f.now = 0; r.plain(CmdType::NetScan); ++pickup_cases;   // late result is kept (M2)
    r.f.now = kNetPickupTimeoutMs + 5; r.tick(); CHECK(r.L().last_err == NetErr::Timeout);
    r.report(LinkMode::Ap, 1, NetErr::NoNetwork); r.f.waiting.started_seq = 1; r.wake();
    if (r.L().last_err != NetErr::NoNetwork || r.x.net.timed_out != 0 || r.L().busy != 0) late_kept = 0;
    CHECK(r.L().last_err == NetErr::NoNetwork && r.x.net.timed_out == 0 && r.L().busy == 0); }
  { Rig r; r.ready(); r.f.now = 0; r.plain(CmdType::NetScan); r.f.now = kNetPickupTimeoutMs + 5; r.tick();   // a result of an older request is not kept
    r.plain(CmdType::NetForget); r.report(LinkMode::Ap, 1, NetErr::Storage); r.wake();
    CHECK(r.L().last_err == NetErr::None && r.L().busy == 1 && r.L().req_seq == 2); }
  { Rig r; r.ready(); r.f.now = 5; r.plain(CmdType::NetForget); ++run_cases;   // completion wins over the timer in one tick
    r.report(LinkMode::Ap, 1, NetErr::Storage); r.f.now = 5 + kNetPickupTimeoutMs + 100; r.f.pubs.clear(); r.tick();
    if (r.f.pubs.size() != 1) take_first = 0;      // the report was taken first: no separate timeout publish
    CHECK(r.f.pubs.size() == 1);
    if (r.L().busy != 0 || r.L().last_err != NetErr::Storage || r.x.net.timed_out != 0) take_first = 0;
    CHECK(r.L().busy == 0 && r.L().last_err == NetErr::Storage && r.x.net.timed_out == 0); }
  { Rig r; r.ready(); r.x.net.link.req_seq = 255; r.f.now = 0xFFFFFF00u; r.plain(CmdType::NetScan); ++pickup_cases;   // clock wrap, seq wrap
    CHECK(r.L().req_seq == 1);
    r.f.now = 0xFFFFFF00u + kNetPickupTimeoutMs + 1; r.tick();
    CHECK(r.L().busy == 0 && r.L().last_err == NetErr::Timeout); }
  { Rig r; r.ready(); r.f.now = 99999999; r.tick();   // idle: no timer, no clock-driven publish
    CHECK(r.L().busy == 0 && r.L().last_err == NetErr::None && r.f.pubs.empty()); }

  // ---- order inside one service pass: scan first, then the link report, then the timers ----
  { Rig r; r.ready(); r.plain(CmdType::NetScan); r.f.pubs.clear(); r.f.order.clear();
    r.f.wait_scan.seq = 1; r.f.wait_scan.count = 1; r.f.have_scan = true;
    r.report(LinkMode::Ap, 1, NetErr::None); r.f.waiting.started_seq = 1; r.tick();
    if (r.f.order != "SL" || r.L().busy != 0) scan_first = 0;
    CHECK(r.f.order == "SL" && r.x.net.scan.seq == 1 && r.L().busy == 0); }
  { Rig r; r.ready(); r.f.order.clear();   // the wake-up commands take in the same order
    r.f.have_scan = true; r.report(LinkMode::Sta);
    Command c{}; c.type = CmdType::NetScanReport; execCommand(&r.x, r.p, c, nullptr);
    CHECK(r.f.order == "SL" && !r.f.have_report && !r.f.have_scan);   // both wake-ups run the same pass (§20.3.3)
    r.report(LinkMode::Ap); r.f.have_scan = true; r.f.order.clear(); r.wake(); CHECK(r.f.order == "SL"); }

  // ---- forget while busy (M1) and NetRetry ----
  { Rig r; r.ready(); r.plain(CmdType::NetScan); const int calls = r.f.request_calls;
    r.plain(CmdType::NetForget);
    if (r.f.request_calls != calls + 1 || r.f.reqs.back().kind != NetRequest::Kind::Forget || r.L().refused != 0 || r.L().req_seq != 2) forget_sent = 0;
    CHECK(r.f.request_calls == calls + 1 && r.f.reqs.back().kind == NetRequest::Kind::Forget && r.f.reqs.back().seq == 2);
    CHECK(r.L().refused == 0 && r.L().req_seq == 2 && r.L().busy == 1);
    r.plain(CmdType::NetScan); CHECK(r.L().refused == 1);               // everything else is still refused
    r.report(LinkMode::Ap, 2, NetErr::None); r.f.waiting.started_seq = 2; r.wake(); CHECK(r.L().busy == 0); }
  { Rig r; r.ready(); r.plain(CmdType::NetRetry);
    CHECK(r.f.reqs.size() == 1 && r.f.reqs[0].kind == NetRequest::Kind::Retry && r.L().busy == 1); }
  { Rig r; r.report(LinkMode::Fallback); r.wake(); r.f.pubs.clear(); r.plain(CmdType::NetRetry);   // Fallback is a reported mode like the others
    CHECK(r.f.request_calls == 1); }

  // ---- no log call, no UI text in any branch (D-W14) ----
  { Rig r; r.ready(); r.join("home", "password1"); r.plain(CmdType::NetForget); r.report(LinkMode::Sta, 1, NetErr::JoinFailed); r.wake();
    r.f.now = 99999; r.tick(); r.plain(CmdType::NetScan);
    CHECK(r.f.log_calls == 0 && r.f.ui_calls == 0); }

  // ---- null members of OwnerOps (the firmware's positional initialiser leaves them null) ----
  { Rig r; r.p.owner.takeLinkReport = nullptr; r.p.owner.takeNetScan = nullptr;
    r.p.owner.publishLink = nullptr; r.p.owner.publishScan = nullptr;
    r.wake(); r.tick(); r.plain(CmdType::NetForget); r.join("a", "password1");
    CHECK(true); }

  printf("merge_cases=%d\n", merge_cases);
  printf("busy_writers=%d\n", busy_violation ? 0 : 1);
  printf("pickup_timeout_cases=%d\n", pickup_cases);
  printf("run_timeout_cases=%d\n", run_cases);
  printf("late_result_kept=%d\n", late_kept);
  printf("take_before_timeout=%d\n", take_first);
  printf("scan_before_done=%d\n", scan_first);
  printf("forget_while_busy_sent=%d\n", forget_sent);
  printf("unavailable_request_calls=%d\n", unavailable_calls);
  printf("refused_while_busy=%d\n", refused_seen);
  printf("%s checks=%d failures=%d\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
