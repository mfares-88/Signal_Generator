// test/reference/ref_world.cpp - state behind the shims and the two drivers (cycle 15 plan 15 D18).
#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "Arduino.h"
#include "freertos/queue.h"
#include "ctrl_msg.h"
#include "NvsStore.h"
#include "PatternStorage.h"
#include "ref_shims.h"
#include "ref_world.h"
#include "serial_cli.h"
#include "cmd_dispatch.h"

// Defined by the wrapper translation units (they include the frozen .cpp files).
extern int  refSerialLegacyIdx();
extern void refSerialReset();

// The frozen serial_cli.cpp declares and uses these two.
char     g_pattern_key[NvsStore::PATTERN_KEY_BUFLEN] = {0};
uint32_t g_rpm = 0;
QueueHandle_t gCtrlQ = nullptr;

namespace {

struct World {
  uint32_t now = 0;
  std::vector<rt::Arrival> in;
  size_t next = 0;
  size_t hi = 0;          // first byte that has not arrived yet (only moves forward)
  std::string out;
  rt::Scenario sc;
  rt::Result r;
  uint32_t enq_attempts = 0, alloc_attempts = 0;
  std::string json_out;
};
World W;

std::string cmdText(const CtrlMsg& m) {
  char b[160];
  switch (m.type) {
    case MSG_SET_RPM:        snprintf(b, sizeof b, "rpm %d", (int)m.payload.val); return b;
    case MSG_START:          return "start";
    case MSG_STOP:           return "stop";
    case MSG_SET_INVERT:     snprintf(b, sizeof b, "invert %d", (int)m.payload.val); return b;
    case MSG_SELECT_BUILTIN: snprintf(b, sizeof b, "selb %d", (int)m.payload.val); return b;
    case MSG_SELECT_NAMED:   return std::string("seln ") + m.payload.name;
    case MSG_LOAD_DSL:       return std::string("load ") + m.payload.name;
    case MSG_SET_SWEEP:
      snprintf(b, sizeof b, "sweep %u %u %u %u", (unsigned)m.payload.sweep.low_rpm,
               (unsigned)m.payload.sweep.high_rpm, (unsigned)m.payload.sweep.mode,
               (unsigned)m.payload.sweep.interval_us);
      return b;
    case MSG_CAPTURE_START:  snprintf(b, sizeof b, "capstart %d", (int)m.payload.val); return b;
    case MSG_CAPTURE_STOP:   return "capstop";
    case MSG_SAVE_USER:
      return std::string("save name=") + m.payload.save.name + " src=" +
             (m.payload.save.dsl_source ? m.payload.save.dsl_source : "null");
    case MSG_STATUS:         return "status";
    case MSG_DEBUG_STALL:    return "stall";
    case MSG_DEBUG_ISRCOST:  return "isrcost";
    default:                 return "dead";
  }
}

void countedFree(const void* p) {
  if (p) { ++W.r.frees; free(const_cast<void*>(p)); }
}

size_t availableNow() {
  while (W.hi < W.in.size() && W.in[W.hi].at <= W.now) ++W.hi;
  return W.hi > W.next ? W.hi - W.next : 0;
}

}  // namespace

// ---- Serial / clock -------------------------------------------------------------------------
RefSerial Serial;
RefSerial::operator bool() const { return true; }
int RefSerial::available() { return (int)availableNow(); }
int RefSerial::peek() { return availableNow() ? W.in[W.next].b : -1; }
int RefSerial::read() { return availableNow() ? W.in[W.next++].b : -1; }
size_t RefSerial::write(uint8_t b) { W.out.push_back((char)b); return 1; }
size_t RefSerial::print(char c) { W.out.push_back(c); return 1; }
size_t RefSerial::print(int v) { char b[16]; int n = snprintf(b, sizeof b, "%d", v); W.out.append(b, (size_t)n); return (size_t)n; }
size_t RefSerial::print(const char* s) { W.out += s; return strlen(s); }
size_t RefSerial::println(const char* s) { W.out += s; W.out += "\r\n"; return strlen(s) + 2; }
size_t RefSerial::println(int v) { size_t n = print(v); W.out += "\r\n"; return n + 2; }
size_t RefSerial::println(unsigned long v) {
  char b[24]; int n = snprintf(b, sizeof b, "%lu", v); W.out.append(b, (size_t)n); W.out += "\r\n";
  return (size_t)n + 2;
}
int RefSerial::printf(const char* fmt, ...) {
  char b[512];
  va_list ap; va_start(ap, fmt);
  int n = vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  W.out.append(b, (size_t)n);
  return n;
}
uint32_t millis() { return W.now; }
void delay(uint32_t ms) { W.now += ms; }

// ---- queue, storage, memory ----------------------------------------------------------------
BaseType_t xQueueSend(QueueHandle_t, const void* item, TickType_t) {
  const uint32_t idx = W.enq_attempts++;
  if (idx < W.sc.submit_fail.size() && W.sc.submit_fail[idx]) return pdFALSE;
  const CtrlMsg& m = *static_cast<const CtrlMsg*>(item);
  W.r.cmds.push_back(cmdText(m));
  // The manager consumes the message and frees the text it owns.
  if (m.type == MSG_LOAD_DSL) countedFree(m.payload.name);
  if (m.type == MSG_SAVE_USER) { countedFree(m.payload.save.name); countedFree(m.payload.save.dsl_source); }
  return pdTRUE;
}

bool sendCtrlMsg(const CtrlMsg& msg) {      // main.cpp:196-206, with the drop counter in the result
  if (!gCtrlQ || xQueueSend(gCtrlQ, &msg, 0) != pdTRUE) { ++W.r.drops; return false; }
  return true;
}

namespace PatternStorage {
bool loadDsl(const char* key, char* buf, size_t buflen) {
  auto it = W.sc.store.find(key);
  if (it == W.sc.store.end() || buflen == 0) return false;
  size_t n = it->second.size();
  if (n > buflen - 1) n = buflen - 1;
  memcpy(buf, it->second.data(), n);
  buf[n] = '\0';
  return true;
}
bool deletePattern(const char* key) { return W.sc.store.erase(key) != 0; }
}  // namespace PatternStorage

namespace NvsStore {
void saveAllFromGlobals() { ++W.r.saves; }
}  // namespace NvsStore

extern "C" {
void* ref_malloc(size_t n) {
  const uint32_t idx = W.alloc_attempts++;
  if (idx < W.sc.alloc_fail.size() && W.sc.alloc_fail[idx]) return nullptr;
  ++W.r.allocs;
  return malloc(n);
}
void ref_free(void* p) { countedFree(p); }

// target arithmetic (plan 15 F7)
static const char* skipSpace(const char* s) { while (isspace((unsigned char)*s)) ++s; return s; }

// strtoul(base 10) as newlib on the 32-bit target; returns false when there is no digit.
static bool target_strtoul(const char* s, uint32_t* out, const char** end) {
  const char* p = skipSpace(s);
  bool neg = false;
  if (*p == '+' || *p == '-') { neg = (*p == '-'); ++p; }
  if (!isdigit((unsigned char)*p)) return false;
  uint64_t v = 0;
  bool over = false;
  for (; isdigit((unsigned char)*p); ++p) {
    if (!over) {
      v = v * 10u + (uint64_t)(*p - '0');
      if (v > 0xFFFFFFFFull) over = true;
    }
  }
  *end = p;
  if (over) *out = 0xFFFFFFFFu;
  else *out = neg ? (uint32_t)(0u - (uint32_t)v) : (uint32_t)v;
  return true;
}

int ref_sscanf(const char* s, const char* fmt, ...) {
  va_list ap; va_start(ap, fmt);
  int done = 0;
  const char* in = s;
  for (const char* f = fmt; *f; ++f) {
    if (isspace((unsigned char)*f)) { in = skipSpace(in); continue; }
    if (*f != '%') { if (*in != *f) break; ++in; continue; }
    ++f;
    int width = 0;
    while (isdigit((unsigned char)*f)) width = width * 10 + (*f++ - '0');
    bool lng = false;
    if (*f == 'l') { lng = true; ++f; }
    if (*f == 'u') {
      uint32_t v; const char* e;
      if (!target_strtoul(in, &v, &e)) { va_end(ap); return (*skipSpace(in) == '\0' && done == 0) ? -1 : done; }
      in = e;
      if (lng) *va_arg(ap, unsigned long*) = (unsigned long)v;
      else     *va_arg(ap, unsigned*) = (unsigned)v;
      ++done;
    } else if (*f == 's') {
      in = skipSpace(in);
      if (*in == '\0') { va_end(ap); return done == 0 ? -1 : done; }
      char* d = va_arg(ap, char*);
      int n = 0;
      while (*in && !isspace((unsigned char)*in) && (width == 0 || n < width)) d[n++] = *in++;
      d[n] = '\0';
      ++done;
    } else {
      break;   // no other conversion is used by the frozen text
    }
  }
  va_end(ap);
  return done;
}

long ref_strtol(const char* s, char** end, int base) {
  (void)base;   // the frozen text always passes 10
  const char* p = skipSpace(s);
  bool neg = false;
  if (*p == '+' || *p == '-') { neg = (*p == '-'); ++p; }
  if (!isdigit((unsigned char)*p)) { if (end) *end = const_cast<char*>(s); return 0; }
  int64_t v = 0;
  bool over = false;
  for (; isdigit((unsigned char)*p); ++p) {
    if (!over) {
      v = v * 10 + (*p - '0');
      if (v > 2147483648ll) over = true;
    }
  }
  if (end) *end = const_cast<char*>(p);
  if (neg) return (over || v >= 2147483648ll) ? -2147483648ll : -(long)v;
  return (over || v > 2147483647ll) ? 2147483647l : (long)v;
}
}  // extern "C"

// ---- drivers ---------------------------------------------------------------------------------
namespace refw {

static void begin(const rt::Scenario& sc) {
  W = World();
  W.sc = sc;
  W.in = sc.sched;
  W.r.store.clear();
  g_rpm = sc.rpm;
  g_pattern_key[0] = '\0';
  gCtrlQ = reinterpret_cast<QueueHandle_t>(1);
}

static rt::Result finish() {
  W.r.out = W.out;
  W.r.time_ms = W.now;
  W.r.legacy_idx = refSerialLegacyIdx();
  for (size_t i = W.next; i < W.in.size(); ++i) W.r.left.push_back((char)W.in[i].b);
  W.r.store = W.sc.store;
  return W.r;
}

rt::Result runSerial(const rt::Scenario& sc) {
  begin(sc);
  refSerialReset();
  for (int guard = 0; guard < 1000000; ++guard) {
    W.r.handled += serialCliPoll();
    if (W.next >= W.in.size()) break;
    const uint32_t at = W.in[W.next].at;
    if (at > W.sc.stop_ms) break;     // this byte never arrives
    if (at <= W.now) break;           // readable but left unread: stop instead of spinning
    W.now = at;
  }
  return finish();
}

rt::Result runJson(const rt::Scenario& sc, const char* line) {
  begin(sc);
  refSerialReset();
  cmd_dispatch(line, [](const char* s) { W.out += s; });
  return finish();
}

}  // namespace refw
