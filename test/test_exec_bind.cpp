// test/test_exec_bind.cpp - lib/app_exec/ExecBind (plan 16 §20.2): every table function reaches
// the fake with its arguments and returns its value; describe / builtinIndexOf / patternOps against
// the real PatternLibrary; liveFrom order; the data facts the executor relies on (A15, kLogLineCap).
#include <stdio.h>
#include <string.h>

#include <string>

#include "ExecBind.h"
#include "PatternLibrary.h"

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

struct FakeEngine : ports::IPulseEngine {
  std::string log;
  app::EngErr ret = app::EngErr::Ok;
  uint32_t a_rpm = 0, a_slots = 0, a_deg = 0;
  const uint8_t* a_table = nullptr;
  uint8_t inv = 0x5a;
  bool run = true, poll = true, freeze = true;
  uint32_t poll_now = 0;
  app::Health h{};
  app::EngErr apply(const app::EngineTable& t, uint32_t rpm) override {
    log += "apply;"; a_table = t.slots; a_slots = t.slot_count; a_deg = t.degrees; a_rpm = rpm; return ret; }
  app::EngErr setRpm(uint32_t rpm) override { log += "setRpm;"; a_rpm = rpm; return ret; }
  app::EngErr start() override { log += "start;"; return ret; }
  app::EngErr stop() override { log += "stop;"; return ret; }
  void setInvert(uint8_t m) override { log += "setInvert;"; inv = m; }
  uint8_t invert() override { return inv; }
  bool running() override { return run; }
  bool healthPoll(uint32_t now_us, app::Health* out) override {
    poll_now = now_us; if (!poll) return false; *out = h; return true; }
  uint16_t edgeCounter() override { log += "edge;"; return 0xBEEF; }
  uint32_t cycleStartUs() override { return 0x01020304u; }
  uint32_t cycleDurationUs() override { log += "cycle;"; return 0xA1B2C3D4u; }
  bool debugFreeze() override { return freeze; }
};

struct FakeClock : ports::IClock {
  uint32_t ms = 111, us = 222;
  uint32_t nowMs() override { return ms; }
  uint32_t nowUs() override { return us; }
};

static FakeEngine* g_eng_for_rpm = nullptr;
static uint32_t sweepRpm() { g_eng_for_rpm->log += "sweep;"; return 4321; }

int main() {
  using namespace app;
  FakeEngine e;
  const EngineOps o = app_exec::engineOps(&e);
  CHECK(o.ctx == &e);
  static const uint8_t tab[3] = {1, 0, 1};
  const EngErr all[] = {EngErr::Ok, EngErr::NotInitialized, EngErr::NoTable, EngErr::BadSlotCount, EngErr::BadRpm,
                        EngErr::TimerFail, EngErr::GpioFail, EngErr::BufferOverflow, EngErr::PeriodTooShort,
                        EngErr::WrongCore};
  for (EngErr r : all) {
    e.ret = r;
    CHECK(o.apply(o.ctx, EngineTable{tab, 3, 720}, 2500) == r);
    CHECK(e.a_table == tab && e.a_slots == 3 && e.a_deg == 720 && e.a_rpm == 2500);
    CHECK(o.setRpm(o.ctx, 777) == r && e.a_rpm == 777);
    CHECK(o.start(o.ctx) == r);
    CHECK(o.stop(o.ctx) == r);
  }
  e.log.clear();
  e.ret = EngErr::Ok;
  (void)o.apply(o.ctx, EngineTable{tab, 3, 720}, 1);
  (void)o.setRpm(o.ctx, 1);
  (void)o.start(o.ctx);
  (void)o.stop(o.ctx);
  CHECK(e.log == "apply;setRpm;start;stop;");
  o.setInvert(o.ctx, 0x03);
  CHECK(e.inv == 0x03 && o.invert(o.ctx) == 0x03);
  e.run = false; CHECK(!o.running(o.ctx)); e.run = true; CHECK(o.running(o.ctx));
  e.freeze = false; CHECK(!o.debugFreeze(o.ctx)); e.freeze = true; CHECK(o.debugFreeze(o.ctx));
  CHECK(o.edgeCounter(o.ctx) == 0xBEEF);
  CHECK(o.cycleStartUs(o.ctx) == 0x01020304u);
  {  // healthPoll: false leaves *out; true copies every field
    Health out{}; out.rpm = 99; out.edge = 7;
    e.poll = false;
    CHECK(!o.healthPoll(o.ctx, 4242, &out) && out.rpm == 99 && out.edge == 7 && e.poll_now == 4242);
    e.poll = true;
    e.h = Health{}; e.h.event = HealthEvent::Persisting; e.h.running = true; e.h.stall_count = 3; e.h.rpm = 1234;
    e.h.period_ticks = 0x1122334455667788ull; e.h.edge = 9;
    CHECK(o.healthPoll(o.ctx, 5, &out) && out.event == HealthEvent::Persisting && out.running &&
          out.stall_count == 3 && out.rpm == 1234 && out.period_ticks == 0x1122334455667788ull && out.edge == 9);
  }

  FakeClock c;
  const ClockOps co = app_exec::clockOps(&c);
  CHECK(co.ctx == &c && co.nowMs(co.ctx) == 111 && co.nowUs(co.ctx) == 222);
  c.ms = 5; c.us = 6; CHECK(co.nowMs(co.ctx) == 5 && co.nowUs(co.ctx) == 6);

  // describe / builtinIndexOf
  CHECK(PatternLibrary::builtinCount() >= 2);
  CHECK(app_exec::builtinIndexOf(nullptr) == -1);
  for (size_t i = 0; i < PatternLibrary::builtinCount(); ++i)
    CHECK(app_exec::builtinIndexOf(PatternLibrary::builtinByIndex(i)) == (int16_t)i);
  {
    const PatternRef* p = PatternLibrary::builtinByIndex(0);
    PatternDesc d{};
    app_exec::describe(p, &d);
    CHECK(d.handle == p && d.key == p->name_key && d.table.slots == p->table && d.table.slot_count == p->slot_count &&
          d.table.degrees == p->degrees && d.channel_mask == p->channel_mask && d.builtin_index == 0);
    static uint8_t ut[4] = {1, 1, 0, 0};
    PatternRef u{ut, 4, 360, 0.f, 0x05, "bind_user"};
    CHECK(PatternLibrary::registerUserPattern("bind_user", u));
    const PatternRef* r = PatternLibrary::findByKey("bind_user");
    CHECK(r != nullptr && r != &u);
    app_exec::describe(r, &d);
    CHECK(d.handle == r && !strcmp(d.key, "bind_user") && d.table.slots == ut && d.table.slot_count == 4 &&
          d.table.degrees == 360 && d.channel_mask == 0x05 && d.builtin_index == -1);
    CHECK(app_exec::builtinIndexOf(r) == -1);

    // patternOps
    const PatternOps po = app_exec::patternOps();
    CHECK(po.ctx == nullptr);
    PatternDesc a{}, b{};
    CHECK(po.builtin(po.ctx, 0, &a));
    app_exec::describe(PatternLibrary::builtinByIndex(0), &b);
    CHECK(!memcmp(&a, &b, sizeof a));
    const size_t n = PatternLibrary::builtinCount();
    CHECK(po.builtin(po.ctx, n - 1, &a) && a.builtin_index == (int16_t)(n - 1));
    PatternDesc keep{}; keep.handle = &keep; keep.builtin_index = 77;
    PatternDesc probe = keep;
    CHECK(!po.builtin(po.ctx, n, &probe) && !memcmp(&probe, &keep, sizeof probe));
    CHECK(!po.byKey(po.ctx, "no_such_key", &probe) && !memcmp(&probe, &keep, sizeof probe));
    CHECK(po.byKey(po.ctx, PatternLibrary::builtinByIndex(1)->name_key, &a) && a.builtin_index == 1);
    CHECK(po.byKey(po.ctx, "bind_user", &a) && a.handle == r && a.builtin_index == -1);
    CHECK(PatternLibrary::unregisterUser("bind_user"));
  }

  // liveFrom: the three reads in the manager's order
  {
    FakeEngine le;
    g_eng_for_rpm = &le;
    Live l{};
    app_exec::liveFrom(le, sweepRpm, &l);
    CHECK(l.rpm_now == 4321 && l.edge == 0xBEEF && l.cycle_us == 0xA1B2C3D4u);
    CHECK(le.log == "sweep;edge;cycle;");
  }

  // data facts (A15, D14): no built-in key collides with the directory's keys; all keys fit 63 chars
  for (size_t i = 0; i < PatternLibrary::builtinCount(); ++i) {
    const char* k = PatternLibrary::builtinByIndex(i)->name_key;
    CHECK(k != nullptr);
    if (!k) continue;
    CHECK(strcmp(k, "scratch_dsl") != 0);
    CHECK(strncmp(k, "captured_", 9) != 0);
    CHECK(strlen(k) <= 63);
  }

  printf("checks=%d fail=%d\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
