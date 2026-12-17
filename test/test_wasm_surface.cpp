// test_wasm_surface.cpp - native proof of the WASM surface (cycle 18, G3): the adapter
// adapters/wasm/siggen_core.cpp, compiled natively, answers every row of the two fixtures like the
// reference does. Same rows, same rules as tools/wasm/run_fixtures.mjs, which runs them through the
// real module. The adapter is declared here by hand (extern "C"), as a page would see it.
// Build (repo root): g++ -std=c++17 -Wall -Wextra -O1 -g -fsanitize=address,undefined
//   -fno-sanitize-recover=all -fno-pie -no-pie -Icore -Itest test/test_wasm_surface.cpp
//   adapters/wasm/siggen_core.cpp <core sources>
// -no-pie keeps every static object below 4 GiB, so the 32-bit addresses of the surface are real
// pointers here (a wasm32 address is always 32 bits). Usage: test_wasm_surface (no arguments).
// Expected values come from the fixtures, produced only by contracts/editor/reference_edit.py.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "sig_codec/Crc32.h"
#include "sig_json_fixture.h"
#include "sig_test_util.h"

extern "C" {
uint32_t sg_abi_version();
uint32_t sg_channels();
uint32_t sg_io_ptr();
uint32_t sg_io_cap();
uint32_t sg_status_name(uint32_t status);
uint32_t sg_domain_deg(uint32_t ch);
uint32_t sg_snap(uint32_t ch, uint32_t raw, uint32_t snap);
uint32_t sg_units_from_mdeg(uint32_t ch, uint32_t mdeg);
uint32_t sg_mdeg_from_units(uint32_t ch, uint32_t units);
uint32_t sg_edges_ptr();
uint32_t sg_events_ptr();
uint32_t sg_new();
uint32_t sg_load_json(uint32_t len);
uint32_t sg_load_record(uint32_t len);
uint32_t sg_save_json();
uint32_t sg_save_record();
uint32_t sg_op(uint32_t code, uint32_t ch, uint32_t index, uint32_t a, uint32_t b, uint32_t c, uint32_t text_len);
uint32_t sg_drag(uint32_t tool, uint32_t snap, uint32_t ch, uint32_t raw_down, uint32_t raw_up, uint32_t tolerance);
uint32_t sg_domain_edges(uint32_t ch);
uint32_t sg_compile();
uint32_t sg_vr_check();
uint32_t sg_undo();
uint32_t sg_redo();
uint32_t sg_can_undo();
uint32_t sg_can_redo();
uint32_t sg_revision();
uint32_t sg_cycle_deg();
uint32_t sg_out_len();
uint32_t sg_text_get(uint32_t which);
uint32_t sg_edges_count();
uint32_t sg_edges_initial();
uint32_t sg_events_count();
uint32_t sg_events_crc();
uint32_t sg_min_gap();
uint32_t sg_fine_mask();
int32_t sg_ch_get(uint32_t ch, uint32_t field);
int32_t sg_run_type(uint32_t ch, uint32_t i);
int32_t sg_run_count(uint32_t ch, uint32_t i);
int32_t sg_edge(uint32_t ch, uint32_t i);
int32_t sg_hit_edge(uint32_t ch, uint32_t raw, uint32_t tol);
}

using namespace sigtest;

static const char* kEdit = "contracts/fixtures/edit_ops/edit_ops.json";
static const char* kJson = "contracts/fixtures/profile_json/profile_json.json";

static uint8_t* mem(uint32_t addr) { return reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(addr)); }
static uint8_t* io() { return mem(sg_io_ptr()); }

static std::string toHex(const uint8_t* b, size_t n) {
  static const char* d = "0123456789abcdef";
  std::string s;
  for (size_t i = 0; i < n; ++i) { s.push_back(d[b[i] >> 4]); s.push_back(d[b[i] & 15]); }
  return s;
}
static std::string hex8(uint32_t v) {
  char b[16];
  snprintf(b, sizeof b, "%08x", v);
  return b;
}
static bool unhex(const std::string& h, std::vector<uint8_t>* out) { return sigjson::hexDecode(h, out); }

static std::string str(const std::string& row, const char* key) {
  std::string s;
  if (!lineString(row, key, &s)) { CHECK(false && "missing string member"); }
  return s;
}
static long long num(const std::string& row, const char* key) {
  long long v = 0;
  if (!lineInt(row, key, &v)) { CHECK(false && "missing integer member"); }
  return v;
}

// Loader rule: nothing is copied when the data is longer than the buffer; the true length is passed.
static void putIo(const std::vector<uint8_t>& b) {
  if (b.size() <= sg_io_cap() && !b.empty()) memcpy(io(), b.data(), b.size());
}
static uint32_t loadRecordHex(const std::string& hex) {
  std::vector<uint8_t> b;
  if (!unhex(hex, &b)) { CHECK(false && "bad record hex"); return 0xFFFFFFFFu; }
  putIo(b);
  return sg_load_record(uint32_t(b.size()));
}
static std::string savedRecordHex(uint32_t* st) {
  *st = sg_save_record();
  return *st == 0 ? toHex(io(), sg_out_len()) : std::string();
}
static std::string nameOf(uint32_t status) { return reinterpret_cast<const char*>(mem(sg_status_name(status))); }

static bool readLines(const char* path, std::vector<std::string>* out) {
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  std::string cur;
  int c;
  while ((c = fgetc(f)) != EOF) {
    if (c == '\n') { out->push_back(cur); cur.clear(); }
    else cur.push_back(char(c));
  }
  if (!cur.empty()) out->push_back(cur);
  fclose(f);
  return true;
}

static std::vector<std::string> g_edit, g_json;
static int g_ops, g_drags, g_sessions, g_views, g_pre, g_range, g_golden, g_accept, g_reject;

static std::vector<long long> argsOf(const std::string& row) {
  std::vector<long long> v;
  const size_t at = row.find("\"args\": [");
  if (at == std::string::npos) { CHECK(false && "no args"); return v; }
  size_t i = at + 9;
  while (i < row.size() && row[i] != ']') {
    while (i < row.size() && (row[i] == ' ' || row[i] == ',')) ++i;
    if (row[i] == ']') break;
    long long x = 0; bool neg = false;
    if (row[i] == '-') { neg = true; ++i; }
    for (; i < row.size() && row[i] >= '0' && row[i] <= '9'; ++i) x = x * 10 + (row[i] - '0');
    v.push_back(neg ? -x : x);
  }
  return v;
}

// One call by name; the result as a signed 64-bit number (u32 results are zero-extended).
static bool callByName(const std::string& fn, const std::vector<long long>& a, long long* r) {
  auto u = [&](size_t i) { return i < a.size() ? uint32_t(a[i]) : 0u; };
#define U0(N) if (fn == #N) { *r = N(); return true; }
#define U1(N) if (fn == #N) { *r = N(u(0)); return true; }
#define U2(N) if (fn == #N) { *r = N(u(0), u(1)); return true; }
#define U3(N) if (fn == #N) { *r = N(u(0), u(1), u(2)); return true; }
  U0(sg_abi_version) U0(sg_channels) U0(sg_io_cap) U1(sg_status_name) U1(sg_domain_deg) U3(sg_snap)
  U2(sg_units_from_mdeg) U2(sg_mdeg_from_units) U0(sg_revision) U0(sg_can_undo) U0(sg_can_redo)
  U0(sg_undo) U0(sg_redo) U0(sg_cycle_deg) U0(sg_out_len) U0(sg_edges_count) U0(sg_edges_initial)
  U0(sg_events_count) U0(sg_events_crc) U0(sg_min_gap) U0(sg_fine_mask) U1(sg_text_get)
  U1(sg_load_json) U1(sg_load_record) U0(sg_save_json) U0(sg_save_record) U1(sg_domain_edges)
  U0(sg_compile) U0(sg_vr_check) U2(sg_ch_get) U2(sg_run_type) U2(sg_run_count) U2(sg_edge) U3(sg_hit_edge)
  if (fn == "sg_op") { *r = sg_op(u(0), u(1), u(2), u(3), u(4), u(5), u(6)); return true; }
  if (fn == "sg_drag") { *r = sg_drag(u(0), u(1), u(2), u(3), u(4), u(5)); return true; }
#undef U0
#undef U1
#undef U2
#undef U3
  return false;
}

static bool isSigned(const std::string& fn) {
  return fn == "sg_ch_get" || fn == "sg_run_type" || fn == "sg_run_count" || fn == "sg_edge" || fn == "sg_hit_edge";
}

// A row of `pre` or `range`: call, compare the result as declared, compare the text.
static void surfaceRow(const std::string& row, bool range) {
  const std::string fn = str(row, "fn");
  const std::vector<long long> a = argsOf(row);
  const long long want = num(row, "result");
  const std::string text = str(row, "text");
  long long got = 0;
  if (!callByName(fn, a, &got)) { printf("FAIL unknown function %s\n", fn.c_str()); CHECK(false); return; }
  if (fn == "sg_status_name") {
    CHECK(nameOf(uint32_t(a[0])) == text);
    return;
  }
  if (isSigned(fn)) got = int32_t(uint32_t(got));
  if (got != want) printf("  row %s result %lld want %lld\n", fn.c_str(), got, want);
  CHECK_EQ(got, want);
  if (fn == "sg_text_get") {
    CHECK_EQ(got, (long long)text.size());
    CHECK(std::string(reinterpret_cast<char*>(io()), size_t(got)) == text);
  }
  if (range) CHECK_EQ(sg_revision(), (uint32_t)num(row, "revision"));
}

static void testOps() {
  for (const std::string& row : g_edit) {
    if (row.find("{\"section\": \"ops\"") == std::string::npos) continue;
    ++g_ops;
    std::vector<uint8_t> text;
    CHECK(unhex(str(row, "text_hex"), &text));
    CHECK_EQ(sg_new(), 0);
    CHECK_EQ(loadRecordHex(str(row, "in")), 0);
    putIo(text);
    const uint32_t st = sg_op(uint32_t(num(row, "code")), uint32_t(num(row, "ch")), uint32_t(num(row, "index")),
                              uint32_t(num(row, "a")), uint32_t(num(row, "b")), uint32_t(num(row, "c")),
                              uint32_t(text.size()));
    if ((long long)(st) != num(row, "status")) printf("  ops row %s status %u want %lld\n", str(row, "name").c_str(), st, num(row, "status"));
    CHECK_EQ(st, num(row, "status"));
    CHECK(nameOf(st) == str(row, "status_name"));
    uint32_t sv;
    CHECK(savedRecordHex(&sv) == str(row, "out"));
    CHECK_EQ(sv, 0);
  }
}

static void testDrags() {
  for (const std::string& row : g_edit) {
    if (row.find("{\"section\": \"drags\"") == std::string::npos) continue;
    ++g_drags;
    CHECK_EQ(sg_new(), 0);
    CHECK_EQ(loadRecordHex(str(row, "in")), 0);
    const uint32_t st = sg_drag(uint32_t(num(row, "tool")), uint32_t(num(row, "snap")), uint32_t(num(row, "ch")),
                                uint32_t(num(row, "down")), uint32_t(num(row, "up")), uint32_t(num(row, "tol")));
    if ((long long)(st) != num(row, "status")) printf("  drag row %s status %u want %lld\n", str(row, "name").c_str(), st, num(row, "status"));
    CHECK_EQ(st, num(row, "status"));
    CHECK(nameOf(st) == str(row, "status_name"));
    uint32_t sv;
    CHECK(savedRecordHex(&sv) == str(row, "out"));
    CHECK_EQ(sg_can_undo(), num(row, "can_undo"));
  }
}

static void testSessions() {
  for (const std::string& row : g_edit) {
    if (row.find("{\"section\": \"sessions\"") == std::string::npos) continue;
    ++g_sessions;
    const size_t stepsAt = row.find("\"steps\": [");
    CHECK(stepsAt != std::string::npos);
    const std::string head = row.substr(0, stepsAt);
    CHECK_EQ(sg_new(), 0);
    CHECK_EQ(loadRecordHex(str(head, "in")), 0);
    CHECK_EQ(sg_revision(), 2);
    std::vector<size_t> starts;
    for (size_t p = row.find("{\"do\": \"", stepsAt); p != std::string::npos; p = row.find("{\"do\": \"", p + 1)) starts.push_back(p);
    CHECK(starts.size() >= 4);
    for (size_t k = 0; k < starts.size(); ++k) {
      const std::string step = row.substr(starts[k], (k + 1 < starts.size() ? starts[k + 1] : row.size()) - starts[k]);
      const std::string d = str(step, "do");
      uint32_t ok = 0;
      if (d == "op") {
        std::vector<uint8_t> text;
        CHECK(unhex(str(step, "text_hex"), &text));
        putIo(text);
        const uint32_t st = sg_op(uint32_t(num(step, "code")), uint32_t(num(step, "ch")), uint32_t(num(step, "index")),
                                  uint32_t(num(step, "a")), uint32_t(num(step, "b")), uint32_t(num(step, "c")),
                                  uint32_t(text.size()));
        CHECK_EQ(st, num(step, "status"));
        ok = st == 0;
      } else if (d == "undo") {
        ok = sg_undo();
      } else if (d == "redo") {
        ok = sg_redo();
      } else {
        CHECK(false && "unknown step");
      }
      CHECK_EQ(ok, num(step, "ok"));
      uint32_t sv;
      CHECK(savedRecordHex(&sv) == str(step, "rec"));
      CHECK_EQ(sg_can_undo(), num(step, "can_undo"));
      CHECK_EQ(sg_can_redo(), num(step, "can_redo"));
      CHECK_EQ(sg_revision(), num(step, "revision"));
    }
  }
}

static void testViews() {
  for (const std::string& row : g_edit) {
    if (row.find("{\"section\": \"views\"") == std::string::npos) continue;
    ++g_views;
    const std::string fn = str(row, "fn"), in = str(row, "in");
    const uint32_t ch = uint32_t(num(row, "ch")), a = uint32_t(num(row, "a")), b = uint32_t(num(row, "b"));
    const long long want = num(row, "result");
    CHECK_EQ(sg_new(), 0);
    if (!in.empty()) CHECK_EQ(loadRecordHex(in), 0);
    long long got = -12345;
    if (fn == "domainDegrees") got = sg_domain_deg(ch);
    else if (fn == "snapUnits") got = sg_snap(ch, a, b);
    else if (fn == "unitsFromMilliDeg") got = sg_units_from_mdeg(ch, a);
    else if (fn == "milliDegFromUnits") got = sg_mdeg_from_units(ch, a);
    else if (fn == "hitEdge") got = sg_hit_edge(ch, a, b);
    else if (fn == "windowsTooFine") got = ch < 32 ? (sg_fine_mask() >> ch) & 1u : 0;
    else if (fn == "vrCheck") { sg_compile(); got = sg_vr_check(); }
    else if (fn == "domainEdges") {
      got = sg_domain_edges(ch);
      if (got == 0) {
        CHECK_EQ(sg_edges_count(), num(row, "count"));
        CHECK_EQ(sg_edges_initial(), num(row, "initial"));
        CHECK(hex8(sig::crc32(mem(sg_edges_ptr()), size_t(sg_edges_count()) * 2)) == str(row, "crc"));
      } else {
        CHECK_EQ(sg_edges_count(), 0);
        CHECK_EQ(sg_edges_initial(), 0);
      }
    } else { printf("FAIL unknown view %s\n", fn.c_str()); CHECK(false); }
    if (got != want) printf("  view %s result %lld want %lld\n", str(row, "name").c_str(), got, want);
    CHECK_EQ(got, want);
  }
}

static void testPreAndRange() {
  // `pre` first, on one fresh instance, before any sg_new: the order is part of the contract (A15).
  for (const std::string& row : g_edit) {
    if (row.find("{\"section\": \"pre\"") == std::string::npos) continue;
    ++g_pre;
    surfaceRow(row, false);
  }
  for (const std::string& row : g_edit) {
    if (row.find("{\"section\": \"range\"") == std::string::npos) continue;
    ++g_range;
    CHECK_EQ(sg_new(), 0);
    surfaceRow(row, true);
  }
}

static void summaryCheck(const std::string& row) {
  const uint32_t vr = sg_vr_check();
  char b[200];
  snprintf(b, sizeof b, "cycle=%u events=%u crc=%s mingap=%u vr=%s fine=%u", sg_cycle_deg(), sg_events_count(),
           hex8(sg_events_crc()).c_str(), sg_min_gap(), nameOf(vr).c_str(), sg_fine_mask());
  CHECK(std::string(b) == str(row, "summary"));
}

static void testJson() {
  for (const std::string& row : g_json) {
    const bool gold = row.find("{\"section\": \"golden\"") != std::string::npos;
    const bool acc = row.find("{\"section\": \"accept\"") != std::string::npos;
    const bool rej = row.find("{\"section\": \"reject\"") != std::string::npos;
    if (!gold && !acc && !rej) continue;
    std::vector<uint8_t> js;
    CHECK(unhex(str(row, "json_hex"), &js));
    CHECK_EQ(sg_new(), 0);
    if (gold) {
      ++g_golden;
      CHECK_EQ(loadRecordHex(str(row, "record_hex")), 0);
      CHECK_EQ(sg_save_json(), 0);
      CHECK(std::string(reinterpret_cast<char*>(io()), sg_out_len()) == std::string(js.begin(), js.end()));
      putIo(js);
      CHECK_EQ(sg_load_json(uint32_t(js.size())), 0);
      uint32_t sv;
      CHECK(savedRecordHex(&sv) == str(row, "record_hex"));
      CHECK_EQ(sg_compile(), 0);
      CHECK_EQ(sg_cycle_deg(), num(row, "cycle_deg"));
      CHECK_EQ(sg_events_count(), num(row, "events"));
      CHECK(hex8(sg_events_crc()) == str(row, "events_crc"));
      CHECK_EQ(sg_min_gap(), num(row, "min_gap"));
      CHECK_EQ(sg_vr_check(), num(row, "vr"));
      CHECK(nameOf(sg_vr_check()) == str(row, "vr_name"));
      CHECK_EQ(sg_fine_mask(), num(row, "fine"));
      summaryCheck(row);
    } else if (acc) {
      ++g_accept;
      putIo(js);
      CHECK_EQ(sg_load_json(uint32_t(js.size())), 0);
      uint32_t sv;
      CHECK(savedRecordHex(&sv) == str(row, "record_hex"));
    } else {
      ++g_reject;
      uint32_t before;
      const std::string def = savedRecordHex(&before);
      putIo(js);
      const uint32_t st = sg_load_json(uint32_t(js.size()));
      if ((long long)(st) != num(row, "status")) printf("  reject %s status %u want %lld\n", str(row, "name").c_str(), st, num(row, "status"));
      CHECK_EQ(st, num(row, "status"));
      CHECK(nameOf(st) == str(row, "status_name"));
      CHECK_EQ(sg_revision(), 1);
      uint32_t after;
      CHECK(savedRecordHex(&after) == def);
    }
  }
}

int main() {
  CHECK(readLines(kEdit, &g_edit));
  CHECK(readLines(kJson, &g_json));
  CHECK(g_edit.size() > 400 && g_json.size() > 190);
  // The addresses of this build are real pointers: the default profile's key appears at io_ptr.
  testPreAndRange();
  CHECK_EQ(sg_new(), 0);
  CHECK_EQ(sg_text_get(0), 8);
  CHECK(memcmp(io(), "untitled", 8) == 0);
  testOps();
  testDrags();
  testSessions();
  testViews();
  testJson();
  // Minimum row counts of the plan (C1.8): a fixture that lost rows cannot pass.
  CHECK(g_ops >= 130 && g_drags >= 28 && g_sessions >= 6 && g_views >= 40);
  CHECK(g_pre >= 12 && g_range >= 12);
  CHECK(g_golden >= 19 && g_accept >= 10 && g_reject >= 60);
  const int rc = finish("test_wasm_surface");
  printf("wasm_surface: ops=%d drags=%d sessions=%d views=%d surface=%d json=%d failures=%d\n", g_ops, g_drags,
         g_sessions, g_views, g_pre + g_range, g_golden + g_accept + g_reject, failures());
  return rc;
}
