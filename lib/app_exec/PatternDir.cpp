// lib/app_exec/PatternDir.cpp - see PatternDir.h. Statement for statement from the manager of
// c16-B5 (LoadDsl, CaptureStop, fillSavedFn); the platform enters only through the three hooks.
#include "PatternDir.h"

#include <stdio.h>

#include "ExecBind.h"
#include "PatternLibrary.h"

namespace app_exec {
namespace {
PatternDir* D(void* ctx) { return static_cast<PatternDir*>(ctx); }
}  // namespace

void patternDirInit(PatternDir* d, const PatternDirHooks& hooks, ports::IClock* clock) {
  *d = PatternDir{};
  d->hooks = hooks;
  d->clock = clock;
}

bool dirCompile(void* ctx, const char* src, app::PatternDesc* out) {
  PatternDir* d = D(ctx);
  PatternRef r{};
  if (!d->hooks.compile(d->hooks.ctx, src, &r)) {
    d->candidate = PatternRef{};
    return false;
  }
  d->candidate = r;
  out->handle = nullptr;
  out->key = nullptr;
  out->table = app::EngineTable{r.table, r.slot_count, r.degrees};
  out->channel_mask = r.channel_mask;
  out->builtin_index = -1;
  return true;
}

void dirDiscard(void* ctx) {
  PatternDir* d = D(ctx);
  d->hooks.freeTable(d->hooks.ctx, &d->candidate);
  d->candidate = PatternRef{};
}

void dirAdopt(void* ctx, app::PatternDesc* registered) {
  PatternDir* d = D(ctx);
  d->previous = d->scratch;
  (void)PatternLibrary::unregisterUser("scratch_dsl");
  d->candidate.name_key = "scratch_dsl";
  (void)PatternLibrary::registerUserPattern("scratch_dsl", d->candidate);
  d->scratch = d->candidate;
  d->candidate = PatternRef{};
  const PatternRef* r = PatternLibrary::findByKey("scratch_dsl");
  if (r) {
    describe(r, registered);
  } else {
    *registered = app::PatternDesc{};   // the user tier is full: not registered
  }
}

void dirDropPrevious(void* ctx) {
  PatternDir* d = D(ctx);
  if (d->previous.table) d->hooks.freeTable(d->hooks.ctx, &d->previous);
  d->previous = PatternRef{};
}

const char* dirLastError(void* ctx) {
  PatternDir* d = D(ctx);
  return d->hooks.lastError ? d->hooks.lastError(d->hooks.ctx) : nullptr;
}

bool dirCaptureStopAndRegister(void* ctx) {
  PatternDir* d = D(ctx);
  PatternRef captured{};
  if (!d->hooks.captureFetch(d->hooks.ctx, &captured)) return false;
  // Register under a timestamped key. PatternLibrary stores PatternRef by value but the key must
  // outlive the registration: a ring of four buffers (F8, verbatim; a fifth capture rewrites the
  // first buffer in place).
  const uint32_t now_ms = d->clock ? d->clock->nowMs() : 0u;
  snprintf(d->cap_keys[d->cap_idx], sizeof(d->cap_keys[0]), "captured_%lu", (unsigned long)now_ms);
  const char* key = d->cap_keys[d->cap_idx];
  d->cap_idx = (uint8_t)((d->cap_idx + 1) % 4);
  captured.name_key = key;
  (void)PatternLibrary::registerUserPattern(key, captured);
  return true;
}

void fillSaved(app::SavedList* l, const void* active_handle, app::SavedShape* now) {
  const char* active_key = nullptr;
  const size_t n = PatternLibrary::userCount();
  for (size_t i = 0; i < n; ++i) {
    const PatternRef* r = PatternLibrary::userByIndex(i);
    if (!r) continue;
    (void)app::savedAdd(l, r->name_key, r->slot_count, r->degrees, r->channel_mask);
    if (r == active_handle) active_key = r->name_key;
  }
  app::savedSetActive(l, active_key);
  now->count = l->count;
  now->active = l->active;
}

SavedFill savedFillFor(const app::PatternDesc* active, app::SavedShape* now) {
  return SavedFill{active ? active->handle : nullptr, now};
}

void fillSavedThunk(app::SavedList* l, void* arg) {
  const SavedFill* f = static_cast<const SavedFill*>(arg);
  fillSaved(l, f->active_handle, f->now);
}

}  // namespace app_exec
