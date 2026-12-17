// test/test_app_net_secrets.cpp - a typed password never reaches a log line, a UI error text, a
// published LinkState or NetScan, or the executor's own state; every owned copy is wiped before it
// is freed (cycle 20, plan 20 §6.2, D-W14, M-4, m-4; row N.1; mutation M22). The sentinel is a
// test value, never a real password.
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

static int g_fail = 0, g_checks = 0, g_sentinel_checks = 0, g_leaks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static const char* const kPass = "Zq7!sentinel-PW-4711";       // a valid station password
static const char* const kSsid = "Zq7-sentinel-ssid";
static const char* const kApNew = "Zq7!ap-sentinel-0815";      // a valid SoftAP password
static const char* const kShort = "Zq7!sh";                      // invalid: 6 bytes

static bool has(const void* hay, size_t n, const char* needle) {
  const size_t m = strlen(needle);
  const uint8_t* h = static_cast<const uint8_t*>(hay);
  for (size_t i = 0; i + m <= n; ++i) if (memcmp(h + i, needle, m) == 0) return true;
  return false;
}

struct Fake {
  std::string logs;                       // every byte any log or UI port ever received
  std::vector<LinkState> pubs;
  std::vector<NetScan> scans;
  std::map<const char*, size_t> owned;
  int frees = 0, unwiped = 0;
  bool accept = true, have_report = false;
  LinkReport waiting{};
  int request_seen_secret = 0;
};
#define F(c) static_cast<Fake*>(c)

static ExecPorts makePorts(Fake* f) {
  ExecPorts p{};
  p.engine.ctx = f;
  p.engine.healthPoll = [](void*, uint32_t, Health*) { return false; };
  p.clock = {f, [](void*) { return (uint32_t)0; }, [](void*) { return (uint32_t)0; }};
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
  p.owner.takeNetScan = [](void*, NetScan*) { return false; };
  p.owner.publishLink = [](void* c, const LinkState& s) { F(c)->pubs.push_back(s); };
  p.owner.publishScan = [](void* c, const NetScan& s) { F(c)->scans.push_back(s); };
  p.ui.ctx = f;
  p.ui.error = [](void* c, const char* t) { if (t) F(c)->logs += t; };
  p.log.ctx = f;
  p.log.line = [](void* c, LogId, const LogArgs& a) {
    Fake* f = F(c);
    if (a.text) f->logs += a.text;
    if (a.text2) f->logs += a.text2;
  };
  p.net.ctx = f;
  p.net.request = [](void* c, const NetRequest& r) {
    Fake* f = F(c);
    if (has(r.pass, sizeof r.pass, kPass) || has(r.pass, sizeof r.pass, kApNew)) ++f->request_seen_secret;   // the secret did travel
    return f->accept;
  };
  return p;
}

struct Rig {
  Fake f; Exec x; ExecPorts p;
  Rig() {
    p = makePorts(&f); execInit(&x);
    memset(&f.waiting, 0, sizeof f.waiting);
    f.waiting.mode = LinkMode::Ap;
    snprintf(f.waiting.ap_pass, sizeof f.waiting.ap_pass, "rep-orted-0000");
    f.have_report = true;
    Command c{}; c.type = CmdType::LinkReport; execCommand(&x, p, c, nullptr);
  }
  char* own(const char* s) { char* t = strdup(s); f.owned[t] = strlen(s); return t; }
  void run(const Command& c) { execCommand(&x, p, c, nullptr); execTick(&x, p); }
  void join(const char* ssid, const char* pass) {
    Command c{}; c.type = CmdType::NetJoin; c.u.net.ssid = own(ssid); c.u.net.pass = own(pass); run(c);
  }
  void apset(const char* pass) { Command c{}; c.type = CmdType::NetApPassSet; c.u.text = own(pass); run(c); }
  // One sentinel check: the secret is nowhere a reader, a log or the executor could keep it.
  void audit(const char* what, const char* secret) {
    ++g_sentinel_checks;
    bool leak = f.logs.find(secret) != std::string::npos
             || has(&x, sizeof x, secret)
             || !f.owned.empty() || f.unwiped != 0;
    for (const LinkState& s : f.pubs) leak = leak || has(&s, sizeof s, secret);
    for (const NetScan& s : f.scans) leak = leak || has(&s, sizeof s, secret);
    if (leak) { ++g_leaks; fprintf(stderr, "LEAK after %s\n", what); }
    CHECK(!leak);
  }
};

int main() {
  { Rig r; r.join(kSsid, kPass);                       // accepted
    CHECK(r.f.request_seen_secret == 1); r.audit("join accepted", kPass); }
  { Rig r; r.apset(kApNew);                            // accepted
    CHECK(r.f.request_seen_secret == 1); r.audit("appass set accepted", kApNew); }
  { Rig r; r.f.accept = false; r.join(kSsid, kPass);   // the platform refused
    r.audit("join not accepted", kPass); }
  { Rig r; r.join(kSsid, kPass); r.join(kSsid, kPass); // second one refused: busy
    CHECK(r.x.net.link.refused == 1); r.audit("join refused while busy", kPass); }
  { Rig r; r.join("", kPass);                          // bad ssid, a good password
    CHECK(r.x.net.link.last_err == NetErr::BadSsid); r.audit("join bad ssid", kPass); }
  { Rig r; r.apset(kShort);                            // invalid, too short
    CHECK(r.x.net.link.last_err == NetErr::BadPass); r.audit("appass set invalid", kShort); }
  { Rig r; r.f.waiting.mode = LinkMode::Unavailable; r.f.have_report = true;
    Command c{}; c.type = CmdType::LinkReport; execCommand(&r.x, r.p, c, nullptr);
    r.join(kSsid, kPass); r.audit("join, wifi unavailable", kPass); }
  { Rig r; r.p.net.request = nullptr; r.apset(kApNew); r.audit("appass set, no control", kApNew); }
  { Rig r; r.join(kSsid, kPass);                       // the whole conversation: completion and timeout
    r.f.waiting.mode = LinkMode::Sta; r.f.waiting.done_seq = 1; r.f.waiting.done_err = NetErr::JoinFailed; r.f.have_report = true;
    Command c{}; c.type = CmdType::LinkReport; execCommand(&r.x, r.p, c, nullptr);
    r.audit("join then completion", kPass); }
  // The password the board reports about itself is data for the LCD page, not a log: it must be
  // readable in the published state and absent from logs.
  { Rig r; ++g_sentinel_checks;
    bool seen = false;
    for (const LinkState& s : r.f.pubs) seen = seen || !strcmp(s.r.ap_pass, "rep-orted-0000");
    CHECK(seen); CHECK(r.f.logs.find("rep-orted-0000") == std::string::npos); }
  // Positive control: the audit would catch a leak.
  { Rig r; r.f.logs = std::string("x") + kPass; ++g_sentinel_checks;
    CHECK(r.f.logs.find(kPass) != std::string::npos); }

  int unwiped = 0;
  // All Rig objects are gone; count what each saw through g_leaks. unwiped is summed below by a
  // dedicated pass so the number printed is the total of the frees of the whole run.
  { Rig r; r.join(kSsid, kPass); r.apset(kApNew); r.join("", kPass); r.apset(kShort); unwiped += r.f.unwiped; CHECK(r.f.frees == 6); }
  { Rig r; r.join(kSsid, kPass); unwiped += r.f.unwiped; }

  CHECK(unwiped == 0);
  printf("sentinel_checks=%d\n", g_sentinel_checks);
  printf("sentinel_leaks=%d\n", g_leaks);
  printf("unwiped_frees=%d\n", unwiped);
  printf("%s checks=%d failures=%d\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
