#include "fake_bus.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace fakebus {
namespace {
World g_w;
std::vector<std::string> g_cmds;
long g_allocs = 0, g_frees = 0;
unsigned g_depth = 0;
std::vector<int32_t> g_held;

// Executor::setRpm: the owner's RPM is the request clamped to 100..6000.
void applyRpm(int32_t v) {
  if (v < 100) v = 100;
  if (v > 6000) v = 6000;
  g_w.state.base_rpm = (uint32_t)v;
}

std::string describe(const app::Command& c) {
  char b[200];
  using app::CmdType;
  switch (c.type) {
    case CmdType::SetRpm:        snprintf(b, sizeof b, "SetRpm %d", (int)c.u.val); break;
    case CmdType::Start:         snprintf(b, sizeof b, "Start"); break;
    case CmdType::Stop:          snprintf(b, sizeof b, "Stop"); break;
    case CmdType::SetInvert:     snprintf(b, sizeof b, "SetInvert %d", (int)c.u.val); break;
    case CmdType::SelectBuiltin: snprintf(b, sizeof b, "SelectBuiltin %d", (int)c.u.val); break;
    case CmdType::SelectNamed:   snprintf(b, sizeof b, "SelectNamed %s", c.u.key ? c.u.key : ""); break;
    case CmdType::LoadDsl:       snprintf(b, sizeof b, "LoadDsl"); break;
    case CmdType::SetSweep:      snprintf(b, sizeof b, "SetSweep %u %u %u %u", (unsigned)c.u.sweep.low_rpm,
                                          (unsigned)c.u.sweep.high_rpm, (unsigned)c.u.sweep.mode,
                                          (unsigned)c.u.sweep.interval_us); break;
    case CmdType::SelectSaved:   snprintf(b, sizeof b, "SelectSaved %s", c.u.text ? c.u.text : ""); break;
    case CmdType::LoadStored:    snprintf(b, sizeof b, "LoadStored %s", c.u.text ? c.u.text : ""); break;
    default:                     snprintf(b, sizeof b, "Cmd%d", (int)c.type); break;
  }
  return b;
}
}  // namespace

World& world() { return g_w; }

void reset() {
  memset(&g_w, 0, sizeof g_w);
  app::stateInit(&g_w.state);
  g_w.state.running = 1;
  g_w.state.base_rpm = 1500;
  app::notesInit(&g_w.notes);
  app::savedInit(&g_w.saved);
  app::storedInit(&g_w.stored);
  g_cmds.clear();
  g_depth = 0;
  g_held.clear();
}
void setQueueDepth(unsigned n) { g_depth = n; }
void drain() {
  for (int32_t v : g_held) applyRpm(v);
  g_held.clear();
}
std::vector<std::string>& commands() { return g_cmds; }
void clearCommands() { g_cmds.clear(); }
long textAllocs() { return g_allocs; }
long textFrees() { return g_frees; }
long textOutstanding() { return g_allocs - g_frees; }
}  // namespace fakebus

namespace app_bus {
bool submit(const app::Command& c, bool) {
  using app::CmdType;
  if (fakebus::g_w.queue_full) return false;
  if (c.type == CmdType::SetRpm && fakebus::g_depth > 0 && fakebus::g_held.size() >= fakebus::g_depth) return false;
  fakebus::g_cmds.push_back(fakebus::describe(c));
  if (c.type == CmdType::SetRpm) {
    if (fakebus::g_depth > 0) fakebus::g_held.push_back(c.u.val);
    else fakebus::applyRpm(c.u.val);
  }
  switch (c.type) {   // owned text is freed by the executor
    case CmdType::LoadDsl: case CmdType::SelectSaved: case CmdType::LoadStored:
      textFree(c.u.text); break;
    case CmdType::SaveUser: textFree(c.u.save.name); textFree(c.u.save.src); break;
    default: break;
  }
  return true;
}
bool call(const app::Command&, app::CallResult* out) {
  if (out) { out->status = app::CallStatus::Undelivered; out->text = nullptr; }
  return false;
}
char* textAlloc(size_t bytes) { ++fakebus::g_allocs; return (char*)malloc(bytes ? bytes : 1); }
void textFree(const char* p) { if (p) { ++fakebus::g_frees; free((void*)p); } }
void readState(app::AppState* out) { *out = fakebus::g_w.state; }
void readNotes(app::AppNotes* out) { *out = fakebus::g_w.notes; }
void readSaved(app::SavedList* out) { *out = fakebus::g_w.saved; }
void readStored(app::StoredList* out) { *out = fakebus::g_w.stored; }
void readLive(app::Live* out) { *out = fakebus::g_w.live; }
bool readActiveTable(uint32_t have_seq, app::TableInfo* info, uint8_t* dst, size_t cap) {
  *info = fakebus::g_w.table_info;
  if (!info->valid || info->seq == have_seq) return false;
  size_t n = info->slot_count < cap ? info->slot_count : cap;
  if (n > fakebus::kTableCap) n = fakebus::kTableCap;
  memcpy(dst, fakebus::g_w.table, n);
  return true;
}
}  // namespace app_bus
