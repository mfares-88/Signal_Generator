// lib/app_host/AppHost.cpp - see AppHost.h (cycle 15, plan 15 §6.8).
#include "AppHost.h"

#include <Arduino.h>
#include <stdint.h>
#include <string.h>

#include "AppBus.h"
#include "PatternLibrary.h"
#include "PatternStorage.h"

// The Command travels by value through a 16-deep queue (plan 15 §6.1).
static_assert(sizeof(void*) != 4 || sizeof(app::Command) <= 16, "Command grew past 16 bytes");
static_assert(app::kKeyBufLen == PatternStorage::KEY_BUFLEN, "key buffer length mismatch");

namespace {

// The buffer that serial LOAD lends to the owner for the stored text (same size as before).
constexpr size_t kLoadBufLen = 2048;

bool hostSubmit(void*, const app::Command& c, bool count_drop) {
  return app_bus::submit(c, count_drop);
}

// ReadUserDsl: lend a stack buffer, let the owner fill it, then hand the caller an exact-size
// heap copy. The existence of the pattern is decided before anything is allocated. The other two
// synchronous commands pass through.
bool hostCall(void*, const app::Command& c, app::CallResult* out) {
  if (c.type != app::CmdType::ReadUserDsl) return app_bus::call(c, out);

  char buf[kLoadBufLen];
  buf[0] = '\0';
  app::Command rc = c;
  rc.u.read.dst = buf;
  rc.u.read.cap = static_cast<uint16_t>(sizeof buf);
  if (!app_bus::call(rc, out)) return false;
  if (out->status != app::CallStatus::Ok) return true;

  const size_t n = strlen(buf);
  char* copy = app_bus::textAlloc(n + 1);
  if (copy == nullptr) {
    out->status = app::CallStatus::NoMemory;
    out->text = nullptr;
    return true;
  }
  memcpy(copy, buf, n + 1);
  out->text = copy;
  return true;
}

char* hostTextAlloc(void*, size_t bytes) { return app_bus::textAlloc(bytes); }
void  hostTextFree(void*, const char* p) { app_bus::textFree(p); }
void  hostReadState(void*, app::AppState* out) { app_bus::readState(out); }
size_t hostBuiltinCount(void*) { return PatternLibrary::builtinCount(); }

const char* hostResolveKey(void*, const char* key) {
  const PatternRef* p = PatternLibrary::findByKey(key);
  return p ? p->name_key : nullptr;
}

bool hostLegacyPattern(void*, size_t legacy_index, app::PatternInfo* out) {
  const PatternRef* p = PatternLibrary::findByLegacyIndex(legacy_index);
  if (!p) return false;
  const char* key = p->name_key ? p->name_key : "";
  const char* friendly = PatternLibrary::friendlyName(p->name_key);
  out->key = key;
  out->label = friendly ? friendly : key;
  out->table = p->table;
  out->slot_count = p->slot_count;
  out->degrees = p->degrees;
  return true;
}

void serialEmit(void*, const char* bytes, size_t n) {
  Serial.write(reinterpret_cast<const uint8_t*>(bytes), n);
}

struct JsonSink { void (*emit)(const char*); };
JsonSink s_json_sink = {nullptr};

void jsonEmit(void* ctx, const char* bytes, size_t) {
  void (*e)(const char*) = static_cast<JsonSink*>(ctx)->emit;
  if (e) e(bytes);  // bytes[n] is always '\0' (Dispatch.h)
}

app::Host makeHost(void* ctx, void (*emit)(void*, const char*, size_t)) {
  app::Host h;
  h.ctx = ctx;
  h.submit = &hostSubmit;
  h.call = &hostCall;
  h.textAlloc = &hostTextAlloc;
  h.textFree = &hostTextFree;
  h.readState = &hostReadState;
  h.builtinCount = &hostBuiltinCount;
  h.resolveKey = &hostResolveKey;
  h.legacyPattern = &hostLegacyPattern;
  h.emit = emit;
  return h;
}

const app::Host s_serial_host = makeHost(nullptr, &serialEmit);
const app::Host s_json_host   = makeHost(&s_json_sink, &jsonEmit);

}  // namespace

const app::Host& appHostSerial() { return s_serial_host; }

const app::Host& appHostJson(void (*emit)(const char*)) {
  s_json_sink.emit = emit;
  return s_json_host;
}
