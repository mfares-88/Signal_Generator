// test/reference/frozen16/world16.cpp - the scripted world (see world16.h).
#include "world16.h"

#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "PatternLibrary.h"

namespace w16 {
namespace {

Scenario    g_sc;
size_t      g_idx = 0;
const Step* g_cur = nullptr;
Rng         g_rng{1};
uint32_t    g_now = 0;
std::string g_trace;
int         g_alloc = 0, g_free = 0;
int         g_fd = -1;
app::CallResult g_result;
char        g_dst[512];

struct Eng {
  bool running = false;
  uint8_t invert = 0;
  uint32_t rpm = 0, hash = 0, rejects = 0, stalls = 0;
  uint16_t slots = 0, degrees = 0;
  bool frozen = false, stalled = false;
} g_eng;

alignas(8) uint8_t g_arena[1 << 16];
size_t g_arena_used = 0;

bool fault() { return g_rng.below(1000) < g_sc.fault_per_mille; }

const char* kDsl[] = {
    "1,C,S,1/2,2",
    "1,C,M,1/2,60,58t,2m : 2,c,S,1/2,1",
    "1,C,M,1/2,36,35t,1m",
    "1,C,S,1/2,4 : 2,c,S,1/2,1",
    "not a pattern",
    "",
    "1,C,M,1/2,60,61t",
};
constexpr size_t kDslN = sizeof(kDsl) / sizeof(kDsl[0]);

}  // namespace

uint32_t Rng::next() {
  s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
  return (uint32_t)((s * 0x2545F4914F6CDD1Dull) >> 32);
}

uint32_t fnv(const uint8_t* p, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 16777619u; }
  return h;
}

std::string& trace() { return g_trace; }

void tr(const char* fmt, ...) {
  char b[1024];
  va_list ap;
  va_start(ap, fmt);
  const int n = vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  g_trace.append(b, n < 0 ? 0 : (size_t)(n < (int)sizeof b ? n : (int)sizeof b - 1));
  g_trace.push_back('\n');
}

void serialWrite(const char* bytes, size_t n) {
  std::string e;
  for (size_t i = 0; i < n; ++i) {
    const unsigned char c = (unsigned char)bytes[i];
    if (c == '\n') e += "\\n";
    else if (c == '\r') e += "\\r";
    else if (c < 32 || c > 126) { char t[8]; snprintf(t, sizeof t, "\\x%02x", c); e += t; }
    else e.push_back((char)c);
  }
  tr("SER %s", e.c_str());
}

// ---- scenario -------------------------------------------------------------------------------

Scenario makeScenario(uint64_t seed, int nsteps) {
  Scenario sc;
  sc.seed = seed;
  Rng r{seed * 0x9E3779B97F4A7C15ull + 12345};
  for (int i = 0; i < 4; ++i) r.next();
  sc.boot_key_kind = (uint8_t)r.below(4);
  sc.boot_key_idx = (uint8_t)r.below(70);
  static const uint32_t rpms[] = {1000, 100, 6000, 3000, 0, 7000, 800};
  sc.boot_rpm = rpms[r.below(7)];
  sc.boot_invert = (uint8_t)(r.below(3) == 0 ? r.below(256) : r.below(2));
  sc.boot_low = (uint16_t)(100 + r.below(2000));
  sc.boot_high = (uint16_t)(sc.boot_low + r.below(4000));
  sc.boot_mode = (uint8_t)r.below(4);
  sc.boot_interval = r.below(3) ? 1000 : r.below(100000);
  sc.clock_start_us = r.below(5) == 0 ? 0xFFFFFFFFu - r.below(3000000) : r.next();
  sc.schema = (int)r.below(5) - 1;
  sc.from = (int)r.below(4) - 1;
  sc.stack = 1000 + r.below(7000);
  static const uint32_t faults[] = {0, 0, 0, 20, 100, 400};
  sc.fault_per_mille = faults[r.below(6)];
  sc.no_alarm = r.below(6) == 0;
  sc.engine_starts_running = r.below(8) == 0;

  static const uint8_t kinds[] = {
      0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 4, 5, 5, 5, 5, 6, 6, 6, 7, 7, 8, 8, 9, 9, 9, 10, 10, 11,
      11, 12, 13, 13, 14, 14, 15, 16, 17, 17, 17};
  for (int i = 0; i < nsteps; ++i) {
    Step s;
    s.is_cmd = r.below(10) < 7;
    s.type = kinds[r.below(sizeof kinds)];
    static const int32_t vals[] = {0, 50, 99, 100, 101, 1000, 3000, 5001, 5999, 6000, 6001, 100000,
                                   -5, 1, 2};
    s.val = vals[r.below(15)];
    if (s.type == 1 || s.type == 2) s.val = 0;
    if (s.type == 3) s.val = (int32_t)r.below(3);
    if (s.type == 4) s.val = (int32_t)r.below(72);
    if (s.type == 8) s.val = (int32_t)r.below(4);
    s.pick = (uint16_t)r.below(1000);
    s.pick2 = (uint16_t)r.below(1000);
    s.low = (uint16_t)(r.below(7000));
    s.high = (uint16_t)(r.below(7000));
    s.mode = (uint8_t)r.below(4);
    s.interval = r.below(3) ? 1000 : r.below(200000);
    s.has_result = r.below(10) != 0;
    const uint32_t k = r.below(20);
    if (!s.is_cmd) s.advance_us = 100000 + r.below(60000);
    else if (k == 0) s.advance_us = 1000000 + r.below(2000000);
    else if (k == 1) s.advance_us = 400000 + r.below(300000);
    else s.advance_us = r.below(40000);
    s.hp_poll = r.below(10) < 7;
    const uint32_t e = r.below(100);
    s.hp_event = e < 80 ? 0 : e < 87 ? 1 : e < 91 ? 2 : e < 95 ? 3 : 4;
    s.hp_failstop = r.below(6) == 0;
    s.hp_tried = r.below(2) == 0;
    s.hp_ok = r.below(2) == 0;
    s.hp_moving = r.below(2) == 0;
    s.hp_rej = r.below(5) == 0 ? (uint8_t)(1 + r.below(3)) : 0;
    sc.steps.push_back(s);
  }
  return sc;
}

const char* bootKey() {
  static char b[64];
  b[0] = 0;
  switch (g_sc.boot_key_kind) {
    case 1: {
      const size_t n = PatternLibrary::builtinCount();
      const PatternRef* p = PatternLibrary::builtinByIndex(g_sc.boot_key_idx % n);
      snprintf(b, sizeof b, "%s", p && p->name_key ? p->name_key : "");
      break;
    }
    case 2: snprintf(b, sizeof b, "no_such_key"); break;
    case 3: snprintf(b, sizeof b, "scratch_dsl"); break;
    default: break;
  }
  return b;
}

// ---- run control ---------------------------------------------------------------------------

void begin(const Scenario& sc) {
  g_sc = sc;
  g_idx = 0;
  g_cur = nullptr;
  g_rng = Rng{sc.seed * 0xD1B54A32D192ED03ull + 7};
  for (int i = 0; i < 4; ++i) g_rng.next();
  g_now = sc.clock_start_us;
  g_trace.clear();
  g_alloc = g_free = 0;
  g_eng = Eng();
  g_eng.running = sc.engine_starts_running;
  g_arena_used = 0;
}

[[noreturn]] void finishChild() {
  tr("END alloc=%d free=%d", g_alloc, g_free);
  const char* p = g_trace.data();
  size_t left = g_trace.size();
  while (left > 0) {
    const ssize_t w = write(g_fd, p, left);
    if (w <= 0) break;
    p += w;
    left -= (size_t)w;
  }
  _exit(0);
}

std::string runForked(void (*body)(void*), void* arg, bool* ok, std::string* why) {
  int fds[2];
  if (pipe(fds) != 0) { *ok = false; if (why) *why = "pipe"; return ""; }
  const pid_t pid = fork();
  if (pid == 0) {
    close(fds[0]);
    g_fd = fds[1];
    alarm(60);   // a hang ends the child
    body(arg);
    finishChild();
  }
  close(fds[1]);
  std::string out;
  char buf[65536];
  for (;;) {
    const ssize_t n = read(fds[0], buf, sizeof buf);
    if (n <= 0) break;
    out.append(buf, (size_t)n);
  }
  close(fds[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  *ok = WIFEXITED(st) && WEXITSTATUS(st) == 0;
  if (!*ok && why) {
    char t[64];
    if (WIFSIGNALED(st)) snprintf(t, sizeof t, "signal %d", WTERMSIG(st));
    else snprintf(t, sizeof t, "exit %d", WEXITSTATUS(st));
    *why = t;
  }
  return out;
}

void stepBoundary() {
  tr("STEP %zu", g_idx);
  const size_t n = PatternLibrary::userCount();
  tr("REG n=%zu", n);
  for (size_t i = 0; i < n; ++i) {
    const PatternRef* r = PatternLibrary::userByIndex(i);
    if (!r) { tr("REG %zu null", i); continue; }
    tr("REG %zu key=%s n=%u deg=%u mask=%02x h=%08x", i, r->name_key ? r->name_key : "(null)",
       (unsigned)r->slot_count, (unsigned)r->degrees, (unsigned)r->channel_mask,
       r->table ? fnv(r->table, r->slot_count) : 0u);
  }
}

bool nextStep(app::Command* cmd, app::CallResult** result, bool* got) {
  if (g_idx >= g_sc.steps.size()) return false;
  const Step& s = g_sc.steps[g_idx++];
  g_cur = &s;
  g_now += s.advance_us;
  *got = s.is_cmd;
  *result = nullptr;
  if (!s.is_cmd) return true;
  *cmd = app::Command{};
  cmd->type = (app::CmdType)s.type;
  switch (cmd->type) {
    case app::CmdType::SetRpm:
    case app::CmdType::SetInvert:
    case app::CmdType::SelectBuiltin:
    case app::CmdType::CaptureStart:
      cmd->u.val = s.val;
      break;
    case app::CmdType::SelectNamed: {
      static const char* unknown = "no_such_key";
      const char* key = unknown;
      const size_t nu = PatternLibrary::userCount();
      if (s.pick % 3 == 0) {
        const PatternRef* p = PatternLibrary::builtinByIndex(s.pick2 % PatternLibrary::builtinCount());
        if (p) key = p->name_key;
      } else if (s.pick % 3 == 1 && nu > 0) {
        const PatternRef* p = PatternLibrary::userByIndex(s.pick2 % nu);
        if (p) key = p->name_key;
      }
      cmd->u.key = key;
      tr("CMD SelectNamed key=%s", key ? key : "(null)");
      break;
    }
    case app::CmdType::SelectSaved: {
      const char* key = "no_such_key";
      const size_t nu = PatternLibrary::userCount();
      bool null_key = false;
      if (s.pick % 7 == 0) null_key = true;
      else if (s.pick % 7 == 1) key = "scratch_dsl";
      else if (s.pick % 7 <= 3) {
        const PatternRef* p = PatternLibrary::builtinByIndex(s.pick2 % PatternLibrary::builtinCount());
        if (p) key = p->name_key;
      } else if (s.pick % 7 <= 5 && nu > 0) {
        const PatternRef* p = PatternLibrary::userByIndex(s.pick2 % nu);
        if (p) key = p->name_key;
      }
      if (null_key) { cmd->u.text = nullptr; break; }
      char* t = textAlloc(strlen(key) + 1);
      memcpy(t, key, strlen(key) + 1);
      cmd->u.text = t;
      break;
    }
    case app::CmdType::LoadDsl: {
      const char* src = kDsl[s.pick % kDslN];
      if (s.pick2 % 17 == 0) { cmd->u.text = nullptr; break; }
      char* t = textAlloc(strlen(src) + 1);
      memcpy(t, src, strlen(src) + 1);
      cmd->u.text = t;
      break;
    }
    case app::CmdType::SetSweep:
      cmd->u.sweep.low_rpm = s.low;
      cmd->u.sweep.high_rpm = s.high;
      cmd->u.sweep.mode = s.mode;
      cmd->u.sweep.interval_us = s.interval;
      break;
    case app::CmdType::SaveUser: {
      cmd->u.save.name = nullptr;
      cmd->u.save.src = nullptr;
      if (s.pick % 11 != 0) {
        char nm[24];
        snprintf(nm, sizeof nm, "user_%u", (unsigned)(s.pick2 % 5));
        char* t = textAlloc(strlen(nm) + 1);
        memcpy(t, nm, strlen(nm) + 1);
        cmd->u.save.name = t;
      }
      const uint16_t k = s.pick % 5;
      if (k == 0 || k == 1) {   // source present
        const char* src = kDsl[s.pick2 % kDslN];
        char* t = textAlloc(strlen(src) + 1);
        memcpy(t, src, strlen(src) + 1);
        cmd->u.save.src = t;
      }
      break;
    }
    case app::CmdType::ReadUserDsl:
      cmd->u.read.name = "rd_name";
      cmd->u.read.dst = (s.pick % 9 == 0) ? nullptr : g_dst;
      cmd->u.read.cap = (uint16_t)sizeof g_dst;
      break;
    case app::CmdType::DeleteUser:
      cmd->u.name = "del_name";
      break;
    default:
      break;
  }
  const bool sync = cmd->type == app::CmdType::ReadUserDsl || cmd->type == app::CmdType::DeleteUser ||
                    cmd->type == app::CmdType::SaveSettings;
  if (sync && s.has_result) {
    g_result.status = app::CallStatus::Undelivered;
    g_result.text = reinterpret_cast<const char*>(0x1);   // must be overwritten (nullptr expected)
    *result = &g_result;
  }
  tr("CMD type=%d", (int)s.type);
  return true;
}

// ---- clock ----------------------------------------------------------------------------------

uint32_t microsRead() { g_now += 13; return g_now; }
uint32_t millisRead() { return g_now / 1000u; }

// ---- engine ---------------------------------------------------------------------------------

int engApply(const uint8_t* slots, uint16_t n, uint16_t degrees, uint32_t rpm) {
  int code = 0;
  const bool f = fault();
  const uint32_t pick = g_rng.below(9);
  if (f) code = 1 + (int)pick;
  else if (rpm > 5000 && n >= 200) code = 8;
  if (code != 0) {
    if (code == 5 || code == 6) g_eng.running = false;   // timer or GPIO failure: fail-stop
    if (code == 8) ++g_eng.rejects;
    tr("E apply n=%u deg=%u h=%08x rpm=%u -> %d", (unsigned)n, (unsigned)degrees,
       slots ? fnv(slots, n) : 0u, (unsigned)rpm, code);
    return code;
  }
  g_eng.hash = slots ? fnv(slots, n) : 0u;
  g_eng.slots = n;
  g_eng.degrees = degrees;
  g_eng.rpm = rpm;
  tr("E apply n=%u deg=%u h=%08x rpm=%u -> 0", (unsigned)n, (unsigned)degrees, g_eng.hash,
     (unsigned)rpm);
  return 0;
}

int engSetRpm(uint32_t rpm) {
  int code = 0;
  const bool f = fault();
  const uint32_t pick = g_rng.below(9);
  if (f) code = 1 + (int)pick;
  else if (rpm > 5000 && g_eng.slots >= 64) code = 8;
  if (code == 8) ++g_eng.rejects;
  if (code == 0) g_eng.rpm = rpm;
  tr("E setRpm %u -> %d", (unsigned)rpm, code);
  return code;
}

int engStart() {
  int code = 0;
  const bool f = fault();
  const uint32_t pick = g_rng.below(9);
  if (f) code = 1 + (int)pick;
  if (code == 0) { g_eng.running = true; g_eng.frozen = false; }
  tr("E start -> %d", code);
  return code;
}

int engStop() {
  int code = 0;
  const bool f = fault();
  const uint32_t pick = g_rng.below(9);
  if (f) code = 1 + (int)pick;
  if (code == 0) g_eng.running = false;
  tr("E stop -> %d", code);
  return code;
}

void engSetInvert(uint8_t mask) {
  g_eng.invert = (uint8_t)(mask & 0x07u);
  tr("E invert %02x", (unsigned)mask);
}
uint8_t engInvert() { return g_eng.invert; }
bool engRunning() { return g_eng.running; }

bool engHealthPoll(uint32_t, HealthRaw* out) {
  const Step* s = g_cur;
  if (!s || !s->hp_poll) { tr("E poll 0"); return false; }
  if (s->hp_event == 1) { g_eng.stalled = true; ++g_eng.stalls; }
  else if (s->hp_event == 2) g_eng.stalled = true;
  else if (s->hp_event >= 3) g_eng.stalled = false;
  if (s->hp_failstop && s->hp_event != 0) g_eng.running = false;
  g_eng.rejects += s->hp_rej;
  out->event = s->hp_event;
  out->running = g_eng.running;
  out->stalled = g_eng.stalled;
  out->recover_tried = s->hp_tried;
  out->recover_ok = s->hp_ok;
  out->stall_count = g_eng.stalls;
  out->rpm_rejects = g_eng.rejects;
  out->rpm = g_eng.rpm;
  out->age_ms = 400 + s->pick % 900;
  out->limit_ms = 500 + s->pick2 % 900;
  out->period_ticks = 1000000ull + s->pick * 977ull;
  out->bound_ticks = 4000000ull + s->pick2 * 313ull;
  const bool pr = (s->hp_event == 1 || s->hp_event == 2);
  out->count0 = pr ? 0x123456789ull + s->pick : 0;
  out->count1 = pr ? out->count0 + (s->hp_moving ? 1 : 0) : 0;
  out->edge = engEdge();
  tr("E poll 1 ev=%d run=%d", (int)out->event, (int)out->running);
  return true;
}

bool engFreeze() {
  const bool ok = g_eng.running && g_rng.below(4) != 0;
  if (ok) g_eng.frozen = true;
  tr("E freeze -> %d", (int)ok);
  return ok;
}

uint16_t engEdge() {
  if (!g_eng.running || g_eng.frozen || g_sc.no_alarm || g_eng.stalled) return 0x0042;
  return (uint16_t)(g_now / 500u);
}
uint32_t engCycleStart() {
  if (!g_eng.running || g_eng.frozen || g_sc.no_alarm || g_eng.stalled) return 1;
  return (g_now / 20000u) * 20000u + 1;
}
uint32_t engCycleDur() { return 20000; }

// ---- settings, storage, sweep, capture ------------------------------------------------------

void nvsSetRpmDebounced(uint32_t rpm) { tr("N rpmDeb %u", (unsigned)rpm); }
bool nvsSetInvert(uint8_t mask) { const bool ok = !fault(); tr("N inv %02x -> %d", (unsigned)mask, (int)ok); return ok; }
bool nvsSetKey(const char* key) { const bool ok = !fault(); tr("N key %s -> %d", key ? key : "(null)", (int)ok); return ok; }
bool nvsSetSweep(uint16_t low, uint16_t high, uint8_t mode, uint32_t interval_us) {
  const bool ok = !fault();
  tr("N sweep %u %u %u %u -> %d", (unsigned)low, (unsigned)high, (unsigned)mode, (unsigned)interval_us, (int)ok);
  return ok;
}
void nvsSaveAll(const char* key, uint32_t rpm, uint8_t inv, uint16_t low, uint16_t high,
                uint8_t mode, uint32_t interval_us) {
  tr("N saveAll key=%s rpm=%u inv=%02x sw=%u,%u,%u,%u", key, (unsigned)rpm, (unsigned)inv,
     (unsigned)low, (unsigned)high, (unsigned)mode, (unsigned)interval_us);
}
void nvsTick() { tr("N tick"); }
int nvsSchema() { return g_sc.schema; }
int nvsFrom() { return g_sc.from; }
unsigned stackFree() { return g_sc.stack; }

bool psSave(const char* name, const char* src) {
  const bool ok = !fault();
  tr("P save %s src=\"%s\" -> %d", name ? name : "(null)", src ? src : "(null)", (int)ok);
  return ok;
}
bool psLoad(const char* name, char* dst, size_t cap) {
  const bool ok = !fault();
  if (ok && dst && cap > 8) snprintf(dst, cap, "stored text");
  tr("P load %s dst=%d cap=%zu -> %d", name ? name : "(null)", dst ? 1 : 0, cap, (int)ok);
  return ok;
}
bool psDelete(const char* name) {
  const bool ok = !fault();
  tr("P delete %s -> %d", name ? name : "(null)", (int)ok);
  return ok;
}

void wSweepSet(uint16_t low, uint16_t high, uint8_t mode, uint32_t interval_us) {
  tr("W set %u %u %u %u", (unsigned)low, (unsigned)high, (unsigned)mode, (unsigned)interval_us);
}
void wSweepBase(uint32_t rpm) { tr("W base %u", (unsigned)rpm); }

bool capStart(uint8_t pin, uint16_t revs) {
  const bool ok = !fault();
  tr("C start pin=%u revs=%u -> %d", (unsigned)pin, (unsigned)revs, (int)ok);
  return ok;
}
bool capFetch(PatternRef* out) {
  const bool ok = g_rng.below(4) != 0 && !fault();
  if (ok) {
    const uint16_t n = (uint16_t)(16 + g_rng.below(180));
    if (g_arena_used + n > sizeof g_arena) g_arena_used = 0;
    uint8_t* t = g_arena + g_arena_used;
    g_arena_used += n;
    for (uint16_t i = 0; i < n; ++i) t[i] = (uint8_t)(g_rng.next() & 7u);
    *out = PatternRef{};
    out->table = t;
    out->slot_count = n;
    out->degrees = g_rng.below(2) ? 360 : 720;
    out->channel_mask = (uint8_t)(1 + g_rng.below(7));
  }
  tr("C fetch -> %d n=%u", (int)ok, ok ? (unsigned)out->slot_count : 0u);
  return ok;
}
void loopTick(uint32_t rpm) { tr("C loopTick %u", (unsigned)rpm); }
bool loopHasError() {
  const bool e = g_rng.below(12) == 0;
  tr("C loopErr -> %d", (int)e);
  return e;
}
const char* loopMsg() {
  static char m[40];
  const uint32_t k = g_rng.below(5);
  snprintf(m, sizeof m, "loopback diag %u", (unsigned)k);
  tr("C loopMsg %s", k == 0 ? "(empty)" : m);
  return k == 0 ? "" : m;
}

// ---- UI and owner ------------------------------------------------------------------------------

void uiRpm(uint32_t rpm) { tr("U rpm %u", (unsigned)rpm); }
void uiPattern(uint8_t idx) { tr("U pattern %u", (unsigned)idx); }
void uiRunning(bool on) { tr("U running %d", (int)on); }
void uiInverted(bool on) { tr("U inverted %d", (int)on); }
void uiError(const char* msg) { tr("U err \"%s\"", msg ? msg : "(null)"); }
void uiChannels(uint8_t mask, uint8_t invert) { tr("U channels %02x %02x", (unsigned)mask, (unsigned)invert); }
void uiSaved() { tr("U saved"); }

void ownState(const app::AppState& s) {
  tr("O state rpm=%u int=%u sc=%u lo=%u hi=%u mode=%u run=%u inv=%u mask=%02x hp=%u key=%s deg=%u ch=%02x",
     (unsigned)s.base_rpm, (unsigned)s.sweep_interval_us, (unsigned)s.stall_count,
     (unsigned)s.sweep_low_rpm, (unsigned)s.sweep_high_rpm, (unsigned)s.sweep_mode,
     (unsigned)s.running, (unsigned)s.inverted, (unsigned)s.invert_mask, (unsigned)s.has_pattern,
     s.pattern_key, (unsigned)s.pattern_degrees, (unsigned)s.channel_mask);
}
void ownSaved(const app::SavedList& l) {
  std::string e;
  for (unsigned i = 0; i < l.count && i < app::kSavedMax; ++i) {
    char t[160];
    snprintf(t, sizeof t, " [%s/%u/%u/%02x]", l.entry[i].key, (unsigned)l.entry[i].slot_count,
             (unsigned)l.entry[i].degrees, (unsigned)l.entry[i].channel_mask);
    e += t;
  }
  tr("O saved n=%u act=%d%s", (unsigned)l.count, (int)l.active, e.c_str());
}
void ownTable(const uint8_t* table, uint16_t n, uint16_t degrees, uint8_t mask) {
  tr("O table n=%u deg=%u mask=%02x h=%08x", (unsigned)n, (unsigned)degrees, (unsigned)mask,
     table ? fnv(table, n) : 0u);
}
void ownLoopback(const char* text) { tr("O loopback \"%s\"", text ? text : "(null)"); }
void ownComplete(const app::CallResult* r) {
  if (!r) tr("K none");
  else tr("K status=%d text=%s", (int)r->status, r->text ? "set" : "null");
}

char* textAlloc(size_t n) { ++g_alloc; return static_cast<char*>(malloc(n)); }
void textFree(const char* p) {
  tr("X %s", p ? p : "(null)");
  if (p) { ++g_free; free(const_cast<char*>(p)); }
}

}  // namespace w16
