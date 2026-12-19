// lib/wifi_link/cmd_dispatch.cpp - see cmd_dispatch.h (cycle 15, plan 15 §6.8).
//
// cmd_dispatch() is a thin transport: the frame is parsed and executed by app::dispatchJson in
// core/app_core/Dispatch.cpp, through the Host tables of lib/app_host. The catalog emitter below
// stays here because it serves the `list` link frame.

#include "cmd_dispatch.h"

#include <stdio.h>

#include "AppHost.h"
#include "app_core/Dispatch.h"
#include "PatternLibrary.h"
#include "PatternRef.h"

void cmd_dispatch(const char* jsonLine, void (*emit)(const char*)) {
  app::dispatchJson(jsonLine, appHostJson(emit));
}

// ---------------------------------------------------------------------------
// Catalog emission (the `list` reply). Builtins via builtinByIndex(i) so the
// emitted `i` matches what selBuiltin consumes (the manager uses builtinByIndex).
// User rows: i=-1, selected via selNamed by key. friendlyName null-guarded.
// ---------------------------------------------------------------------------

static void emitPatRow(void (*emit)(const char*), const char* tier, int i,
                       const PatternRef* p) {
  if (!p) return;
  const char* key  = p->name_key ? p->name_key : "";
  const char* name = PatternLibrary::friendlyName(p->name_key);
  if (!name) name = key;  // null-guard -> name_key
  char out[256];
  snprintf(out, sizeof(out),
           "{\"t\":\"pat\",\"tier\":\"%s\",\"i\":%d,\"key\":\"%s\",\"name\":\"%s\","
           "\"deg\":%u,\"mask\":%u,\"slots\":%u}\n",
           tier, i, key, name,
           (unsigned)p->degrees, (unsigned)p->channel_mask,
           (unsigned)p->slot_count);
  emit(out);
}

void cmd_emit_catalog(void (*emit)(const char*)) {
  const size_t nb = PatternLibrary::builtinCount();
  const size_t nu = PatternLibrary::userCount();

  char hdr[48];
  snprintf(hdr, sizeof(hdr), "{\"t\":\"catBegin\",\"n\":%u}\n",
           (unsigned)(nb + nu));
  emit(hdr);

  for (size_t i = 0; i < nb; ++i) {
    emitPatRow(emit, "builtin", (int)i, PatternLibrary::builtinByIndex(i));
  }
  for (size_t i = 0; i < nu; ++i) {
    emitPatRow(emit, "user", -1, PatternLibrary::userByIndex(i));
  }

  emit("{\"t\":\"catEnd\"}\n");
}

