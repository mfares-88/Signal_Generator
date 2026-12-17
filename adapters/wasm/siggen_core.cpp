// siggen_core.cpp - the WASM surface of the editor core (plan 18, section 6.6; contract
// contracts/editor/README.md section 4 and contracts/editor/wasm_abi.json). It holds the only state:
// one Session, 33 snapshots and the buffers. Every function takes and returns 32-bit integers;
// every range is checked on the 32-bit value before any narrowing. The file builds natively too
// (test/test_wasm_surface.cpp); a 32-bit address is a real pointer only in a 32-bit module, so the
// native build links without position-independent code.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "sig_codec/Crc32.h"
#include "sig_codec/ProfileJson.h"
#include "sig_codec/Record.h"
#include "sig_compile/Compile.h"
#include "sig_edit/Ops.h"
#include "sig_edit/Session.h"
#include "sig_edit/Tool.h"
#include "sig_edit/View.h"
#include "sig_model/EdgeEvent.h"
#include "sig_model/Profile.h"
#include "sig_model/Status.h"

namespace {

using sig::Profile;
using sig::Status;

constexpr uint32_t kIoBytes = 65536;
constexpr uint32_t kEdgeEntries = 32768;
constexpr uint32_t kEventEntries = 163840;
constexpr uint16_t kHistory = 33;
constexpr uint32_t kArgU8 = 255;
constexpr uint32_t kArgU16 = 65535;

alignas(4) uint8_t g_io[kIoBytes];
uint16_t g_edges[kEdgeEntries];
sig::EdgeEvent g_ev[kEventEntries];   // after sg_compile: packed as angle (LE), state, 0
Profile g_hist[kHistory];
Profile g_tmp;
sig::edit::Session g_s;
bool g_started = false;

uint32_t g_out_len = 0;
uint32_t g_edges_count = 0;
uint32_t g_edges_initial = 0;
uint32_t g_events_count = 0;
uint32_t g_events_crc = 0;
uint32_t g_min_gap = 0;
uint32_t g_vr = static_cast<uint32_t>(Status::BadArgument);
bool g_compiled = false;

uint32_t st(Status s) { return static_cast<uint32_t>(s); }
uint32_t bad() { return st(Status::BadArgument); }
uint32_t addr(const void* p) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)); }

void clearResults() {
  g_out_len = 0;
  g_edges_count = 0;
  g_edges_initial = 0;
  g_events_count = 0;
  g_events_crc = 0;
  g_min_gap = 0;
  g_vr = st(Status::BadArgument);
  g_compiled = false;
}

}  // namespace

extern "C" {

// ---- stateless: the same before and after sg_new --------------------------------------------

uint32_t sg_abi_version() { return 1; }
uint32_t sg_channels() { return sig::kChannels; }
uint32_t sg_io_ptr() { return addr(g_io); }
uint32_t sg_io_cap() { return kIoBytes; }
uint32_t sg_edges_ptr() { return addr(g_edges); }
uint32_t sg_events_ptr() { return addr(g_ev); }

uint32_t sg_status_name(uint32_t status) {
  // 255 is no status, so it names "Unknown"; so does every larger value.
  const uint32_t v = status > kArgU8 ? kArgU8 : status;
  return addr(sig::statusName(static_cast<Status>(static_cast<uint8_t>(v))));
}

uint32_t sg_domain_deg(uint32_t ch) {
  return ch > kArgU8 ? 0u : sig::edit::domainDegrees(static_cast<uint8_t>(ch));
}

uint32_t sg_snap(uint32_t ch, uint32_t raw, uint32_t snap) {
  const uint32_t capped = raw > 65536u ? 65536u : raw;
  if (ch > kArgU8 || snap > kArgU8) return capped;
  return sig::edit::snapUnits(static_cast<uint8_t>(ch), raw, static_cast<sig::edit::Snap>(snap));
}

uint32_t sg_units_from_mdeg(uint32_t ch, uint32_t mdeg) {
  return ch > kArgU8 ? 0u : sig::edit::unitsFromMilliDeg(static_cast<uint8_t>(ch), mdeg);
}

uint32_t sg_mdeg_from_units(uint32_t ch, uint32_t units) {
  return ch > kArgU8 ? 0u : sig::edit::milliDegFromUnits(static_cast<uint8_t>(ch), units);
}

// ---- session start --------------------------------------------------------------------------

uint32_t sg_new() {
  const Status s = sig::edit::sessionInit(&g_s, g_hist, kHistory);
  g_started = s == Status::Ok;
  clearResults();
  return st(s);
}

// ---- status results: BadArgument before sg_new ----------------------------------------------

uint32_t sg_load_json(uint32_t len) {
  if (!g_started) return bad();
  if (len > sig::kMaxProfileJsonInput) return st(Status::JsonTooLong);
  const Status s = sig::profileFromJson(reinterpret_cast<const char*>(g_io), len, &g_tmp);
  if (s != Status::Ok) return st(s);
  return st(sig::edit::sessionLoad(&g_s, g_tmp));
}

uint32_t sg_load_record(uint32_t len) {
  if (!g_started) return bad();
  if (len > kIoBytes) return st(Status::RecTooLong);
  const Status s = sig::decodeProfile(g_io, len, &g_tmp);
  if (s != Status::Ok) return st(s);
  return st(sig::edit::sessionLoad(&g_s, g_tmp));
}

uint32_t sg_save_json() {
  if (!g_started) return bad();
  size_t n = 0;
  const Status s = sig::profileToJson(g_s.work, reinterpret_cast<char*>(g_io), kIoBytes, &n);
  g_out_len = s == Status::Ok ? static_cast<uint32_t>(n) : 0u;
  return st(s);
}

uint32_t sg_save_record() {
  if (!g_started) return bad();
  size_t n = 0;
  const Status s = sig::encodeProfile(g_s.work, g_io, kIoBytes, &n);
  g_out_len = s == Status::Ok ? static_cast<uint32_t>(n) : 0u;
  return st(s);
}

uint32_t sg_op(uint32_t code, uint32_t ch, uint32_t index, uint32_t a, uint32_t b, uint32_t c, uint32_t text_len) {
  if (!g_started) return bad();
  if (code > kArgU8 || ch > kArgU8 || index > kArgU16 || text_len > kArgU16) return bad();
  sig::edit::Op op;
  memset(&op, 0, sizeof op);
  op.code = static_cast<sig::edit::OpCode>(code);
  op.ch = static_cast<uint8_t>(ch);
  op.index = static_cast<uint16_t>(index);
  op.a = a;
  op.b = b;
  op.c = c;
  op.text = reinterpret_cast<const char*>(g_io);
  op.text_len = static_cast<uint16_t>(text_len);
  return st(sig::edit::sessionDo(&g_s, op));
}

uint32_t sg_drag(uint32_t tool, uint32_t snap, uint32_t ch, uint32_t raw_down, uint32_t raw_up, uint32_t tolerance) {
  if (!g_started) return bad();
  if (tool > kArgU8 || snap > kArgU8 || ch > kArgU8) return bad();
  return st(sig::edit::sessionDrag(&g_s, static_cast<sig::edit::ToolId>(tool), static_cast<sig::edit::Snap>(snap),
                                   static_cast<uint8_t>(ch), raw_down, raw_up, tolerance));
}

uint32_t sg_domain_edges(uint32_t ch) {
  if (!g_started) return bad();
  g_edges_count = 0;
  g_edges_initial = 0;
  if (ch > kArgU8) return bad();
  size_t count = 0;
  bool initial = false;
  const Status s = sig::edit::domainEdges(g_s.work, static_cast<uint8_t>(ch), g_edges, kEdgeEntries, &count, &initial);
  if (s == Status::Ok) {
    g_edges_count = static_cast<uint32_t>(count);
    g_edges_initial = initial ? 1u : 0u;
  }
  return st(s);
}

uint32_t sg_compile() {
  if (!g_started) return bad();
  g_events_count = 0;
  g_events_crc = 0;
  g_min_gap = 0;
  g_vr = st(sig::edit::vrCheck(g_s.work, g_ev, kEventEntries));
  g_compiled = true;
  sig::CompileInfo info;
  info.count = 0;
  info.cycle_deg = 0;
  const Status s = sig::compileProfile(g_s.work, sig::CompileOptions(), g_ev, kEventEntries, &info);
  if (s != Status::Ok) return st(s);
  const uint32_t n = static_cast<uint32_t>(info.count);
  uint32_t gap = 65536;
  if (n >= 2) {
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t next = i + 1 < n ? g_ev[i + 1].angle : static_cast<uint32_t>(g_ev[0].angle) + 65536u;
      const uint32_t d = next - g_ev[i].angle;
      if (d < gap) gap = d;
    }
  }
  uint8_t* bytes = reinterpret_cast<uint8_t*>(g_ev);
  for (uint32_t i = 0; i < n; ++i) {   // in place: slot i is read before it is written
    const uint16_t angle = g_ev[i].angle;
    const uint8_t state = g_ev[i].state;
    bytes[4 * i + 0] = static_cast<uint8_t>(angle & 0xFFu);
    bytes[4 * i + 1] = static_cast<uint8_t>(angle >> 8);
    bytes[4 * i + 2] = state;
    bytes[4 * i + 3] = 0;
  }
  g_events_count = n;
  g_events_crc = sig::crc32(bytes, static_cast<size_t>(n) * 4u);
  g_min_gap = gap;
  return st(Status::Ok);
}

uint32_t sg_vr_check() { return g_started && g_compiled ? g_vr : bad(); }

// ---- 0 / 1 and counters: 0 before sg_new ----------------------------------------------------

uint32_t sg_undo() { return g_started && sig::edit::sessionUndo(&g_s) ? 1u : 0u; }
uint32_t sg_redo() { return g_started && sig::edit::sessionRedo(&g_s) ? 1u : 0u; }
uint32_t sg_can_undo() { return g_started && sig::edit::sessionCanUndo(g_s) ? 1u : 0u; }
uint32_t sg_can_redo() { return g_started && sig::edit::sessionCanRedo(g_s) ? 1u : 0u; }
uint32_t sg_revision() { return g_started ? g_s.revision : 0u; }
uint32_t sg_cycle_deg() { return g_started ? sig::cycleDegrees(g_s.work) : 0u; }
uint32_t sg_out_len() { return g_started ? g_out_len : 0u; }

uint32_t sg_text_get(uint32_t which) {
  if (!g_started || which > 2) return 0;
  const char* t = which == 0 ? g_s.work.key : which == 1 ? g_s.work.name : g_s.work.tags;
  const uint32_t n = static_cast<uint32_t>(strlen(t));
  memcpy(g_io, t, n);
  return n;
}

uint32_t sg_edges_count() { return g_started ? g_edges_count : 0u; }
uint32_t sg_edges_initial() { return g_started ? g_edges_initial : 0u; }
uint32_t sg_events_count() { return g_started ? g_events_count : 0u; }
uint32_t sg_events_crc() { return g_started ? g_events_crc : 0u; }
uint32_t sg_min_gap() { return g_started ? g_min_gap : 0u; }

uint32_t sg_fine_mask() {
  if (!g_started) return 0;
  uint32_t m = 0;
  for (uint8_t ch = 0; ch < sig::kChannels; ++ch)
    if (sig::edit::windowsTooFine(g_s.work, ch)) m |= 1u << ch;
  return m;
}

// ---- values, -1 = none ----------------------------------------------------------------------

int32_t sg_ch_get(uint32_t ch, uint32_t field) {
  if (!g_started || ch >= static_cast<uint32_t>(sig::kChannels) || field > 10) return -1;
  const sig::Channel& c = g_s.work.ch[ch];
  if (!c.enabled) return field == 0 ? 0 : -1;
  switch (field) {
    case 0: return 1;
    case 1: return static_cast<int32_t>(c.mode);
    case 2: return static_cast<int32_t>(c.sensor.type);
    case 3: return static_cast<int32_t>(c.sensor.polarity);
    case 4: return c.invert ? 1 : 0;
    case 5: return c.initial_high ? 1 : 0;
    case 6: return c.phase;
    case 7: return c.teeth;
    case 8: return c.duty_num;
    case 9: return c.duty_den;
    default: return c.word_count;
  }
}

int32_t sg_run_type(uint32_t ch, uint32_t i) {
  if (!g_started || ch >= static_cast<uint32_t>(sig::kChannels)) return -1;
  const sig::Channel& c = g_s.work.ch[ch];
  if (!c.enabled || c.mode != sig::Mode::Missing || i >= c.word_count) return -1;
  return sig::runTypeBits(sig::channelWords(g_s.work, static_cast<int>(ch))[i]);
}

int32_t sg_run_count(uint32_t ch, uint32_t i) {
  if (!g_started || ch >= static_cast<uint32_t>(sig::kChannels)) return -1;
  const sig::Channel& c = g_s.work.ch[ch];
  if (!c.enabled || c.mode != sig::Mode::Missing || i >= c.word_count) return -1;
  return sig::runCount(sig::channelWords(g_s.work, static_cast<int>(ch))[i]);
}

int32_t sg_edge(uint32_t ch, uint32_t i) {
  if (!g_started || ch >= static_cast<uint32_t>(sig::kChannels)) return -1;
  const sig::Channel& c = g_s.work.ch[ch];
  if (!c.enabled || c.mode != sig::Mode::Windows || i >= c.word_count) return -1;
  return sig::channelWords(g_s.work, static_cast<int>(ch))[i];
}

int32_t sg_hit_edge(uint32_t ch, uint32_t raw, uint32_t tol) {
  if (!g_started || ch > kArgU8) return -1;
  return sig::edit::hitEdge(g_s.work, static_cast<uint8_t>(ch), raw, tol);
}

}  // extern "C"
