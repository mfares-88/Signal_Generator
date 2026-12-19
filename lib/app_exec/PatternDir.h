// lib/app_exec/PatternDir.h - the pattern directory of the executor: scratch DSL table, capture key
// ring, saved-list walk (cycle 16, plan 16 §20.2). Plain C++17; the platform enters through hooks.
#pragma once
#include <stdint.h>

#include "IClock.h"
#include "PatternRef.h"
#include "app_core/Executor.h"
#include "app_core/Saved.h"

namespace app_exec {

// The platform hooks. The first three are required; lastError may be nullptr.
struct PatternDirHooks {
  void* ctx;
  // dslCompile. True: *out owns a table. False: no table to free.
  bool (*compile)(void* ctx, const char* src, PatternRef* out);
  void (*freeTable)(void* ctx, PatternRef* ref);          // dslFree
  bool (*captureFetch)(void* ctx, PatternRef* out);       // captureFetchPattern
  const char* (*lastError)(void* ctx);    // text of the last failed compile hook call (cycle 17)
};

// One instance with static storage, never copied, never destroyed: the registry keeps pointers
// to cap_keys. Plain data.
struct PatternDir {
  PatternDirHooks hooks;
  ports::IClock*  clock;            // nullptr: the capture key is "captured_0"
  PatternRef      candidate;        // compiled, not adopted yet (table == nullptr: none)
  PatternRef      scratch;          // s_scratch_dsl: the scratch table the directory owns
  PatternRef      previous;         // the table adopt replaced, until dropPrevious
  char            cap_keys[4][32];  // s_cap_keys (F8, verbatim)
  uint8_t         cap_idx;          // s_cap_idx
};
void patternDirInit(PatternDir* d, const PatternDirHooks& hooks, ports::IClock* clock);

// Bodies of app::DslOps (ctx = PatternDir*).
// compile: hooks.compile into candidate. True: out = {handle nullptr, key nullptr, the
// candidate's table, its channel_mask, builtin_index -1}. False: candidate cleared.
bool dirCompile(void* ctx, const char* src, app::PatternDesc* out);
// discard: hooks.freeTable(candidate); candidate cleared.
void dirDiscard(void* ctx);
// adopt, in this order: previous = scratch; unregisterUser("scratch_dsl");
// candidate.name_key = "scratch_dsl"; registerUserPattern("scratch_dsl", candidate);
// scratch = candidate; candidate cleared; r = findByKey("scratch_dsl");
// r != nullptr: describe(r, registered). r == nullptr: *registered = {} (handle nullptr).
void dirAdopt(void* ctx, app::PatternDesc* registered);
// dropPrevious: if previous.table, hooks.freeTable(previous); previous cleared.
void dirDropPrevious(void* ctx);
// Body of app::DslOps::lastError (ctx = PatternDir*): the hook's result, or nullptr (no hook).
const char* dirLastError(void* ctx);
// Body of app::CaptureOps::stopAndRegister (ctx = PatternDir*): hooks.captureFetch (false:
// return false, nothing else); snprintf(cap_keys[cap_idx], 32, "captured_%lu", nowMs);
// key = cap_keys[cap_idx]; cap_idx = (cap_idx + 1) % 4; name_key = key;
// registerUserPattern(key, captured) with the result ignored; return true.
bool dirCaptureStopAndRegister(void* ctx);

// The list walk of the manager's fillSavedFn. l has been through savedBegin. Adds every user
// entry in registry order (userByIndex(0 .. userCount()-1), nullptr skipped); the active key is
// the name_key of the entry whose address == active_handle (nullptr: none);
// savedSetActive(l, that key); *now = {l->count, l->active}.
void fillSaved(app::SavedList* l, const void* active_handle, app::SavedShape* now);
// For a bus function of the shape void (*)(app::SavedList*, void* arg).
struct SavedFill { const void* active_handle; app::SavedShape* now; };
SavedFill savedFillFor(const app::PatternDesc* active, app::SavedShape* now);  // nullptr -> handle nullptr
void fillSavedThunk(app::SavedList* l, void* arg);                             // arg = SavedFill*

}  // namespace app_exec
