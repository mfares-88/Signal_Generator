// test/test_exec_log.cpp - lib/app_exec/ExecLog (plan 16 §20.2, D14): each LogId against the frozen
// format string applied by snprintf (manager.inc, boot.inc); the longest line (STAT, 63-character
// key, every number at full width) is not cut; truncation, null sink, missing health, write count.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "ExecLog.h"
#include "SlotPeriod.h"

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
static void eq(const char* row, const std::string& got, const std::string& want) {
  ++g_checks;
  if (got != want) { fprintf(stderr, "FAIL row %s\n  got:  [%s]\n  want: [%s]\n", row, got.c_str(), want.c_str()); ++g_fail; }
}

struct Sink : ports::ILog {
  std::vector<std::string> w;
  void write(const char* b, size_t n) override { w.emplace_back(b, n); }
};

static std::string fmt(app::LogId id, const app::LogArgs& a, size_t cap = app_exec::kLogLineCap) {
  char b[512];
  memset(b, 'X', sizeof b);
  const size_t n = app_exec::execLogFormat(id, a, b, cap);
  CHECK(n < cap && b[n] == '\0' && n == strlen(b));
  return std::string(b, n);
}

static std::string s(const char* f, ...) __attribute__((format(printf, 1, 2)));
static std::string s(const char* f, ...) {
  char b[512];
  va_list ap;
  va_start(ap, f);
  vsnprintf(b, sizeof b, f, ap);
  va_end(ap);
  return b;
}

static app::Health H() {
  app::Health h{};
  h.event = app::HealthEvent::Stalled;
  h.running = true; h.stalled = true; h.recover_tried = true; h.recover_ok = true;
  h.stall_count = 7; h.rpm_rejects = 3; h.rpm = 2500; h.age_ms = 1234; h.limit_ms = 999;
  h.period_ticks = 123456789012ull; h.bound_ticks = 98765432109ull;
  h.count0 = 0x0000000A0000000Bull; h.count1 = 0x0000000A0000000Cull;
  h.edge = 321;
  return h;
}

int main() {
  using app::LogId;
  app::LogArgs a{};
  a.text = "why";
  eq("ApplyFailed", fmt(LogId::ApplyFailed, a), "[gen] apply failed: why\n");
  eq("OutputStopped", fmt(LogId::OutputStopped, a), "[gen] output stopped\n");
  { app::LogArgs b{}; b.u0 = 6000; b.text = "RPM too high for this pattern";
    eq("SetRpmRejected", fmt(LogId::SetRpmRejected, b), "[main] MSG_SET_RPM 6000 rejected: RPM too high for this pattern\n"); }
  eq("StartRejected", fmt(LogId::StartRejected, a), "[main] MSG_START rejected: why\n");
  eq("StopRejected", fmt(LogId::StopRejected, a), "[main] MSG_STOP rejected: why\n");
  eq("PatternApplyFailed", fmt(LogId::PatternApplyFailed, a), "[main] pattern apply failed: why\n");
  eq("NamedApplyFailed", fmt(LogId::NamedApplyFailed, a), "[main] named pattern apply failed: why\n");
  eq("BootStartFailed", fmt(LogId::BootStartFailed, a), "[boot] start failed: why\n");

  const app::Health h = H();
  const uint64_t alarm = slot_period::kAlarmTicks;
  { app::LogArgs b{}; b.health = &h; b.text = "rearm:ok";
    eq("Stall moving", fmt(LogId::Stall, b),
       s("[gen] STALL n=7 age_ms=1234 limit_ms=999 bound_ticks=98765432109 rpm=2500 edge=321 "
         "count=0x0000000a0000000b alarm=0x%016llx moving=1 action=rearm:ok\n", (unsigned long long)alarm));
    app::Health h2 = h; h2.count1 = h2.count0; b.health = &h2; b.text = "none";
    eq("Stall not moving", fmt(LogId::Stall, b),
       s("[gen] STALL n=7 age_ms=1234 limit_ms=999 bound_ticks=98765432109 rpm=2500 edge=321 "
         "count=0x0000000a0000000b alarm=0x%016llx moving=0 action=none\n", (unsigned long long)alarm)); }
  { app::LogArgs b{}; b.health = &h;
    eq("StallPersist", fmt(LogId::StallPersist, b), "[gen] STALL-PERSIST n=7 age_ms=1234 count=0x0000000a0000000b moving=1\n");
    eq("RpmLimit", fmt(LogId::RpmLimit, b),
       s("[gen] RPM-LIMIT rejects=3 rpm=2500 period_ticks=123456789012 min_ticks=%llu\n",
         (unsigned long long)slot_period::minPeriodTicks(slot_period::kTimerHz))); }
  { app::LogArgs b{}; b.u0 = 7; b.text = "fault";
    eq("StallEnd", fmt(LogId::StallEnd, b), "[gen] STALL-END n=7 cause=fault\n"); }
  { app::LogArgs b{}; b.health = &h; b.flag = true; b.u0 = 1000; b.text = "b0"; b.u1 = 5; b.u2 = 2; b.i0 = 3; b.i1 = -1; b.u3 = 3456;
    eq("Stat", fmt(LogId::Stat, b),
       "STAT run=1 rpm=2500 base=1000 pat=b0 inv=0x05 sweep=2 per=123456789012 stall=7 stalled=1 rej=3 edge=321 nvs=3 from=- stk=3456\n");
    b.flag = false; b.i0 = -1; b.i1 = 2; b.text = "-";
    eq("Stat, run 0, nvs absent", fmt(LogId::Stat, b),
       "STAT run=0 rpm=2500 base=1000 pat=- inv=0x05 sweep=2 per=123456789012 stall=7 stalled=1 rej=3 edge=321 nvs=- from=2 stk=3456\n"); }
  eq("StallTestDone", fmt(LogId::StallTestDone, {}), "[gen] STALLTEST: timer stopped behind the engine\n");
  eq("StallTestNotDone", fmt(LogId::StallTestNotDone, {}), "[gen] STALLTEST: not done (output not running or generator unavailable)\n");
  eq("IsrCostNeedsRunning", fmt(LogId::IsrCostNeedsRunning, {}), "ERR ISRCOST needs running output and sweep off\n");
  eq("IsrCostStalled", fmt(LogId::IsrCostStalled, {}), "ERR ISRCOST output stalled\n");
  eq("IsrCostNoAlarm", fmt(LogId::IsrCostNoAlarm, {}), "ERR ISRCOST no alarm during the 200 ms window\n");
  { app::LogArgs b{}; b.q0 = 1000; b.u0 = 900; b.u1 = 1000; b.q1 = 2500; b.u2 = 10;
    eq("IsrCost", fmt(LogId::IsrCost, b), "[gen] ISRCOST period_ticks=1000 n_run=900 n_stop=1000 cost_ns=2500 load_pct=10\n"); }

  // The longest line: STAT, 63-character key, every number at full width.
  {
    app::Health m{};
    m.running = true; m.stalled = true; m.stall_count = 0xFFFFFFFFu; m.rpm_rejects = 0xFFFFFFFFu; m.rpm = 0xFFFFFFFFu;
    m.period_ticks = 0xFFFFFFFFFFFFFFFFull; m.edge = 0xFFFF;
    const std::string key(63, 'k');
    app::LogArgs b{}; b.health = &m; b.flag = true; b.u0 = 0xFFFFFFFFu; b.text = key.c_str(); b.u1 = 0xFF; b.u2 = 0xFF;
    b.i0 = 0x7FFFFFFF; b.i1 = 0x7FFFFFFF; b.u3 = 0xFFFFFFFFu;
    const std::string got = fmt(LogId::Stat, b);
    CHECK(got.size() == 253);
    CHECK(got.back() == '\n');
    eq("STAT widest", got,
       "STAT run=1 rpm=4294967295 base=4294967295 pat=" + key + " inv=0xff sweep=255 per=18446744073709551615 "
       "stall=4294967295 stalled=1 rej=4294967295 edge=65535 nvs=2147483647 from=2147483647 stk=4294967295\n");
    CHECK(got.size() < app_exec::kLogLineCap);
  }

  // Truncation: at most cap - 1 bytes and a NUL; the return is the bytes stored.
  {
    char b[32];
    memset(b, 'X', sizeof b);
    app::LogArgs t{}; t.text = "reason";
    const size_t n = app_exec::execLogFormat(LogId::ApplyFailed, t, b, 16);
    CHECK(n == 15 && b[15] == '\0' && !strncmp(b, "[gen] apply fai", 15) && b[16] == 'X');
    CHECK(app_exec::execLogFormat(LogId::ApplyFailed, t, b, 1) == 0 && b[0] == '\0');
    CHECK(app_exec::execLogFormat(LogId::ApplyFailed, t, nullptr, 0) == 0);
  }
  // A nullptr text is formatted as "".
  eq("null text", fmt(LogId::ApplyFailed, {}), "[gen] apply failed: \n");
  // An id that is not an enumerator, and a health line without health: 0 bytes.
  {
    char b[64];
    CHECK(app_exec::execLogFormat((LogId)200, a, b, sizeof b) == 0);
    const LogId needs[] = {LogId::Stall, LogId::StallPersist, LogId::Stat, LogId::RpmLimit};
    for (LogId id : needs) { app::LogArgs n{}; n.text = "x"; CHECK(app_exec::execLogFormat(id, n, b, sizeof b) == 0); }
  }

  // execLogLine / execLogOps: one write per line, none for 0 bytes, none for a null sink.
  {
    Sink k;
    const app::LogOps o = app_exec::execLogOps(&k);
    CHECK(o.ctx == &k && o.line == app_exec::execLogLine);
    o.line(o.ctx, LogId::OutputStopped, {});
    app::LogArgs t{}; t.text = "r";
    o.line(o.ctx, LogId::StartRejected, t);
    CHECK(k.w.size() == 2 && k.w[0] == "[gen] output stopped\n" && k.w[1] == "[main] MSG_START rejected: r\n");
    app::LogArgs none{};
    o.line(o.ctx, LogId::Stall, none);            // health missing: nothing written
    o.line(o.ctx, (LogId)99, none);               // not an enumerator: nothing written
    CHECK(k.w.size() == 2);
    const app::LogOps nul = app_exec::execLogOps(nullptr);
    CHECK(nul.ctx == nullptr);
    nul.line(nul.ctx, LogId::OutputStopped, {});  // dropped, no crash
    app_exec::execLogLine(nullptr, LogId::ApplyFailed, t);
    CHECK(k.w.size() == 2);
  }

  printf("checks=%d fail=%d\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
