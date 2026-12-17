// test/test_exec_patterns.cpp - lib/app_exec/PatternDir (plan 16 §6.11, §20.2): the scratch DSL table
// (compile / adopt / drop / discard) over the real DSL compiler and the real PatternLibrary, the
// capture key ring (F8 pinned), fillSaved (MP4), the full registry, and the null clock. ASan: every
// byte of a registered table is read; a double free or a leak ends the run.
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#define DSL_HAS_SIGNAL_CONFIG 1
#include "Dsl.h"
#include "ExecBind.h"
#include "PatternDir.h"
#include "PatternLibrary.h"

static int g_fail = 0, g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

// ---- hooks: the real compiler and a counting free; a fake capture over a test arena ------------
static std::vector<const uint8_t*> g_freed;
static bool hCompile(void*, const char* src, PatternRef* out) {
  DslResult r = dslCompile(src);
  if (!r.ok) return false;
  *out = r.pattern;
  return true;
}
static void hFree(void*, PatternRef* ref) {
  g_freed.push_back(ref->table);
  dslFree(*ref);
}
static uint8_t g_arena[16][4];
static int g_cap_n = 0;
static bool g_cap_ok = true;
static int g_fetch_calls = 0;
static bool hCapture(void*, PatternRef* out) {
  ++g_fetch_calls;
  if (!g_cap_ok) return false;
  uint8_t* t = g_arena[g_cap_n++];
  t[0] = 1; t[1] = 0; t[2] = 1; t[3] = (uint8_t)g_cap_n;
  *out = PatternRef{t, 4, 360, 0.f, 0x01, nullptr};
  return true;
}
static int freedCount(const uint8_t* t) {
  int n = 0;
  for (const uint8_t* p : g_freed) n += (p == t);
  return n;
}

struct Clock : ports::IClock {
  uint32_t ms = 0;
  uint32_t nowMs() override { return ms; }
  uint32_t nowUs() override { return ms * 1000u; }
};

static const app_exec::PatternDirHooks kHooks = {nullptr, hCompile, hFree, hCapture, nullptr};

static unsigned sumTable(const PatternRef* r) {   // reads every byte (ASan)
  unsigned s = 0;
  for (uint16_t i = 0; i < r->slot_count; ++i) s += r->table[i];
  return s;
}
static void clearUsers() {
  while (PatternLibrary::userCount()) {
    const PatternRef* r = PatternLibrary::userByIndex(0);
    if (!PatternLibrary::unregisterUser(r->name_key)) break;
  }
}

static const char* kA = "1,C,S,1/2,2";
static const char* kB = "1,C,M,1/2,36,35t,1m";

static bool adoptSource(app_exec::PatternDir* d, const char* src, app::PatternDesc* reg) {
  app::PatternDesc c{};
  if (!app_exec::dirCompile(d, src, &c)) return false;
  app_exec::dirAdopt(d, reg);
  return true;
}

int main() {
  using namespace app_exec;
  Clock clk;

  // ---- compile A, select a built-in, compile B: one scratch_dsl, B's table, A freed once ----------
  {
    static PatternDir d;
    patternDirInit(&d, kHooks, &clk);
    CHECK(d.candidate.table == nullptr && d.scratch.table == nullptr && d.previous.table == nullptr && d.cap_idx == 0);

    app::PatternDesc c{};
    CHECK(dirCompile(&d, kA, &c));
    CHECK(c.handle == nullptr && c.key == nullptr && c.builtin_index == -1 && c.table.slots == d.candidate.table &&
          c.table.slot_count == d.candidate.slot_count && c.table.degrees == d.candidate.degrees &&
          c.channel_mask == d.candidate.channel_mask && c.table.slots != nullptr);
    app::PatternDesc regA{};
    dirAdopt(&d, &regA);
    CHECK(d.candidate.table == nullptr && d.scratch.table != nullptr && d.previous.table == nullptr);
    CHECK(regA.handle != nullptr && !strcmp(regA.key, "scratch_dsl") && regA.builtin_index == -1 &&
          regA.handle == PatternLibrary::findByKey("scratch_dsl") && regA.table.slots == d.scratch.table);
    const uint8_t* tabA = d.scratch.table;
    const uint16_t nA = d.scratch.slot_count;
    CHECK(PatternLibrary::userCount() == 1);
    dirDropPrevious(&d);                       // nothing to drop yet
    CHECK(g_freed.empty());

    // "select a built-in": the directory is not involved; the registry still holds scratch_dsl
    CHECK(PatternLibrary::findByKey(PatternLibrary::builtinByIndex(0)->name_key) == PatternLibrary::builtinByIndex(0));
    CHECK(PatternLibrary::findByKey("scratch_dsl")->table == tabA);

    CHECK(dirCompile(&d, kB, &c));
    app::PatternDesc regB{};
    dirAdopt(&d, &regB);
    CHECK(PatternLibrary::userCount() == 1);
    const PatternRef* now = PatternLibrary::findByKey("scratch_dsl");
    CHECK(now != nullptr && now->table == d.scratch.table && now->table != nullptr && d.previous.table == tabA);
    CHECK(regB.handle == now && regB.table.slots == now->table);
    CHECK(freedCount(tabA) == 0);              // A stays alive until the new table is published
    (void)sumTable(now);                       // every byte of B
    (void)nA;
    dirDropPrevious(&d);
    CHECK(freedCount(tabA) == 1 && d.previous.table == nullptr);
    dirDropPrevious(&d);                       // idempotent
    CHECK(freedCount(tabA) == 1 && g_freed.size() == 1);
    (void)sumTable(PatternLibrary::findByKey("scratch_dsl"));

    // a failed apply: the candidate is discarded, A... here B stays as it was
    g_freed.clear();
    CHECK(dirCompile(&d, kA, &c));
    const uint8_t* cand = d.candidate.table;
    dirDiscard(&d);
    CHECK(d.candidate.table == nullptr && g_freed.size() == 1 && g_freed[0] == cand);
    CHECK(PatternLibrary::findByKey("scratch_dsl")->table == d.scratch.table && PatternLibrary::userCount() == 1);
    (void)sumTable(&d.scratch);

    // a source that does not compile: false, no candidate, nothing to free
    g_freed.clear();
    app::PatternDesc keep{}; keep.builtin_index = 55;
    app::PatternDesc probe = keep;
    CHECK(!dirCompile(&d, "not a pattern", &probe) && probe.builtin_index == 55);
    CHECK(d.candidate.table == nullptr && g_freed.empty());

    // release the test's own scratch table
    PatternLibrary::unregisterUser("scratch_dsl");
    hFree(nullptr, &d.scratch);
    CHECK(PatternLibrary::userCount() == 0);
    g_freed.clear();
  }

  // ---- dirLastError (cycle 17): the hook's text, or nullptr ---------------------------------------
  {
    static const char* g_err_text = "line 1: bad token";
    static int g_err_ctx_seen = 0;
    struct H { static const char* last(void* c) { g_err_ctx_seen = (c == &g_err_ctx_seen); return g_err_text; } };
    PatternDirHooks h = {&g_err_ctx_seen, hCompile, hFree, hCapture, H::last};
    PatternDir d;
    patternDirInit(&d, h, &clk);
    const char* t = dirLastError(&d);
    CHECK(t && !strcmp(t, "line 1: bad token") && g_err_ctx_seen == 1);
    g_err_text = nullptr;
    CHECK(dirLastError(&d) == nullptr);
    PatternDir d0;                       // a table built without the hook
    patternDirInit(&d0, kHooks, &clk);
    CHECK(kHooks.lastError == nullptr && dirLastError(&d0) == nullptr);
  }

  // ---- captures: five into the ring of four (F8 pinned) -------------------------------------------
  {
    static PatternDir d;
    patternDirInit(&d, kHooks, &clk);
    g_cap_n = 0;
    const uint8_t* first = nullptr;
    for (int i = 1; i <= 5; ++i) {
      clk.ms = (uint32_t)(i * 100);
      CHECK(dirCaptureStopAndRegister(&d));
      if (i == 1) first = PatternLibrary::userByIndex(0)->table;
    }
    CHECK(PatternLibrary::userCount() == 4);
    const PatternRef* e0 = PatternLibrary::userByIndex(0);
    CHECK(e0 != nullptr && !strcmp(e0->name_key, "captured_500"));   // the first entry reads as the fifth name
    CHECK(e0->table == first && e0->table == g_arena[0]);            // ... and holds the first capture's table
    CHECK(!strcmp(PatternLibrary::userByIndex(1)->name_key, "captured_200"));
    CHECK(!strcmp(PatternLibrary::userByIndex(3)->name_key, "captured_400"));
    CHECK(d.cap_idx == 1);                                           // five calls: (5 % 4)
    for (size_t i = 0; i < 4; ++i) (void)sumTable(PatternLibrary::userByIndex(i));
    CHECK(g_freed.empty());                                          // the directory never frees a capture table

    // a capture that returns nothing: false, no key consumed, registry unchanged
    g_cap_ok = false;
    const int calls = g_fetch_calls;
    CHECK(!dirCaptureStopAndRegister(&d));
    CHECK(g_fetch_calls == calls + 1 && d.cap_idx == 1 && PatternLibrary::userCount() == 4);
    g_cap_ok = true;
    clearUsers();
    CHECK(PatternLibrary::userCount() == 0);
  }

  // ---- two entries with one key text (captures 5 and 6 at the same nowMs) -------------------------
  {
    static PatternDir d;
    patternDirInit(&d, kHooks, &clk);
    g_cap_n = 0;
    for (int i = 1; i <= 4; ++i) { clk.ms = (uint32_t)(i * 100); CHECK(dirCaptureStopAndRegister(&d)); }
    clk.ms = 777;
    CHECK(dirCaptureStopAndRegister(&d));   // rewrites ring key 0
    CHECK(dirCaptureStopAndRegister(&d));   // rewrites ring key 1 to the same text
    const PatternRef* e0 = PatternLibrary::userByIndex(0);
    const PatternRef* e1 = PatternLibrary::userByIndex(1);
    CHECK(e0 != e1 && !strcmp(e0->name_key, "captured_777") && !strcmp(e1->name_key, "captured_777"));
    app::SavedList l;
    app::SavedShape now{};
    for (const PatternRef* act : {e0, e1}) {
      app::savedInit(&l);
      app::savedBegin(&l);
      fillSaved(&l, act, &now);
      CHECK(l.count == 3);                  // one row for that text
      CHECK(!strcmp(l.entry[0].key, "captured_777") && l.active == 0);   // the active row, first or second entry
      CHECK(now.count == l.count && now.active == l.active);
    }
    clearUsers();
  }

  // ---- fillSaved: built-in, none, user entry; MP4; thunk equals the call ----------------------------
  {
    static PatternDir d;
    patternDirInit(&d, kHooks, &clk);
    static uint8_t ta[2] = {1, 0}, tb[2] = {0, 1}, tc[2] = {1, 1};
    PatternRef a{ta, 2, 360, 0.f, 1, "u_a"}, b{tb, 2, 720, 0.f, 3, "u_b"}, c{tc, 2, 360, 0.f, 7, "u_c"};
    CHECK(PatternLibrary::registerUserPattern("u_a", a));
    CHECK(PatternLibrary::registerUserPattern("u_b", b));
    // a user entry registered under a built-in's key (the data fact A15 is checked in test_exec_bind)
    const PatternRef* bi = PatternLibrary::builtinByIndex(0);
    PatternRef shadow{tc, 2, 360, 0.f, 7, bi->name_key};
    CHECK(PatternLibrary::registerUserPattern(bi->name_key, shadow));
    CHECK(PatternLibrary::registerUserPattern("u_c", c));
    CHECK(PatternLibrary::userCount() == 4);

    app::SavedList l;
    app::SavedShape now{};
    app::savedInit(&l); app::savedBegin(&l);
    fillSaved(&l, bi, &now);                // the active pattern is the built-in: no row, also under MP4
    CHECK(l.count == 4 && l.active == -1 && now.count == 4 && now.active == -1);
    app::savedInit(&l); app::savedBegin(&l);
    fillSaved(&l, nullptr, &now);
    CHECK(l.active == -1 && now.active == -1 && l.count == 4);
    CHECK(!strcmp(l.entry[0].key, "u_a") && !strcmp(l.entry[1].key, "u_b") && !strcmp(l.entry[2].key, bi->name_key) &&
          !strcmp(l.entry[3].key, "u_c"));
    CHECK(l.entry[1].slot_count == 2 && l.entry[1].degrees == 720 && l.entry[1].channel_mask == 3);
    for (size_t i = 0; i < 4; ++i) {
      app::savedInit(&l); app::savedBegin(&l);
      fillSaved(&l, PatternLibrary::userByIndex(i), &now);
      CHECK(l.active == (int8_t)i && now.active == (int8_t)i && now.count == 4);
    }

    // savedFillFor and the thunk
    app::SavedShape s{9, 9};
    SavedFill f0 = savedFillFor(nullptr, &s);
    CHECK(f0.active_handle == nullptr && f0.now == &s);
    app::PatternDesc desc{};
    describe(PatternLibrary::userByIndex(1), &desc);
    SavedFill f1 = savedFillFor(&desc, &s);
    CHECK(f1.active_handle == PatternLibrary::userByIndex(1) && f1.now == &s);
    app::SavedList l1, l2;
    app::SavedShape s1{}, s2{};
    app::savedInit(&l1); app::savedBegin(&l1);
    app::savedInit(&l2); app::savedBegin(&l2);
    fillSaved(&l1, desc.handle, &s1);
    SavedFill f2 = savedFillFor(&desc, &s2);
    fillSavedThunk(&l2, &f2);
    CHECK(!memcmp(&l1, &l2, sizeof l1) && s1.count == s2.count && s1.active == s2.active && s2.active == 1);
    clearUsers();
  }

  // ---- registry full: adopt returns a null handle, the table stays owned ---------------------------
  {
    static PatternDir d;
    patternDirInit(&d, kHooks, &clk);
    static const char* keys[PatternLibrary::kUserCapacity] = {"f0", "f1", "f2", "f3", "f4", "f5", "f6", "f7",
                                                                "f8", "f9", "f10", "f11", "f12", "f13", "f14", "f15"};
    static uint8_t tf[2] = {1, 0};
    for (size_t i = 0; i < PatternLibrary::kUserCapacity; ++i)
      CHECK(PatternLibrary::registerUserPattern(keys[i], PatternRef{tf, 2, 360, 0.f, 1, keys[i]}));
    CHECK(PatternLibrary::userCount() == PatternLibrary::kUserCapacity);

    g_freed.clear();
    app::PatternDesc reg{};
    reg.handle = &reg;                      // must be overwritten
    CHECK(adoptSource(&d, kA, &reg));
    CHECK(reg.handle == nullptr && reg.key == nullptr && reg.table.slots == nullptr);
    const uint8_t* tabA = d.scratch.table;
    CHECK(tabA != nullptr && d.candidate.table == nullptr && PatternLibrary::findByKey("scratch_dsl") == nullptr);
    CHECK(g_freed.empty());
    (void)sumTable(&d.scratch);

    CHECK(adoptSource(&d, kB, &reg));       // the next adopt: A moves to previous
    CHECK(reg.handle == nullptr && d.previous.table == tabA && d.scratch.table != nullptr && d.scratch.table != tabA);
    dirDropPrevious(&d);
    CHECK(freedCount(tabA) == 1 && g_freed.size() == 1 && d.previous.table == nullptr);

    // a slot is freed: the next adopt registers again
    CHECK(PatternLibrary::unregisterUser("f0"));
    const uint8_t* tabB = d.scratch.table;
    CHECK(adoptSource(&d, kA, &reg));
    CHECK(reg.handle != nullptr && !strcmp(reg.key, "scratch_dsl") && d.previous.table == tabB);
    dirDropPrevious(&d);
    CHECK(freedCount(tabB) == 1);
    (void)sumTable(PatternLibrary::findByKey("scratch_dsl"));

    PatternLibrary::unregisterUser("scratch_dsl");
    hFree(nullptr, &d.scratch);
    clearUsers();
    g_freed.clear();
  }

  // ---- null clock: the capture key is captured_0 --------------------------------------------------
  {
    static PatternDir d;
    patternDirInit(&d, kHooks, nullptr);
    g_cap_n = 0;
    CHECK(d.clock == nullptr);
    CHECK(dirCaptureStopAndRegister(&d));
    CHECK(PatternLibrary::userCount() == 1 && !strcmp(PatternLibrary::userByIndex(0)->name_key, "captured_0"));
    clearUsers();
  }

  CHECK(PatternLibrary::userCount() == 0);
  printf("checks=%d fail=%d\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
