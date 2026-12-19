// test/test_app_executor.cpp - golden rows of the executor (plan 16 §6.11). Each row runs one
// command, one tick or the boot block against a recording fake and compares the exact order of
// port calls (I9: every commit precedes every UI notification of the same command), the log events
// and the executor's own state. Expected strings are derived from the frozen manager text
// (test/reference/frozen16/manager.inc, boot.inc), statement by statement. The seeded breadth is
// test_app_executor_diff; these rows are the readable anchors and the mutation targets ME1-ME14.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <string>

#include "app_core/Executor.h"

using namespace app;

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)
static void eq(const char* row, const std::string& got, const std::string& want) {
  ++g_checks;
  if (got != want) {
    fprintf(stderr, "FAIL row %s\n  got:  %s\n  want: %s\n", row, got.c_str(), want.c_str());
    ++g_fail;
  }
}

static uint8_t kTab0[4] = {1, 0, 1, 0}, kTab1[6] = {1, 1, 0, 0, 1, 0}, kTabD[5] = {1, 0, 0, 1, 0};

struct Fake {
  std::string log;
  EngErr apply_err = EngErr::Ok, setrpm_err = EngErr::Ok, start_err = EngErr::Ok, stop_err = EngErr::Ok;
  int apply_fail_count = -1;   // >= 0: only the first n applies fail
  bool running = false;
  uint8_t inv = 0;
  bool keep_inv = false;       // setInvert keeps the other channel bits: stored mask = (old & ~1) | (m & 1)
  bool poll_ret = false;
  Health poll_h{};
  uint32_t edge = 0, cyc = 1;
  bool progress = false;       // the edge counter moves on every busy loop
  uint32_t busy[2] = {0, 0};
  int busy_i = 0;
  uint32_t now_ms = 0;
  PatternDesc builtin[2]{}, dsl_desc{};
  bool compile_ok = true, freeze_ok = true, cap_stop_ok = true, cap_start_ok = true, save_ok = true,
       load_ok = true, rm_ok = true;
  SavedShape shape_next{0, -1};
  const char* loop_text = nullptr;
  LogArgs last{};
  LogId last_id = LogId::ApplyFailed;
  int stat_lines = 0, rpm_limit_lines = 0;
  int32_t schema = 3, from = -1;
  uint32_t stack = 3456;
  AppState state{};
  bool adopt_null = false;     // the user tier is full: adopt returns a null handle
  std::string compile_err;     // text lastError returns (empty: nullptr)
  std::string stored_src = "SRC";   // what d.load writes into dst
  bool alloc_fail = false;
  char abuf[kDslSourceCap + 1] = {0};
  TableInfo last_ti{};
  const uint8_t* last_tab = reinterpret_cast<const uint8_t*>(1);
  const uint8_t* applied_slots = nullptr;   // the table pointer the engine apply received last
};

static void L(Fake* f, const char* fmt, ...) {
  char b[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  f->log += b;
}
static std::string Lg(LogId id, const char* text = "", unsigned u0 = 0) {
  char b[200];
  snprintf(b, sizeof b, "L%d[%s|%u];", (int)id, text, u0);
  return b;
}
static const char* S(const char* s) { return s ? s : "null"; }

#define F(c) static_cast<Fake*>(c)

static ExecPorts makePorts(Fake* f) {
  ExecPorts p{};
  p.engine = {f,
    [](void* c, const EngineTable& t, uint32_t r) {
      Fake* f = F(c);
      L(f, "apply(%u,%u);", (unsigned)t.slot_count, (unsigned)r);
      f->applied_slots = t.slots;
      EngErr e = f->apply_err;
      if (f->apply_fail_count == 0) e = EngErr::Ok;
      else if (f->apply_fail_count > 0) --f->apply_fail_count;
      if (e == EngErr::TimerFail || e == EngErr::GpioFail) f->running = false;   // fail-stop
      return e;
    },
    [](void* c, uint32_t r) { L(F(c), "setRpm(%u);", (unsigned)r); return F(c)->setrpm_err; },
    [](void* c) { Fake* f = F(c); L(f, "start;"); if (f->start_err == EngErr::Ok) f->running = true; return f->start_err; },
    [](void* c) { Fake* f = F(c); L(f, "stop;"); if (f->stop_err == EngErr::Ok) f->running = false; return f->stop_err; },
    [](void* c, uint8_t m) { L(F(c), "inv(%u);", (unsigned)m); Fake* f = F(c); f->inv = f->keep_inv ? (uint8_t)((f->inv & ~1u) | (m & 1u)) : m; },
    [](void* c) { return F(c)->inv; },
    [](void* c) { return F(c)->running; },
    [](void* c, uint32_t, Health* out) { Fake* f = F(c); L(f, "poll;"); if (!f->poll_ret) return false; *out = f->poll_h; return true; },
    [](void* c) { L(F(c), "freeze;"); return F(c)->freeze_ok; },
    [](void* c) { return (uint16_t)F(c)->edge; },
    [](void* c) { return F(c)->cyc; }};
  p.clock = {f, [](void* c) { return F(c)->now_ms; }, [](void*) { return (uint32_t)0; }};
  p.patterns = {f,
    [](void* c, size_t i, PatternDesc* d) { if (i >= 2) return false; *d = F(c)->builtin[i]; return true; },
    [](void* c, const char* k, PatternDesc* d) {
      Fake* f = F(c);
      for (int i = 0; i < 2; ++i) if (!strcmp(f->builtin[i].key, k)) { *d = f->builtin[i]; return true; }
      if (!strcmp(k, "scratch_dsl") && f->dsl_desc.key) { *d = f->dsl_desc; return true; }
      return false;
    }};
  p.dsl = {f,
    [](void* c, const char*, PatternDesc* d) { Fake* f = F(c); L(f, "d.compile;"); if (!f->compile_ok) return false;
      *d = PatternDesc{nullptr, nullptr, EngineTable{kTabD, 5, 360}, 1, -1}; return true; },
    [](void* c) { L(F(c), "d.discard;"); },
    [](void* c, PatternDesc* d) { Fake* f = F(c); L(f, "d.adopt;");
      if (f->adopt_null) { *d = PatternDesc{}; return; }
      f->dsl_desc = PatternDesc{&f->dsl_desc, "scratch_dsl", EngineTable{kTabD, 5, 360}, 1, -1}; *d = f->dsl_desc; },
    [](void* c) { L(F(c), "d.drop;"); },
    [](void* c, const char* n, const char* s) { L(F(c), "d.save(%s|%s);", S(n), S(s)); return F(c)->save_ok; },
    [](void* c, const char* n, char* dst, uint16_t cap) { Fake* f = F(c); L(f, "d.load(%s);", S(n));
      if (f->load_ok && dst && cap) { snprintf(dst, cap, "%s", f->stored_src.c_str()); }
      return f->load_ok; },
    [](void* c, const char* n) { L(F(c), "d.rm(%s);", S(n)); return F(c)->rm_ok; },
    nullptr, nullptr};
  p.capture = {f,
    [](void* c) { L(F(c), "c.stop;"); return F(c)->cap_stop_ok; },
    [](void* c, uint16_t r) { L(F(c), "c.start(%u);", (unsigned)r); return F(c)->cap_start_ok; },
    [](void* c, uint32_t r) { L(F(c), "c.loop(%u);", (unsigned)r); return F(c)->loop_text; }};
  p.settings = {f,
    [](void* c, uint32_t r) { L(F(c), "n.deb(%u);", (unsigned)r); },
    [](void* c, uint8_t m) { L(F(c), "n.inv(%u);", (unsigned)m); return true; },
    [](void* c, const char* k) { L(F(c), "n.key(%s);", S(k)); return true; },
    [](void* c, uint16_t l, uint16_t h, uint8_t m, uint32_t i) { L(F(c), "n.sweep(%u,%u,%u,%u);", (unsigned)l, (unsigned)h, (unsigned)m, (unsigned)i); return true; },
    [](void* c, const Settings&) { L(F(c), "n.save;"); },
    [](void* c) { L(F(c), "n.tick;"); }};
  p.sweep = {f,
    [](void* c, uint16_t l, uint16_t h, uint8_t m, uint32_t i) { L(F(c), "w.set(%u,%u,%u,%u);", (unsigned)l, (unsigned)h, (unsigned)m, (unsigned)i); },
    [](void* c, uint32_t r) { L(F(c), "w.base(%u);", (unsigned)r); }};
  p.owner = {f,
    [](void* c, const AppState& s) { Fake* f = F(c); f->state = s;
      L(f, "state(r=%u,run=%u,inv=%u);", (unsigned)s.base_rpm, (unsigned)s.running, (unsigned)s.inverted); },
    [](void* c, const TableInfo& i, const uint8_t* t) { F(c)->last_ti = i; F(c)->last_tab = t; L(F(c), "table(%u);", (unsigned)i.slot_count); },
    [](void* c, const PatternDesc*, SavedShape* now) { L(F(c), "pub;"); *now = F(c)->shape_next; },
    [](void* c, const char* t) { L(F(c), "o.loopback(%s);", S(t)); },
    [](void* c, const char* t) { L(F(c), "o.free(%s);", S(t)); },
    nullptr};
  p.ui = {f,
    [](void* c, uint32_t r) { L(F(c), "u.rpm(%u);", (unsigned)r); },
    [](void* c, uint8_t i) { L(F(c), "u.pat(%u);", (unsigned)i); },
    [](void* c, bool b) { L(F(c), "u.run(%d);", (int)b); },
    [](void* c, bool b) { L(F(c), "u.inv(%d);", (int)b); },
    [](void* c, uint8_t m, uint8_t i) { L(F(c), "u.ch(%02x,%02x);", (unsigned)m, (unsigned)i); },
    [](void* c, const char* t) { L(F(c), "u.err(%s);", S(t)); },
    [](void* c) { L(F(c), "u.saved;"); }};
  p.log = {f, [](void* c, LogId id, const LogArgs& a) {
    Fake* f = F(c);
    f->last = a; f->last_id = id;
    if (id == LogId::Stat) ++f->stat_lines;
    if (id == LogId::RpmLimit) ++f->rpm_limit_lines;
    L(f, "%s", Lg(id, S(a.text) == std::string("null") ? "" : a.text, a.u0).c_str());
  }};
  p.diag = {f,
    [](void* c) { Fake* f = F(c); L(f, "busy;"); if (f->progress) ++f->edge; return f->busy[f->busy_i++ & 1]; },
    [](void*) { return (uint32_t)40000000u; },
    [](void* c) { return F(c)->schema; },
    [](void* c) { return F(c)->from; },
    [](void* c) { return F(c)->stack; }};
  p.dsl.lastError = [](void* c) -> const char* { Fake* f = F(c); L(f, "d.lastErr;"); return f->compile_err.empty() ? nullptr : f->compile_err.c_str(); };
  p.dsl.markStored = [](void* c, const char* n) { L(F(c), "d.mark(%s);", S(n)); };
  p.owner.textAlloc = [](void* c, size_t n) -> char* { Fake* f = F(c); L(f, "o.alloc(%u);", (unsigned)n); return f->alloc_fail ? nullptr : f->abuf; };
  return p;
}

struct Rig {
  Fake f;
  Exec x;
  ExecPorts p;
  Rig() {
    f.builtin[0] = PatternDesc{&f.builtin[0], "b0", EngineTable{kTab0, 4, 360}, 1, 0};
    f.builtin[1] = PatternDesc{&f.builtin[1], "b1", EngineTable{kTab1, 6, 720}, 3, 1};
    p = makePorts(&f);
    execInit(&x);
    x.settings.rpm = 1000;
    x.cfg_rpm = 1000;
    x.has_active = true;
    x.active = f.builtin[0];
    snprintf(x.settings.pattern_key, sizeof x.settings.pattern_key, "b0");
  }
  void cmd(CmdType t) { Command c{}; c.type = t; run(c, nullptr); }
  void cmdVal(CmdType t, int32_t v) { Command c{}; c.type = t; c.u.val = v; run(c, nullptr); }
  void run(const Command& c, CallResult* r) { f.log.clear(); execCommand(&x, p, c, r); }
  void tick() { f.log.clear(); execTick(&x, p); }
  EngErr play(const PlayTable& t) { f.log.clear(); return execPlayTable(&x, p, t); }
};

int main() {
  const std::string kStall = "Output stalled - see serial";
  const std::string kTimer = "Apply: timer alarm failed";

  { Rig r; r.cmdVal(CmdType::SetRpm, 50);
    eq("SetRpm 50 clamps to 100", r.f.log, "setRpm(100);state(r=100,run=0,inv=0);w.base(100);n.deb(100);u.err();u.rpm(100);");
    CHECK(r.x.cfg_rpm == 100 && r.x.settings.rpm == 100); }
  { Rig r; r.cmdVal(CmdType::SetRpm, 6001);
    eq("SetRpm 6001 clamps to 6000", r.f.log, "setRpm(6000);state(r=6000,run=0,inv=0);w.base(6000);n.deb(6000);u.err();u.rpm(6000);"); }
  { Rig r; r.cmdVal(CmdType::SetRpm, 3000);
    eq("SetRpm 3000 unclamped, no rpm notification", r.f.log, "setRpm(3000);state(r=3000,run=0,inv=0);w.base(3000);n.deb(3000);u.err();"); }
  { Rig r; r.f.setrpm_err = EngErr::PeriodTooShort; r.cmdVal(CmdType::SetRpm, 6000);   // ME2
    eq("SetRpm refused: period", r.f.log, "setRpm(6000);u.rpm(1000);u.err(RPM too high for this pattern);" + Lg(LogId::SetRpmRejected, "RPM too high for this pattern", 6000));
    CHECK(r.x.settings.rpm == 1000 && r.x.cfg_rpm == 1000); }
  { Rig r; r.f.setrpm_err = EngErr::BadRpm; r.cmdVal(CmdType::SetRpm, 2000);
    eq("SetRpm refused: other", r.f.log, "setRpm(2000);u.rpm(1000);u.err(Invalid RPM);"); }
  { Rig r; r.cmd(CmdType::Start);
    eq("Start ok", r.f.log, "start;state(r=1000,run=1,inv=0);u.run(1);u.err();"); CHECK(r.x.running); }
  { Rig r; r.x.stall_active = true; r.cmd(CmdType::Start);
    eq("Start ok keeps the stall text", r.f.log, "start;state(r=1000,run=1,inv=0);u.run(1);u.err(" + kStall + ");"); }
  { Rig r; r.f.start_err = EngErr::TimerFail; r.cmd(CmdType::Start);
    eq("Start refused", r.f.log, "start;u.err(" + kTimer + ");" + Lg(LogId::StartRejected, kTimer.c_str())); CHECK(!r.x.running); }
  { Rig r; r.x.running = true; r.x.stall_active = true; r.cmd(CmdType::Stop);
    eq("Stop ok shows an empty error text", r.f.log, "stop;state(r=1000,run=0,inv=0);u.run(0);u.err();"); CHECK(r.x.stall_active); }   // flag kept, as in the manager
  { Rig r; r.x.running = true; r.x.stall_active = true; r.x.fault_stop = true; r.cmd(CmdType::Stop);
    CHECK(!r.x.stall_active && !r.x.fault_stop); }   // the operator releases a kept fault text
  { Rig r; r.f.stop_err = EngErr::NotInitialized; r.cmd(CmdType::Stop);
    eq("Stop refused", r.f.log, "stop;u.err(Apply: generator not initialized);" + Lg(LogId::StopRejected, "Apply: generator not initialized")); }
  { Rig r; r.cmdVal(CmdType::SetInvert, 1);   // ME7: the engine's mask is persisted, not the request
    eq("SetInvert", r.f.log, "inv(1);state(r=1000,run=0,inv=1);n.inv(1);u.inv(1);u.err();"); CHECK(r.x.settings.invert_mask == 1); }
  { Rig r; r.f.inv = 0x05; r.f.keep_inv = true; r.cmdVal(CmdType::SetInvert, 1);   // ME7/ME7b: engine keeps other channel bits
    eq("SetInvert persists and publishes the engine mask, not the request", r.f.log, "inv(1);state(r=1000,run=0,inv=1);n.inv(5);u.inv(1);u.err();");
    CHECK(r.x.settings.invert_mask == 5 && r.f.state.invert_mask == 5 && r.x.inverted); }
  { Rig r; r.f.inv = 0x05; r.f.keep_inv = true; r.cmdVal(CmdType::SetInvert, 0x40);   // ME7b: val is not the mask either
    eq("SetInvert nonzero val: engine mask wins", r.f.log, "inv(1);state(r=1000,run=0,inv=1);n.inv(5);u.inv(1);u.err();");
    CHECK(r.x.settings.invert_mask == 5); }
  { Rig r; r.cmdVal(CmdType::SelectBuiltin, 99);
    eq("SelectBuiltin out of range", r.f.log, "u.err(Bad builtin index);"); }
  { Rig r; r.cmdVal(CmdType::SelectBuiltin, 1);   // ME1/ME13: commits before notifications
    eq("SelectBuiltin ok", r.f.log, "apply(6,1000);table(6);state(r=1000,run=0,inv=0);pub;u.ch(03,00);n.key(b1);u.err();u.pat(1);");
    CHECK(r.x.pattern_idx == 1 && !strcmp(r.x.settings.pattern_key, "b1") && r.x.active.table.slot_count == 6); }
  { Rig r; r.f.shape_next = {1, 0}; r.cmdVal(CmdType::SelectBuiltin, 1);
    eq("SelectBuiltin tells the UI when the saved shape changed", r.f.log, "apply(6,1000);table(6);state(r=1000,run=0,inv=0);pub;u.ch(03,00);u.saved;n.key(b1);u.err();u.pat(1);"); }
  { Rig r; r.f.apply_err = EngErr::TimerFail; r.f.apply_fail_count = 1; r.cmdVal(CmdType::SelectBuiltin, 1);
    eq("SelectBuiltin refused: stopped engine rolls back", r.f.log,
       "apply(6,1000);" + Lg(LogId::ApplyFailed, kTimer.c_str()) + "apply(4,1000);u.pat(0);u.err(" + kTimer + ");" + Lg(LogId::PatternApplyFailed, kTimer.c_str()));
    CHECK(r.x.pattern_idx == 0 && r.x.active.table.slot_count == 4); }
  { Rig r; r.f.running = true; r.x.running = true; r.f.apply_err = EngErr::NoTable; r.cmdVal(CmdType::SelectBuiltin, 1);   // ME8
    eq("SelectBuiltin refused before commit: no rollback", r.f.log,
       "apply(6,1000);" + Lg(LogId::ApplyFailed, "Apply: no active pattern table") + "u.pat(0);u.err(Apply: no active pattern table);" + Lg(LogId::PatternApplyFailed, "Apply: no active pattern table")); }
  { Rig r; r.f.running = true; r.x.running = true; r.f.apply_err = EngErr::TimerFail; r.cmdVal(CmdType::SelectBuiltin, 1);   // fail-stop latch
    eq("SelectBuiltin refused: engine fail-stops", r.f.log,
       "apply(6,1000);" + Lg(LogId::ApplyFailed, kTimer.c_str()) + "state(r=1000,run=0,inv=0);u.run(0);" + Lg(LogId::OutputStopped) +
       "apply(4,1000);" + Lg(LogId::ApplyFailed, kTimer.c_str()) + "u.pat(0);u.err(" + kTimer + ");" + Lg(LogId::PatternApplyFailed, kTimer.c_str()));
    CHECK(r.x.fault_stop && !r.x.running); }
  { Rig r; Command c{}; c.type = CmdType::SelectNamed; c.u.key = "zzz"; r.run(c, nullptr);
    eq("SelectNamed unknown", r.f.log, "u.err(Unknown pattern key);"); }
  { Rig r; Command c{}; c.type = CmdType::SelectNamed; c.u.key = nullptr; r.run(c, nullptr);
    eq("SelectNamed null", r.f.log, ""); }
  { Rig r; Command c{}; c.type = CmdType::SelectNamed; c.u.key = "b1"; r.run(c, nullptr);
    eq("SelectNamed built-in (the row first, then the error text)", r.f.log, "apply(6,1000);table(6);state(r=1000,run=0,inv=0);pub;u.ch(03,00);n.key(b1);u.pat(1);u.err();"); }
  { Rig r; Command c{}; c.type = CmdType::SelectSaved; c.u.text = "zzz"; r.run(c, nullptr);   // ME4: freed on every path
    eq("SelectSaved unknown frees the text", r.f.log, "u.err(Unknown pattern key);o.free(zzz);"); }
  { Rig r; Command c{}; c.type = CmdType::SelectSaved; c.u.text = "b1"; r.run(c, nullptr);
    eq("SelectSaved ok frees the text", r.f.log, "apply(6,1000);table(6);state(r=1000,run=0,inv=0);pub;u.ch(03,00);n.key(b1);u.pat(1);u.err();o.free(b1);"); }
  { Rig r; Command c{}; c.type = CmdType::SelectSaved; c.u.text = nullptr; r.run(c, nullptr);
    eq("SelectSaved null text", r.f.log, "o.free(null);"); }
  { Rig r; Command c{}; c.type = CmdType::LoadDsl; c.u.text = "src"; r.run(c, nullptr);   // ME1: publish before the old table is freed
    eq("LoadDsl ok", r.f.log, "d.compile;apply(5,1000);d.adopt;table(5);state(r=1000,run=0,inv=0);pub;d.drop;u.saved;u.err();o.free(src);");
    CHECK(r.x.has_active && !strcmp(r.x.active.key, "scratch_dsl")); }
  { Rig r; r.f.adopt_null = true; Command c{}; c.type = CmdType::LoadDsl; c.u.text = "src"; r.run(c, nullptr);   // ME16
    eq("LoadDsl, registry full: no active pattern, the remaining steps run", r.f.log,
       "d.compile;apply(5,1000);d.adopt;table(0);state(r=1000,run=0,inv=0);pub;d.drop;u.saved;u.err();o.free(src);");
    CHECK(!r.x.has_active && r.x.active.table.slots == nullptr && r.x.active.table.slot_count == 0);
    CHECK(r.f.last_ti.valid == 0 && r.f.last_ti.slot_count == 0 && r.f.last_ti.degrees == 0 && r.f.last_ti.channel_mask == 0 && r.f.last_tab == nullptr);
    CHECK(r.f.state.has_pattern == 0 && r.f.state.pattern_key[0] == '\0' && r.f.state.pattern_degrees == 0 && r.f.state.channel_mask == 0x01); }
  { Rig r; r.f.apply_err = EngErr::TimerFail; Command c{}; c.type = CmdType::LoadDsl; c.u.text = "src"; r.run(c, nullptr);
    eq("LoadDsl refused by the engine", r.f.log, "d.compile;apply(5,1000);" + Lg(LogId::ApplyFailed, kTimer.c_str()) + "d.discard;o.free(src);");
    CHECK(r.x.active.table.slot_count == 4); }
  { Rig r; r.f.compile_ok = false; Command c{}; c.type = CmdType::LoadDsl; c.u.text = "bad"; r.run(c, nullptr);
    eq("LoadDsl does not compile: fallback text before the free", r.f.log, "d.compile;d.lastErr;u.err(DSL compile error);o.free(bad);"); }
  { Rig r; Command c{}; c.type = CmdType::LoadDsl; c.u.text = nullptr; r.run(c, nullptr);
    eq("LoadDsl null text", r.f.log, ""); }
  { Rig r; Command c{}; c.type = CmdType::SetSweep; c.u.sweep = {800, 4000, 2, 5000}; r.run(c, nullptr);
    eq("SetSweep", r.f.log, "w.set(800,4000,2,5000);state(r=1000,run=0,inv=0);n.sweep(800,4000,2,5000);u.err();");
    CHECK(r.x.settings.sweep_mode == 2 && r.x.settings.sweep_interval_us == 5000); }
  { Rig r; r.cmdVal(CmdType::CaptureStart, 0);   // ME10
    eq("CaptureStart 0 revolutions = 2", r.f.log, "c.start(2);u.err();"); }
  { Rig r; r.f.cap_start_ok = false; r.cmdVal(CmdType::CaptureStart, 5);
    eq("CaptureStart refused", r.f.log, "c.start(5);u.err(Capture start failed);"); }
  { Rig r; r.cmd(CmdType::CaptureStop);
    eq("CaptureStop ok", r.f.log, "c.stop;pub;u.saved;u.err();"); }
  { Rig r; r.f.cap_stop_ok = false; r.cmd(CmdType::CaptureStop);
    eq("CaptureStop without data, list unchanged", r.f.log, "c.stop;pub;u.err(No capture data);"); }
  { Rig r; r.f.cap_stop_ok = false; r.f.shape_next = {1, 0}; r.cmd(CmdType::CaptureStop);
    eq("CaptureStop without data, list changed", r.f.log, "c.stop;pub;u.saved;u.err(No capture data);"); }
  { Rig r; Command c{}; c.type = CmdType::SaveUser; c.u.save = {"nm", "dsl"}; r.run(c, nullptr);
    eq("SaveUser ok", r.f.log, "d.save(nm|dsl);u.err();o.free(nm);o.free(dsl);"); }
  { Rig r; r.f.save_ok = false; Command c{}; c.type = CmdType::SaveUser; c.u.save = {"nm", "dsl"}; r.run(c, nullptr);
    eq("SaveUser refused", r.f.log, "d.save(nm|dsl);u.err(Save failed);o.free(nm);o.free(dsl);"); }
  { Rig r; Command c{}; c.type = CmdType::SaveUser; c.u.save = {"nm", ""}; r.run(c, nullptr);
    eq("SaveUser alias of the active pattern", r.f.log, "d.save(nm|// saved alias of b0\n);o.free(nm);o.free();"); }
  { Rig r; Command c{}; c.type = CmdType::SaveUser; c.u.save = {nullptr, "dsl"}; r.run(c, nullptr);
    eq("SaveUser without a name frees the source", r.f.log, "o.free(dsl);"); }
  { Rig r; r.cmd(CmdType::DebugStall);
    eq("DebugStall done", r.f.log, "freeze;" + Lg(LogId::StallTestDone)); }
  { Rig r; r.f.freeze_ok = false; r.cmd(CmdType::DebugStall);
    eq("DebugStall not done", r.f.log, "freeze;" + Lg(LogId::StallTestNotDone)); }
  { Rig r; CallResult res{CallStatus::Undelivered, reinterpret_cast<const char*>(1)}; Command c{}; c.type = CmdType::SaveSettings; r.run(c, &res);   // ME11
    eq("SaveSettings", r.f.log, "n.save;"); CHECK(res.status == CallStatus::Ok && res.text == nullptr); }
  { Rig r; CallResult res{CallStatus::Undelivered, reinterpret_cast<const char*>(1)}; Command c{}; c.type = CmdType::SaveSettings; r.run(c, nullptr);
    eq("SaveSettings, queued", r.f.log, "n.save;"); (void)res; }
  { Rig r; char buf[8]; CallResult res{CallStatus::Undelivered, reinterpret_cast<const char*>(1)}; Command c{}; c.type = CmdType::ReadUserDsl; c.u.read = {"rd", buf, 8}; r.run(c, &res);
    eq("ReadUserDsl found", r.f.log, "d.load(rd);"); CHECK(res.status == CallStatus::Ok && res.text == nullptr); }
  { Rig r; CallResult res{CallStatus::Undelivered, reinterpret_cast<const char*>(1)}; Command c{}; c.type = CmdType::ReadUserDsl; c.u.read = {"rd", nullptr, 8}; r.run(c, &res);
    eq("ReadUserDsl without a buffer", r.f.log, ""); CHECK(res.status == CallStatus::NotFound && res.text == nullptr); }
  { Rig r; r.f.rm_ok = false; CallResult res{CallStatus::Undelivered, reinterpret_cast<const char*>(1)}; Command c{}; c.type = CmdType::DeleteUser; c.u.name = "del"; r.run(c, &res);
    eq("DeleteUser missing", r.f.log, "d.rm(del);"); CHECK(res.status == CallStatus::NotFound && res.text == nullptr); }

  // ---- ticks -------------------------------------------------------------------------------
  { Rig r; r.tick();
    eq("tick, no poll, no loopback text", r.f.log, "poll;n.tick;c.loop(1000);"); }
  { Rig r; r.f.loop_text = "diag"; r.tick();
    eq("tick forwards the loopback text", r.f.log, "poll;n.tick;c.loop(1000);o.loopback(diag);"); }
  { Rig r; r.f.loop_text = ""; r.tick();   // ME17: non-null empty text means nothing to report
    eq("tick, empty loopback text reports nothing", r.f.log, "poll;n.tick;c.loop(1000);"); }
  { Rig r; r.x.running = true; r.f.poll_ret = true; r.f.poll_h.event = HealthEvent::Stalled; r.f.poll_h.running = true;
    r.f.poll_h.stall_count = 1; r.f.poll_h.recover_tried = true; r.f.poll_h.recover_ok = true; r.tick();
    eq("Stalled event", r.f.log, "poll;" + Lg(LogId::Stall, "rearm:ok", 0) + "u.err(" + kStall + ");state(r=1000,run=1,inv=0);n.tick;c.loop(1000);");
    CHECK(r.x.stall_active && r.x.stall_count == 1); }
  { Rig r; r.x.running = true; r.f.poll_ret = true; r.f.poll_h.event = HealthEvent::Cleared; r.f.poll_h.running = false;   // ME5
    r.tick();
    eq("Cleared by a fault stop keeps the stall text", r.f.log,
       "poll;" + Lg(LogId::StallEnd, "fault") + "state(r=1000,run=0,inv=0);u.run(0);" + Lg(LogId::OutputStopped) + "n.tick;c.loop(1000);");
    CHECK(r.x.fault_stop && !r.x.running); }
  { Rig r; r.x.stall_active = true; r.f.poll_ret = true; r.f.poll_h.event = HealthEvent::Resumed; r.f.poll_h.running = false; r.tick();
    eq("Resumed clears the stall text", r.f.log, "poll;" + Lg(LogId::StallEnd, "edges") + "u.err();n.tick;c.loop(1000);"); CHECK(!r.x.stall_active); }
  { Rig r; r.f.running = true; r.x.settings.sweep_mode = 0; r.cmd(CmdType::Status); CHECK(r.f.log == "");
    r.f.poll_ret = true; r.f.poll_h.running = true; r.f.poll_h.rpm = 1500; r.tick();
    CHECK(r.f.stat_lines == 1);
    CHECK(r.f.last_id == LogId::Stat && r.f.last.flag == true && r.f.last.u0 == 1000 && !strcmp(r.f.last.text, "b0") &&
          r.f.last.u1 == 0 && r.f.last.u2 == 0 && r.f.last.i0 == 3 && r.f.last.i1 == -1 && r.f.last.u3 == 3456 &&
          r.f.last.health && r.f.last.health->rpm == 1500);   // ML3: nvs and from
    r.tick(); CHECK(r.f.stat_lines == 1); }   // printed once
  { Rig r; r.f.poll_ret = true; r.f.poll_h.rpm_rejects = 1; r.f.now_ms = 5000; r.tick();   // ME6: first report at once
    CHECK(r.f.rpm_limit_lines == 1);
    r.f.poll_h.rpm_rejects = 2; r.f.now_ms = 5999; r.tick(); CHECK(r.f.rpm_limit_lines == 1);
    r.f.now_ms = 6000; r.tick(); CHECK(r.f.rpm_limit_lines == 2); }

  // ---- ISRCOST ---------------------------------------------------------------------------------
  { Rig r; r.cmd(CmdType::DebugIsrCost);
    eq("ISRCOST needs a running output", r.f.log, Lg(LogId::IsrCostNeedsRunning)); }
  { Rig r; r.f.running = true; r.x.settings.sweep_mode = 1; r.cmd(CmdType::DebugIsrCost);
    eq("ISRCOST with the sweep on", r.f.log, Lg(LogId::IsrCostNeedsRunning)); }
  { Rig r; r.f.running = true; r.x.health.stalled = true; r.cmd(CmdType::DebugIsrCost);
    eq("ISRCOST while stalled", r.f.log, Lg(LogId::IsrCostStalled)); }
  { Rig r; r.f.running = true; r.f.busy[0] = 900; r.cmd(CmdType::DebugIsrCost);
    eq("ISRCOST without an alarm", r.f.log, "busy;" + Lg(LogId::IsrCostNoAlarm)); }
  { Rig r; r.f.running = true; r.f.progress = true; r.f.busy[0] = 900; r.f.busy[1] = 1000; r.x.health.period_ticks = 1000;   // ME14
    r.cmd(CmdType::DebugIsrCost);
    eq("ISRCOST normal", r.f.log, "busy;stop;busy;start;" + Lg(LogId::IsrCost, "", 900));
    CHECK(r.f.last.q0 == 1000 && r.f.last.u0 == 900 && r.f.last.u1 == 1000 && r.f.last.q1 == 2500 && r.f.last.u2 == 10); }

  // ---- boot ----------------------------------------------------------------------------------
  { Rig r; execInit(&r.x);   // Load: the manager's first publishState() (plan 16 §20.4)
    Settings s{}; snprintf(s.pattern_key, sizeof s.pattern_key, "kept"); s.rpm = 2500; s.invert_mask = 5; s.sweep_low_rpm = 600;
    s.sweep_high_rpm = 4000; s.sweep_mode = 1; s.sweep_interval_us = 7; r.f.log.clear();
    execLoad(&r.x, r.p, s);   // ME15
    eq("Load: one commit, nothing else", r.f.log, "state(r=2500,run=0,inv=0);");
    CHECK(r.f.state.base_rpm == 2500 && r.f.state.running == 0 && r.f.state.inverted == 0 && r.f.state.has_pattern == 0);
    CHECK(r.f.state.invert_mask == 5 && r.f.state.sweep_low_rpm == 600 && r.f.state.sweep_high_rpm == 4000 &&
          r.f.state.sweep_mode == 1 && r.f.state.sweep_interval_us == 7 && r.f.state.stall_count == 0 && r.f.state.pattern_key[0] == '\0');
    CHECK(!strcmp(r.x.settings.pattern_key, "kept") && r.x.settings.rpm == 2500 && r.x.settings.invert_mask == 5 &&
          r.x.settings.sweep_low_rpm == 600 && r.x.settings.sweep_high_rpm == 4000 && r.x.settings.sweep_mode == 1 &&
          r.x.settings.sweep_interval_us == 7);
    CHECK(r.x.cfg_rpm == 1000 && !r.x.running && !r.x.inverted && !r.x.has_active && r.x.pattern_idx == 0 &&
          r.x.saved_shape.count == 0 && r.x.saved_shape.active == -1 && r.x.stall_count == 0); }

  const std::string bootOk = "apply(4,1000);table(4);state(r=1000,run=0,inv=0);pub;w.set(500,5000,0,1000);inv(0);start;state(r=1000,run=1,inv=0);";
  { Rig r; Settings s{}; s.rpm = 1000; s.sweep_low_rpm = 500; s.sweep_high_rpm = 5000; s.sweep_interval_us = 1000;
    r.x.has_active = false; r.f.log.clear(); execBoot(&r.x, r.p, s);
    eq("boot, key absent", r.f.log, bootOk); CHECK(!strcmp(r.x.settings.pattern_key, "b0") && r.x.has_active && r.x.running); }
  { Rig r; Settings s{}; snprintf(s.pattern_key, sizeof s.pattern_key, "nope"); s.rpm = 1000; s.sweep_low_rpm = 500; s.sweep_high_rpm = 5000; s.sweep_interval_us = 1000;
    r.x.has_active = false; r.f.log.clear(); execBoot(&r.x, r.p, s);   // ME12
    eq("boot, unknown key falls back to built-in 0", r.f.log, bootOk); CHECK(!strcmp(r.x.settings.pattern_key, "b0")); }
  { Rig r; Settings s{}; snprintf(s.pattern_key, sizeof s.pattern_key, "scratch_dsl"); s.rpm = 1000; s.sweep_low_rpm = 500; s.sweep_high_rpm = 5000; s.sweep_interval_us = 1000;
    r.x.has_active = false; r.f.log.clear(); execBoot(&r.x, r.p, s);   // A8: the scratch table is not registered at boot
    eq("boot, key scratch_dsl falls back to built-in 0", r.f.log, bootOk); CHECK(!strcmp(r.x.settings.pattern_key, "b0")); }
  { Rig r; Settings s{}; snprintf(s.pattern_key, sizeof s.pattern_key, "b1"); s.rpm = 2000; s.invert_mask = 5; s.sweep_low_rpm = 600; s.sweep_high_rpm = 4000; s.sweep_mode = 1; s.sweep_interval_us = 7;
    r.x.has_active = false; r.f.log.clear(); execBoot(&r.x, r.p, s);
    eq("boot, stored key, sweep and invert mask", r.f.log, "apply(6,2000);table(6);state(r=2000,run=0,inv=0);pub;w.set(600,4000,1,7);inv(5);start;state(r=2000,run=1,inv=1);");
    CHECK(r.x.pattern_idx == 1 && r.x.cfg_rpm == 2000 && r.x.inverted); }
  { Rig r; r.f.apply_err = EngErr::TimerFail; Settings s{}; s.rpm = 1000; s.sweep_low_rpm = 500; s.sweep_high_rpm = 5000; s.sweep_interval_us = 1000;
    r.x.has_active = false; r.f.log.clear(); execBoot(&r.x, r.p, s);
    eq("boot, apply refused", r.f.log, "apply(4,1000);" + Lg(LogId::ApplyFailed, kTimer.c_str()) + "pub;u.err(Restore pattern failed);w.set(500,5000,0,1000);inv(0);start;state(r=1000,run=1,inv=0);");
    CHECK(!r.x.has_active); }
  { Rig r; r.f.start_err = EngErr::GpioFail; Settings s{}; s.rpm = 1000; s.sweep_low_rpm = 500; s.sweep_high_rpm = 5000; s.sweep_interval_us = 1000;
    r.x.has_active = false; r.f.log.clear(); execBoot(&r.x, r.p, s);
    eq("boot, start refused", r.f.log, "apply(4,1000);table(4);state(r=1000,run=0,inv=0);pub;w.set(500,5000,0,1000);inv(0);start;" +
       Lg(LogId::BootStartFailed, "Apply: GPIO invalid/reserved") + "state(r=1000,run=0,inv=0);"); }

  // ---- U16: the compiler's text reaches the UI before the source is freed ---------------------------
  { Rig r; r.f.compile_ok = false; r.f.compile_err = "line 2: unknown word"; Command c{}; c.type = CmdType::LoadDsl; c.u.text = "bad"; r.run(c, nullptr);
    eq("U16 LoadDsl compile error: the hook's text", r.f.log, "d.compile;d.lastErr;u.err(line 2: unknown word);o.free(bad);"); }
  { Rig r; r.f.compile_ok = false; r.p.dsl.lastError = nullptr; Command c{}; c.type = CmdType::LoadDsl; c.u.text = "bad"; r.run(c, nullptr);
    eq("U16 LoadDsl compile error: no lastError member", r.f.log, "d.compile;u.err(DSL compile error);o.free(bad);"); }
  { Rig r; r.f.compile_ok = false; r.f.compile_err = "line 2: x"; Command c{}; c.type = CmdType::LoadDsl; c.u.text = nullptr; r.run(c, nullptr);
    eq("U16 LoadDsl null text still does nothing", r.f.log, ""); }

  // ---- LoadStored (plan 17 §5.4) ---------------------------------------------------------------------
  const std::string okBody = "d.compile;apply(5,1000);d.adopt;table(5);state(r=1000,run=0,inv=0);pub;d.drop;u.saved;u.err();";
  { Rig r; Command c{}; c.type = CmdType::LoadStored; c.u.text = nullptr; r.run(c, nullptr);
    eq("LoadStored null name", r.f.log, ""); }
  { Rig r; Command c{}; c.type = CmdType::LoadStored; c.u.text = "my"; r.run(c, nullptr);
    eq("LoadStored ok", r.f.log, "o.alloc(2048);d.load(my);" + okBody + "o.free(SRC);d.mark(my);o.free(my);"); }
  { Rig r; r.p.dsl.markStored = nullptr; Command c{}; c.type = CmdType::LoadStored; c.u.text = "my"; r.run(c, nullptr);
    eq("LoadStored ok, no markStored member", r.f.log, "o.alloc(2048);d.load(my);" + okBody + "o.free(SRC);o.free(my);"); }
  { Rig r; r.p.owner.textAlloc = nullptr; Command c{}; c.type = CmdType::LoadStored; c.u.text = "my"; r.run(c, nullptr);
    eq("LoadStored, no textAlloc member", r.f.log, "u.err(Out of memory);o.free(my);"); }
  { Rig r; r.f.alloc_fail = true; Command c{}; c.type = CmdType::LoadStored; c.u.text = "my"; r.run(c, nullptr);
    eq("LoadStored, textAlloc returns nullptr", r.f.log, "o.alloc(2048);u.err(Out of memory);o.free(my);"); }
  { Rig r; r.f.load_ok = false; Command c{}; c.type = CmdType::LoadStored; c.u.text = "my"; r.run(c, nullptr);
    eq("LoadStored, no such file", r.f.log, "o.alloc(2048);d.load(my);u.err(No such pattern);o.free();o.free(my);"); }
  { Rig r; r.f.compile_ok = false; r.f.compile_err = "line 1: bad"; Command c{}; c.type = CmdType::LoadStored; c.u.text = "my"; r.run(c, nullptr);
    eq("LoadStored, compile error shown once, no mark", r.f.log, "o.alloc(2048);d.load(my);d.compile;d.lastErr;u.err(line 1: bad);o.free(SRC);o.free(my);"); }
  { Rig r; r.f.compile_ok = false; r.p.dsl.lastError = nullptr; Command c{}; c.type = CmdType::LoadStored; c.u.text = "my"; r.run(c, nullptr);
    eq("LoadStored, compile error, no lastError member", r.f.log, "o.alloc(2048);d.load(my);d.compile;u.err(DSL compile error);o.free(SRC);o.free(my);"); }
  { Rig r; r.f.apply_err = EngErr::TimerFail; Command c{}; c.type = CmdType::LoadStored; c.u.text = "my"; r.run(c, nullptr);
    eq("LoadStored refused by the engine: its text, no mark", r.f.log,
       "o.alloc(2048);d.load(my);d.compile;apply(5,1000);" + Lg(LogId::ApplyFailed, kTimer.c_str()) + "d.discard;o.free(SRC);u.err(" + kTimer + ");o.free(my);"); }
  { Rig r; r.f.adopt_null = true; Command c{}; c.type = CmdType::LoadStored; c.u.text = "my"; r.run(c, nullptr);
    eq("LoadStored, registry full: not adopted, no mark", r.f.log,
       "o.alloc(2048);d.load(my);d.compile;apply(5,1000);d.adopt;table(0);state(r=1000,run=0,inv=0);pub;d.drop;u.saved;u.err();o.free(SRC);o.free(my);");
    CHECK(!r.x.has_active); }
  { Rig r; r.f.stored_src = std::string(10, 'z'); Command c{}; c.type = CmdType::LoadStored; c.u.text = "my"; r.run(c, nullptr);
    CHECK(strlen(r.f.abuf) == 10); CHECK(kDslSourceCap == 2048); }


  // ---- cycle 20: profile calls and network commands (plan 20 §6.1 rules 4-5) ----
  { Rig r; ProfileCall pc{}; Command c{}; c.type = CmdType::ProfilePut; c.u.prof = &pc; CallResult res{CallStatus::Ok, nullptr};
    r.run(c, &res);   // no ProfileOps: Unsupported, nothing else is called
    eq("ProfilePut without ProfileOps", r.f.log, "");
    CHECK(res.status == CallStatus::Unsupported && pc.err == ProfErr::Unsupported && res.text == nullptr); }
  { const CmdType all[5] = {CmdType::ProfilePut, CmdType::ProfileGet, CmdType::ProfileDelete, CmdType::ProfileApply, CmdType::PhaseSet};
    for (CmdType t : all) { Rig r; ProfileCall pc{}; Command c{}; c.type = t; c.u.prof = &pc; CallResult res{CallStatus::Ok, nullptr};
      r.run(c, &res); CHECK(res.status == CallStatus::Unsupported && pc.err == ProfErr::Unsupported); } }
  { Rig r; ProfileCall pc{}; Command c{}; c.type = CmdType::ProfileGet; c.u.prof = &pc;
    r.run(c, nullptr); CHECK(pc.err == ProfErr::Unsupported); }   // a null result pointer is allowed
  { struct Seen { CmdType t; ProfileCall* c; int n; } seen{CmdType::SetRpm, nullptr, 0};
    Rig r; r.p.profile = ProfileOps{&seen, [](void* ctx, CmdType t, ProfileCall* call) {
      Seen* s = static_cast<Seen*>(ctx); s->t = t; s->c = call; ++s->n; call->err = ProfErr::NotFound; call->crc = 77; }};
    ProfileCall pc{}; Command c{}; c.type = CmdType::ProfileApply; c.u.prof = &pc; CallResult res{CallStatus::Undelivered, nullptr};
    r.run(c, &res);   // with ProfileOps: forwarded once, the call carries the answer, the status is Ok
    eq("ProfileApply forwarded", r.f.log, "");
    CHECK(seen.n == 1 && seen.t == CmdType::ProfileApply && seen.c == &pc);
    CHECK(res.status == CallStatus::Ok && pc.err == ProfErr::NotFound && pc.crc == 77); }
  { struct Seen { int n; } seen{0};
    Rig r; r.p.profile = ProfileOps{&seen, [](void* ctx, CmdType, ProfileCall*) { ++static_cast<Seen*>(ctx)->n; }};
    Command c{}; c.type = CmdType::PhaseSet; c.u.prof = nullptr; CallResult res{CallStatus::Ok, nullptr};
    r.run(c, &res);   // a null call pointer is never forwarded
    CHECK(seen.n == 0 && res.status == CallStatus::Undelivered); }
  { Rig r; Command c{}; c.type = CmdType::NetForget; r.run(c, nullptr);   // no NetOps, no OwnerOps members: Unsupported or Busy, no port call
    eq("NetForget without NetOps", r.f.log, "");
    CHECK(r.x.net.link.busy == 0 && r.x.net.link.last_err == NetErr::Unsupported); }
  { Rig r; Command c{}; c.type = CmdType::LinkReport; r.run(c, nullptr); r.tick();
    CHECK(r.f.log.find("o.") == std::string::npos); }   // null take/publish members: no call, no crash

  // ---- gate G1b: the table player (plan 20 section 20.3.6, A-FW2) ----
  static const uint8_t kPlay[8] = {1, 1, 0, 0, 3, 3, 2, 0};
  static const uint8_t kPlay2[6] = {1, 0, 1, 0, 1, 0};
  { Rig r; const PlayTable t{"prof_a", kPlay, 8, 720, 0x03};
    CHECK(!execProfileActive(&r.x));
    const EngErr e = r.play(t);
    CHECK(e == EngErr::Ok);
    // the engine's one apply path, then the table record, the state and the saved list, then the UI
    eq("execPlayTable ok", r.f.log, "apply(8,1000);table(8);state(r=1000,run=0,inv=0);pub;u.ch(03,00);u.err();");
    CHECK(r.f.applied_slots == kPlay);                        // A-FW2: the caller's own table reached the engine
    CHECK(r.f.last_tab == kPlay && r.f.last_ti.degrees == 720 && r.f.last_ti.channel_mask == 0x03 && r.f.last_ti.slot_count == 8);
    CHECK(strcmp(r.f.state.pattern_key, "prof_a") == 0 && r.f.state.has_pattern == 1);   // shown and reported ...
    CHECK(r.f.log.find("n.key") == std::string::npos);        // ... never written as the boot pattern
    CHECK(strcmp(r.x.settings.pattern_key, "b0") == 0);
    CHECK(execProfileActive(&r.x));
    // another pattern replaces it: no longer a profile
    Command c{}; c.type = CmdType::SelectNamed; c.u.key = "b1"; r.run(c, nullptr);
    CHECK(!execProfileActive(&r.x));
    CHECK(strcmp(r.x.settings.pattern_key, "b1") == 0); }
  { Rig r; r.f.running = true;                                // runs at the present RPM, running engine untouched
    r.x.cfg_rpm = 3300;
    const PlayTable t{"prof_a", kPlay, 8, 720, 0x03};
    CHECK(r.play(t) == EngErr::Ok);
    CHECK(r.f.log.find("apply(8,3300);") == 0); }
  { Rig r; const PlayTable t{"prof_a", kPlay, 8, 720, 0x03};   // an engine refusal: returned, the old pattern stays
    r.f.apply_err = EngErr::PeriodTooShort; r.f.apply_fail_count = 1;   // only the first apply fails; the rollback succeeds
    const EngErr e = r.play(t);
    CHECK(e == EngErr::PeriodTooShort);
    CHECK(!execProfileActive(&r.x));
    CHECK(r.x.has_active && strcmp(r.x.active.key, "b0") == 0);
    CHECK(r.f.log.find("table(8)") == std::string::npos && r.f.log.find("n.key") == std::string::npos); }
  { Rig r; const PlayTable a{"prof_a", kPlay, 8, 720, 0x03}, b{"prof_b", kPlay2, 6, 360, 0x01};
    CHECK(r.play(a) == EngErr::Ok);
    r.f.apply_err = EngErr::PeriodTooShort; r.f.apply_fail_count = 1;
    CHECK(r.play(b) == EngErr::PeriodTooShort);               // the earlier PlayTable stays the active pattern
    CHECK(execProfileActive(&r.x) && strcmp(r.x.active.key, "prof_a") == 0);
    CHECK(r.f.applied_slots == kPlay);                        // the rollback re-applied the first caller table
    r.f.apply_err = EngErr::Ok;
    CHECK(r.play(b) == EngErr::Ok && r.f.applied_slots == kPlay2 && strcmp(r.x.active.key, "prof_b") == 0); }
  { Rig r; CHECK(!execProfileActive(&r.x)); r.x.has_active = false; CHECK(!execProfileActive(&r.x)); }

  printf("checks=%d fail=%d\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
