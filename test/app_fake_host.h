// test/app_fake_host.h - fake Host and SerialIo for the core dispatcher tests (cycle 15, plan 15
// §6.10). Test code only: it uses the standard library freely and links the real
// lib/patterns/PatternLibrary.cpp for the pattern lookups. Header-only (inline).
//
// One Fake object is both the Host ctx and the SerialIo ctx. Faults:
//   sc.submit_fail[k] / sc.alloc_fail[k]  fail the k-th attempt (the differential test)
//   sc.queue_full                         every submit fails until a call is delivered, as the real
//                                         queue is full until the owner has made room (plan 15 E1)
//   sc.owner_started = false              call() returns Undelivered at once
//   sc.call_undelivered                   call() returns Undelivered
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "app_core/AppState.h"
#include "app_core/Command.h"
#include "app_core/Dispatch.h"
#include "PatternLibrary.h"
#include "reference/run_types.h"

namespace fake {

// One line per command; the same text the reference produces for the same command.
inline std::string cmdText(const app::Command& c) {
  char b[160];
  using app::CmdType;
  switch (c.type) {
    case CmdType::SetRpm:        snprintf(b, sizeof b, "rpm %d", (int)c.u.val); return b;
    case CmdType::Start:         return "start";
    case CmdType::Stop:          return "stop";
    case CmdType::SetInvert:     snprintf(b, sizeof b, "invert %d", (int)c.u.val); return b;
    case CmdType::SelectBuiltin: snprintf(b, sizeof b, "selb %d", (int)c.u.val); return b;
    case CmdType::SelectNamed:   return std::string("seln ") + c.u.key;
    case CmdType::LoadDsl:       return std::string("load ") + (c.u.text ? c.u.text : "<null>");   // a null text is a counted mismatch, not a crash
    case CmdType::SetSweep:
      snprintf(b, sizeof b, "sweep %u %u %u %u", (unsigned)c.u.sweep.low_rpm,
               (unsigned)c.u.sweep.high_rpm, (unsigned)c.u.sweep.mode,
               (unsigned)c.u.sweep.interval_us);
      return b;
    case CmdType::CaptureStart:  snprintf(b, sizeof b, "capstart %d", (int)c.u.val); return b;
    case CmdType::CaptureStop:   return "capstop";
    case CmdType::SaveUser:
      return std::string("save name=") + c.u.save.name + " src=" +
             (c.u.save.src ? c.u.save.src : "null");
    case CmdType::Status:        return "status";
    case CmdType::DebugStall:    return "stall";
    case CmdType::DebugIsrCost:  return "isrcost";
    case CmdType::SaveSettings:  return "savesettings";
    case CmdType::ReadUserDsl:   return std::string("readdsl ") + c.u.read.name;
    case CmdType::DeleteUser:    return std::string("delete ") + c.u.name;
    case CmdType::SelectSaved:
    case CmdType::LoadStored:    break;   // text "?" as before cycle 20
    // cycle 20: never print a text that may be a password (D-W14); lengths only.
    case CmdType::NetJoin:
      snprintf(b, sizeof b, "netjoin ssid_len=%u pass_len=%u",
               (unsigned)(c.u.net.ssid ? strlen(c.u.net.ssid) : 0), (unsigned)(c.u.net.pass ? strlen(c.u.net.pass) : 0));
      return b;
    case CmdType::NetForget:     return "netforget";
    case CmdType::NetApPassNew:  return "netappassnew";
    case CmdType::NetApPassSet:
      snprintf(b, sizeof b, "netappassset len=%u", (unsigned)(c.u.text ? strlen(c.u.text) : 0));
      return b;
    case CmdType::NetScan:       return "netscan";
    case CmdType::LinkReport:    return "linkreport";
    case CmdType::NetScanReport: return "netscanreport";
    case CmdType::ProfilePut:    return "profileput";
    case CmdType::ProfileGet:    return "profileget";
    case CmdType::ProfileDelete: return "profiledelete";
    case CmdType::ProfileApply:  return "profileapply";
    case CmdType::PhaseSet:      return "phaseset";
    case CmdType::NetRetry:      return "netretry";
  }
  return "?";
}

struct Fake {
  rt::Scenario sc;
  rt::Result   r;
  uint32_t now = 0;
  size_t   next = 0;
  size_t   hi = 0;                  // first byte that has not arrived yet (only moves forward)
  uint32_t submit_attempts = 0, alloc_attempts = 0;
  bool     queue_full;
  bool     bad_emit = false;        // an emit whose bytes[n] was not '\0'
  bool     serial_open = true;
  // U5: the bytes read when each run of two or more characters was handed to dispatchText (the
  // terminating byte is peeked, not read, so this is its index in the input).
  const app::SerialSession* watched = nullptr;
  uint16_t seen_runs = 0;
  std::vector<uint32_t> run_pos;
  bool has_synth = false;
  std::vector<std::pair<uint32_t, uint32_t>> sleeps;   // (next, hi) at each payload-wait sleep
  void watch() {
    if (watched && watched->word_runs != seen_runs) { run_pos.push_back((uint32_t)next); seen_runs = watched->word_runs; }
  }
  app::Host     host;
  app::SerialIo io;

  explicit Fake(const rt::Scenario& s) : sc(s), queue_full(s.queue_full) {
    for (const rt::Arrival& a : sc.sched) if (a.synth) has_synth = true;
    host.ctx = this;
    host.submit = &Fake::submit;
    host.call = &Fake::call;
    host.textAlloc = &Fake::textAlloc;
    host.textFree = &Fake::textFree;
    host.readState = &Fake::readState;
    host.builtinCount = &Fake::builtinCount;
    host.resolveKey = &Fake::resolveKey;
    host.legacyPattern = &Fake::legacyPattern;
    host.emit = &Fake::emit;
    io.ctx = this;
    io.ready = &Fake::ready;
    io.available = &Fake::available;
    io.peek = &Fake::peek;
    io.read = &Fake::read;
    io.nowMs = &Fake::nowMs;
    io.sleepMs = &Fake::sleepMs;
  }

  // ---- Host ----
  static Fake* self(void* ctx) { return static_cast<Fake*>(ctx); }

  void countedFree(const void* p) {
    if (p) { ++r.frees; free(const_cast<void*>(p)); }
  }
  char* alloc(size_t bytes) {
    const uint32_t k = alloc_attempts++;
    if (k < sc.alloc_fail.size() && sc.alloc_fail[k]) return nullptr;
    ++r.allocs;
    return static_cast<char*>(malloc(bytes));
  }

  static bool submit(void* ctx, const app::Command& c, bool count_drop) {
    Fake* f = self(ctx);
    const uint32_t k = f->submit_attempts++;
    if (f->queue_full || (k < f->sc.submit_fail.size() && f->sc.submit_fail[k])) {
      if (count_drop) ++f->r.drops;
      return false;
    }
    f->r.cmds.push_back(cmdText(c));
    // The owner consumes the command and frees the text it owns.
    if (c.type == app::CmdType::LoadDsl) f->countedFree(c.u.text);
    if (c.type == app::CmdType::SaveUser) { f->countedFree(c.u.save.name); f->countedFree(c.u.save.src); }
    return true;
  }

  static bool call(void* ctx, const app::Command& c, app::CallResult* out) {
    Fake* f = self(ctx);
    out->status = app::CallStatus::Undelivered;
    out->text = nullptr;
    if (!f->sc.owner_started || f->sc.call_undelivered) return false;
    f->r.calls.push_back(cmdText(c));
    f->queue_full = false;                       // the owner made room
    out->status = app::CallStatus::Ok;
    switch (c.type) {
      case app::CmdType::ReadUserDsl: {
        auto it = f->sc.store.find(c.u.read.name);
        if (it == f->sc.store.end()) { out->status = app::CallStatus::NotFound; break; }
        // The adapter (AppHost) lends a 2,048-byte buffer; loadDsl cuts at cap-1 = 2047.
        std::string text = it->second.substr(0, 2047);
        char* p = f->alloc(text.size() + 1);
        if (!p) { out->status = app::CallStatus::NoMemory; break; }
        memcpy(p, text.c_str(), text.size() + 1);
        out->text = p;
        break;
      }
      case app::CmdType::DeleteUser:
        if (f->sc.store.erase(c.u.name) == 0) out->status = app::CallStatus::NotFound;
        break;
      case app::CmdType::SaveSettings:
        ++f->r.saves;
        break;
      default:
        break;
    }
    return true;
  }

  static char* textAlloc(void* ctx, size_t bytes) { return self(ctx)->alloc(bytes); }
  static void textFree(void* ctx, const char* p) { self(ctx)->countedFree(p); }

  static void readState(void* ctx, app::AppState* out) {
    memset(out, 0, sizeof *out);
    out->base_rpm = self(ctx)->sc.rpm;
    out->channel_mask = 0x01;
  }
  static size_t builtinCount(void*) { return PatternLibrary::builtinCount(); }
  static const char* resolveKey(void*, const char* key) {
    const PatternRef* p = PatternLibrary::findByKey(key);
    return p ? p->name_key : nullptr;
  }
  static bool legacyPattern(void*, size_t idx, app::PatternInfo* out) {
    const PatternRef* p = PatternLibrary::findByLegacyIndex(idx);
    if (!p) return false;
    const char* key = p->name_key ? p->name_key : "";
    const char* fr = PatternLibrary::friendlyName(p->name_key);
    out->key = key;
    out->label = fr ? fr : key;
    out->table = p->table;
    out->slot_count = p->slot_count;
    out->degrees = p->degrees;
    return true;
  }
  static void emit(void* ctx, const char* bytes, size_t n) {
    Fake* f = self(ctx);
    if (bytes[n] != '\0') f->bad_emit = true;
    f->r.out.append(bytes, n);
    ++f->r.emits;
  }

  // ---- SerialIo ----
  size_t arrived() {
    while (hi < sc.sched.size() && sc.sched[hi].at <= now) ++hi;
    return hi > next ? hi - next : 0;
  }
  static bool ready(void* ctx) { return self(ctx)->serial_open; }
  // Inserted (synthetic) bytes are read like any other but are not counted: a payload wait ('r' needs
  // 6 bytes, 'c' 21) must see the availability of the stream they were inserted into (U5 oracle).
  static int available(void* ctx) {
    Fake* f = self(ctx);
    f->watch();
    const size_t raw = f->arrived();
    if (!f->has_synth) return (int)raw;
    int n = 0;
    for (size_t i = f->next; i < f->next + raw; ++i) n += f->sc.sched[i].synth ? 0 : 1;
    return n;
  }
  static int peek(void* ctx) {
    Fake* f = self(ctx);
    return f->arrived() ? f->sc.sched[f->next].b : -1;
  }
  static int read(void* ctx) {
    Fake* f = self(ctx);
    return f->arrived() ? f->sc.sched[f->next++].b : -1;
  }
  static uint32_t nowMs(void* ctx) { return self(ctx)->now; }
  static void sleepMs(void* ctx, uint32_t ms) {
    Fake* f = self(ctx);
    f->arrived();
    f->sleeps.push_back({(uint32_t)f->next, (uint32_t)f->hi});
    f->now += ms;
  }

  rt::Result result(const app::SerialSession* s) {
    watch();
    r.time_ms = now;
    r.legacy_idx = s ? s->legacy_idx : 0;
    r.word_runs = s ? s->word_runs : 0;
    r.left.clear();
    for (size_t i = next; i < sc.sched.size(); ++i) r.left.push_back((char)sc.sched[i].b);
    r.store = sc.store;
    return r;
  }

  // Same drive rule as refw::runSerial: poll; advance the clock to the next arrival; stop when
  // the next byte is later than stop_ms or is readable but was left unread.
  int pump(app::SerialSession* s) {
    int handled = 0;
    for (int guard = 0; guard < 1000000; ++guard) {
      handled += app::serialPoll(s, io, host);
      if (next >= sc.sched.size()) break;
      const uint32_t at = sc.sched[next].at;
      if (at > sc.stop_ms) break;
      if (at <= now) break;
      now = at;
    }
    return handled;
  }
};

inline rt::Result runSerial(const rt::Scenario& sc, bool* bad_emit = nullptr) {
  Fake f(sc);
  app::SerialSession s;
  app::serialBegin(&s);
  s.legacy_runs = sc.legacy_runs;   // after serialBegin, which sets the shipped rule
  s.legacy_idx = 0;
  f.r.handled = f.pump(&s);
  if (bad_emit) *bad_emit = f.bad_emit;
  return f.result(&s);
}

// As runSerial, and reports where each run of two or more characters ended (U5).
inline rt::Result runSerialPos(const rt::Scenario& sc, std::vector<uint32_t>* pos,
                               std::vector<std::pair<uint32_t, uint32_t>>* sleeps = nullptr) {
  Fake f(sc);
  app::SerialSession s;
  app::serialBegin(&s);
  s.legacy_runs = sc.legacy_runs;
  s.legacy_idx = 0;
  f.watched = &s;
  f.r.handled = f.pump(&s);
  rt::Result r = f.result(&s);
  *pos = f.run_pos;
  if (sleeps) *sleeps = f.sleeps;
  return r;
}

inline rt::Result runJson(const rt::Scenario& sc, const char* line, bool* bad_emit = nullptr) {
  Fake f(sc);
  app::dispatchJson(line, f.host);
  if (bad_emit) *bad_emit = f.bad_emit;
  return f.result(nullptr);
}

}  // namespace fake
