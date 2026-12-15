// test_sig_table_events.cpp - host test for core/sig_compile/Events (cycle 13, G3).
// Build (repo root): g++ -std=c++17 -Wall -Wextra -O2 -Icore test/test_sig_table_events.cpp
//   core/sig_codec/Crc32.cpp core/sig_compile/Events.cpp
// Usage: test_sig_table_events [--tables <path>] [--events <path>]
//   defaults: the committed builtin_tables.json and builtin_events.json (run from the repo root).
// There is no write mode: the fixtures are produced only by contracts/signal_model/reference_model.py.

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "sig_codec/Crc32.h"
#include "sig_compile/Events.h"
#include "sig_model/Angle.h"
#include "sig_model/EdgeEvent.h"
#include "sig_test_util.h"

using namespace sig;
using namespace sigtest;

static const char* kDefaultTables = "contracts/fixtures/builtin_tables/builtin_tables.json";
static const char* kDefaultEvents = "contracts/fixtures/builtin_events/builtin_events.json";

typedef std::vector<EdgeEvent> EvList;
typedef std::vector<uint8_t> Bytes;

static int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
static bool hexDecode(const std::string& s, Bytes* out) {
  out->clear();
  if (s.size() % 2) return false;
  for (size_t i = 0; i < s.size(); i += 2) {
    const int a = hexVal(s[i]), b = hexVal(s[i + 1]);
    if (a < 0 || b < 0) return false;
    out->push_back(uint8_t(a * 16 + b));
  }
  return true;
}
static uint32_t parseHex32(const std::string& s) {
  uint32_t v = 0;
  for (size_t i = 0; i < s.size(); ++i) v = v * 16 + uint32_t(hexVal(s[i]));
  return v;
}
static bool readLines(const char* path, std::vector<std::string>* lines) {
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  std::string cur;
  int c;
  while ((c = fgetc(f)) != EOF) {
    if (c == '\n') { lines->push_back(cur); cur.clear(); }
    else if (c != '\r') cur.push_back(char(c));
  }
  if (!cur.empty()) lines->push_back(cur);
  fclose(f);
  return true;
}

static Bytes eventBytes(const EvList& ev) {
  Bytes b;
  for (size_t i = 0; i < ev.size(); ++i) {
    b.push_back(uint8_t(ev[i].angle & 0xFF));
    b.push_back(uint8_t(ev[i].angle >> 8));
    b.push_back(ev[i].state);
    b.push_back(ev[i].rsvd);
  }
  return b;
}
static EvList eventsFromBytes(const Bytes& b) {
  EvList ev;
  for (size_t i = 0; i + 3 < b.size(); i += 4) {
    EdgeEvent e;
    e.angle = uint16_t(b[i] | (b[i + 1] << 8));
    e.state = b[i + 2];
    e.rsvd = b[i + 3];
    ev.push_back(e);
  }
  return ev;
}
static bool sameEvents(const EvList& a, const EvList& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (a[i].angle != b[i].angle || a[i].state != b[i].state || a[i].rsvd != b[i].rsvd) return false;
  return true;
}
static EdgeEvent mk(uint16_t angle, uint8_t state, uint8_t rsvd = 0) {
  EdgeEvent e;
  e.angle = angle;
  e.state = state;
  e.rsvd = rsvd;
  return e;
}

struct Table {
  std::string name;
  uint32_t slots = 0;
  uint32_t mask = 0;
  uint32_t crc = 0;
  Bytes bytes;
};
struct EvFix {
  std::string name;
  uint32_t count = 0;
  uint32_t crc = 0;
  EvList ev;
};

// Number of cyclic level changes counted directly on the table.
static size_t directChanges(const Bytes& t) {
  size_t n = 0;
  const size_t N = t.size();
  for (size_t i = 0; i < N; ++i)
    if (t[i] != t[(i + N - 1) % N]) ++n;
  return n;
}

static EvList toEvents(const Bytes& t, Status* st = nullptr) {
  EvList ev(t.size() + 1);
  size_t n = 0;
  const Status s = tableToEvents(t.data(), uint32_t(t.size()), ev.data(), ev.size(), &n);
  if (st) *st = s;
  ev.resize(s == Status::Ok ? n : 0);
  return ev;
}
static Bytes raster(const EvList& ev, uint32_t slots, Status* st = nullptr) {
  Bytes t(slots, 0xAA);
  const Status s = eventsToTable(ev.data(), ev.size(), slots, t.data());
  if (st) *st = s;
  return t;
}

// Rotate one line of a table later by k slots; the other lines stay.
static Bytes rotateLine(const Bytes& t, uint8_t lineBit, uint32_t k) {
  const size_t N = t.size();
  Bytes r(N);
  for (size_t j = 0; j < N; ++j) {
    const uint8_t src = t[(j + N - (k % N)) % N];
    r[j] = uint8_t((t[j] & ~lineBit) | (src & lineBit));
  }
  return r;
}

static bool loadTables(const char* path, std::vector<Table>* out) {
  std::vector<std::string> lines;
  if (!readLines(path, &lines)) return false;
  for (size_t i = 0; i < lines.size(); ++i) {
    long long li, sc, cm;
    std::string nk, crc, hex;
    if (!lineInt(lines[i], "legacy_index", &li)) continue;
    if (!lineString(lines[i], "name_key", &nk) || !lineInt(lines[i], "slot_count", &sc) ||
        !lineInt(lines[i], "channel_mask", &cm) || !lineString(lines[i], "crc32", &crc) ||
        !lineString(lines[i], "table_hex", &hex))
      return false;
    Table t;
    t.name = nk;
    t.slots = uint32_t(sc);
    t.mask = uint32_t(cm);
    t.crc = parseHex32(crc);
    if (!hexDecode(hex, &t.bytes)) return false;
    out->push_back(t);
  }
  return true;
}
static bool loadEvents(const char* path, std::vector<EvFix>* out, long long* total) {
  std::vector<std::string> lines;
  if (!readLines(path, &lines)) return false;
  *total = -1;
  for (size_t i = 0; i < lines.size(); ++i) {
    long long v;
    if (lines[i].find("\"total_events\"") != std::string::npos && lineInt(lines[i], "total_events", &v)) *total = v;
    long long li, ec;
    std::string nk, crc, hex;
    if (!lineInt(lines[i], "legacy_index", &li)) continue;
    if (!lineString(lines[i], "name_key", &nk) || !lineInt(lines[i], "event_count", &ec) ||
        !lineString(lines[i], "crc32", &crc) || !lineString(lines[i], "events_hex", &hex))
      return false;
    EvFix f;
    f.name = nk;
    f.count = uint32_t(ec);
    f.crc = parseHex32(crc);
    Bytes b;
    if (!hexDecode(hex, &b)) return false;
    f.ev = eventsFromBytes(b);
    out->push_back(f);
  }
  return true;
}

static void failName(int line, const char* what, const std::string& name) {
  ++checks();
  std::string s = std::string(what) + " [" + name + "]";
  fail(__FILE__, line, s.c_str());
}
#define NCHECK(cond, what, name) do { ++checks(); if (!(cond)) failName(__LINE__, what, name); } while (0)

// ---------------------------------------------------------------------------------------------
static void testBuiltins(const std::vector<Table>& tabs, const std::vector<EvFix>& fix, long long fixTotal) {
  CHECK_EQ(tabs.size(), 64);
  CHECK_EQ(fix.size(), 64);
  CHECK_EQ(fixTotal, 6100);
  uint64_t slotTotal = 0, evTotal = 0;
  size_t exact = 0;
  for (size_t ti = 0; ti < tabs.size(); ++ti) {
    const Table& t = tabs[ti];
    const std::string& nm = t.name;
    NCHECK(t.bytes.size() == t.slots, "table_hex length equals slot_count", nm);
    slotTotal += t.slots;
    // T0: the core CRC against the value produced by zlib.
    NCHECK(crc32(t.bytes.data(), t.bytes.size()) == t.crc, "T0 table CRC", nm);

    Status st;
    const EvList ev = toEvents(t.bytes, &st);
    NCHECK(st == Status::Ok, "tableToEvents Ok", nm);
    evTotal += ev.size();
    // T3: normal form, and the count equals the cyclic level changes counted on the table.
    NCHECK(checkEvents(ev.data(), ev.size()) == Status::Ok, "T3 checkEvents Ok", nm);
    const size_t direct = directChanges(t.bytes);
    NCHECK(ev.size() == (direct ? direct : 1), "T3 event count equals direct count", nm);
    // T1: centre sampling round trip.
    const Bytes back = raster(ev, t.slots, &st);
    NCHECK(st == Status::Ok && back == t.bytes, "T1 eventsToTable(tableToEvents(t)) == t", nm);
    if (st == Status::Ok && back == t.bytes) ++exact;
    // T2: start sampling.
    bool startOk = true;
    for (uint32_t j = 0; j < t.slots; ++j)
      if (stateAt(ev.data(), ev.size(), bamOfFraction(j, t.slots)) != t.bytes[j]) { startOk = false; break; }
    NCHECK(startOk, "T2 stateAt at slot start equals the slot", nm);

    // T4: against the fixture produced by the reference model.
    const EvFix* f = nullptr;
    for (size_t k = 0; k < fix.size(); ++k)
      if (fix[k].name == nm) { f = &fix[k]; break; }
    NCHECK(f != nullptr, "T4 fixture entry present", nm);
    if (f) {
      NCHECK(ev.size() == f->count, "T4 event count equals fixture", nm);
      const Bytes eb = eventBytes(ev);
      NCHECK(crc32(eb.data(), eb.size()) == f->crc, "T4 event CRC equals fixture", nm);
      NCHECK(sameEvents(ev, f->ev), "T4 event bytes equal fixture", nm);
    }

    // T5: shiftLines per line of the table's mask.
    std::vector<EdgeEvent> work(ev.size() * 3 + 8);
    const uint32_t ks[3] = {1, t.slots / 3 > 1 ? t.slots / 3 : 1, t.slots - 1};
    for (uint8_t bit = 1; bit <= 4; bit = uint8_t(bit << 1)) {
      if (!(t.mask & bit)) continue;
      for (int q = 0; q < 3; ++q) {
        const uint32_t k = ks[q];
        if (k == 0 || k >= t.slots) continue;
        const Bam delta = bamOfFraction(k, t.slots);
        std::copy(ev.begin(), ev.end(), work.begin());
        size_t cnt = 0;
        const Status ss = shiftLines(work.data(), ev.size(), work.size(), bit, delta, &cnt);
        NCHECK(ss == Status::Ok, "T5 shiftLines Ok", nm);
        if (ss != Status::Ok) continue;
        EvList sh(work.begin(), work.begin() + long(cnt));
        NCHECK(checkEvents(sh.data(), sh.size()) == Status::Ok, "T5 shifted list in normal form", nm);
        const Bytes want = rotateLine(t.bytes, bit, k);
        NCHECK(raster(sh, t.slots) == want, "T5 shifted raster equals rotated line", nm);
        // back again by 65536 - delta
        size_t cnt2 = 0;
        const Status s2 = shiftLines(work.data(), cnt, work.size(), bit, Bam(65536u - delta), &cnt2);
        NCHECK(s2 == Status::Ok, "T5 shift back Ok", nm);
        EvList bk(work.begin(), work.begin() + long(cnt2));
        NCHECK(sameEvents(bk, ev), "T5 shift by delta then 65536-delta restores the list", nm);
      }
    }
    // delta == 0 and mask == 0 leave the list unchanged
    {
      std::copy(ev.begin(), ev.end(), work.begin());
      size_t cnt = 0;
      NCHECK(shiftLines(work.data(), ev.size(), work.size(), t.mask ? uint8_t(t.mask) : 1, 0, &cnt) == Status::Ok &&
                 cnt == ev.size() && sameEvents(EvList(work.begin(), work.begin() + long(cnt)), ev),
             "T5 delta 0 unchanged", nm);
      cnt = 0;
      NCHECK(shiftLines(work.data(), ev.size(), work.size(), 0, 1234, &cnt) == Status::Ok && cnt == ev.size() &&
                 sameEvents(EvList(work.begin(), work.begin() + long(cnt)), ev),
             "T5 mask 0 unchanged", nm);
    }

    // T6: raster at 2N and 3N equals the table with every slot repeated.
    for (uint32_t rep = 2; rep <= 3; ++rep) {
      if (t.slots * rep > 32768u) continue;
      Bytes want;
      for (uint32_t j = 0; j < t.slots; ++j)
        for (uint32_t r = 0; r < rep; ++r) want.push_back(t.bytes[j]);
      NCHECK(raster(ev, t.slots * rep) == want, "T6 oversampled raster equals repeated table", nm);
    }
  }
  CHECK_EQ(slotTotal, 14205);
  CHECK_EQ(evTotal, 6100);
  printf("built-ins: %zu tables, %llu slots, %llu events, round trip %s\n", tabs.size(),
         (unsigned long long)slotTotal, (unsigned long long)evTotal,
         exact == tabs.size() ? "exact" : "NOT exact");
}

// T7 and the odd_seven vector: slot centre is the contract, slot start would be wrong.
static void testOffGridRaster() {
  struct V {
    EvList ev;
    uint32_t slots;
    Bytes centre, start;
  };
  std::vector<V> vs;
  {
    V v;
    v.ev = {mk(10000, 0x01), mk(40000, 0x00)};
    v.slots = 4;
    v.centre = {0, 1, 0, 0};
    v.start = {0, 1, 1, 0};
    vs.push_back(v);
  }
  {
    V v;
    v.ev = {mk(3000, 0x01), mk(30000, 0x00)};
    v.slots = 8;
    v.centre = {1, 1, 1, 1, 0, 0, 0, 0};
    v.start = {0, 1, 1, 1, 0, 0, 0, 0};
    vs.push_back(v);
  }
  {
    V v;
    v.ev = {mk(9000, 0x01), mk(17000, 0x00)};
    v.slots = 4;
    v.centre = {0, 0, 0, 0};
    v.start = {0, 1, 0, 0};
    vs.push_back(v);
  }
  {
    // golden odd_seven: symmetric 7 teeth 1/2, 14 events at bamOfFraction(s, 14)
    V v;
    for (uint32_t s = 0; s < 14; ++s) v.ev.push_back(mk(bamOfFraction(s, 14), (s % 2 == 0) ? 0x01 : 0x00));
    v.slots = 5;
    v.centre = {0, 1, 0, 0, 1};
    v.start = {1, 1, 0, 1, 0};
    vs.push_back(v);
  }
  for (size_t i = 0; i < vs.size(); ++i) {
    const V& v = vs[i];
    CHECK(checkEvents(v.ev.data(), v.ev.size()) == Status::Ok);
    Status st;
    const Bytes got = raster(v.ev, v.slots, &st);
    CHECK(st == Status::Ok);
    CHECK(got == v.centre);
    // the vector discriminates: slot-start sampling gives the other column
    Bytes start(v.slots);
    for (uint32_t j = 0; j < v.slots; ++j) start[j] = stateAt(v.ev.data(), v.ev.size(), bamOfFraction(j, v.slots));
    CHECK(start == v.start);
    CHECK(start != v.centre);
  }
  CHECK_EQ(vs[3].ev.size(), 14);
}

// ---------------------------------------------------------------------------------------------
struct Rng {
  uint32_t s;
  uint32_t next() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
};

static void testRandomTables() {
  Rng r = {0x7AB1E5u};
  const uint32_t lens[10] = {1, 2, 3, 5, 7, 9, 16, 100, 1000, 4096};
  for (int i = 0; i < 500; ++i) {
    const uint32_t N = (i == 250) ? 32768u : lens[r.next() % 10];
    Bytes t(N);
    const uint32_t kind = r.next() % 4;
    const uint8_t cv = uint8_t(r.next() & 7);
    for (uint32_t j = 0; j < N; ++j) {
      if (kind == 0) t[j] = cv;                                     // constant
      else if (kind == 1) t[j] = uint8_t(r.next() & 7);             // noise
      else if (kind == 2) t[j] = uint8_t((r.next() % 8 == 0) ? (r.next() & 7) : (j ? t[j - 1] : cv));  // runs
      else t[j] = uint8_t(((j / ((r.next() & 3) + 1)) & 1) ? cv : 0);
    }
    Status st;
    const EvList ev = toEvents(t, &st);
    CHECK(st == Status::Ok);
    CHECK(checkEvents(ev.data(), ev.size()) == Status::Ok);
    const size_t direct = directChanges(t);
    CHECK_EQ(ev.size(), direct ? direct : 1);
    if (direct == 0) {
      CHECK_EQ(ev.size(), 1);
      CHECK_EQ(ev[0].angle, 0);
      CHECK_EQ(ev[0].state, t[0]);
    }
    CHECK(raster(ev, N, &st) == t);
    bool startOk = true;
    for (uint32_t j = 0; j < N; ++j)
      if (stateAt(ev.data(), ev.size(), bamOfFraction(j, N)) != t[j]) { startOk = false; break; }
    CHECK(startOk);
  }
}

static void testConstant() {
  const uint32_t lens[4] = {1, 7, 120, 32768};
  for (uint32_t v = 0; v < 8; ++v)
    for (int k = 0; k < 4; ++k) {
      Bytes t(lens[k], uint8_t(v));
      Status st;
      const EvList ev = toEvents(t, &st);
      CHECK(st == Status::Ok);
      CHECK_EQ(ev.size(), 1);
      if (ev.size() == 1) {
        CHECK_EQ(ev[0].angle, 0);
        CHECK_EQ(ev[0].state, v);
        CHECK_EQ(ev[0].rsvd, 0);
      }
      CHECK(checkEvents(ev.data(), ev.size()) == Status::Ok);
      CHECK(raster(ev, lens[k]) == t);
    }
}

static void testGaps(const std::vector<EvFix>& fix) {
  struct G { const char* name; uint32_t gap; } gs[] = {{"dizzy_four_cylinder", 16384},
                                                       {"sixty_minus_two", 546},
                                                       {"optispark_lt1", 91},
                                                       {"audi_135_with_cam", 60},
                                                       {"dizzy_four_trigger_return", 29127}};
  for (size_t g = 0; g < sizeof gs / sizeof gs[0]; ++g) {
    bool found = false;
    for (size_t i = 0; i < fix.size(); ++i)
      if (fix[i].name == gs[g].name) {
        found = true;
        CHECK_EQ(minEventGap(fix[i].ev.data(), fix[i].ev.size()), gs[g].gap);
      }
    NCHECK(found, "minEventGap fixture entry present", gs[g].name);
  }
  const EdgeEvent one = mk(0, 1);
  CHECK_EQ(minEventGap(&one, 1), 65536);
  CHECK_EQ(minEventGap(nullptr, 0), 65536);
  // cyclic spacing: the wrap gap is the smallest
  const EdgeEvent w[3] = {mk(10, 1), mk(30000, 0), mk(65530, 1)};
  CHECK_EQ(minEventGap(w, 3), 16);
  const EdgeEvent two[2] = {mk(0, 1), mk(1, 0)};
  CHECK_EQ(minEventGap(two, 2), 1);
}

static void testStateAt() {
  CHECK_EQ(stateAt(nullptr, 0, 5), 0);
  const EdgeEvent ev[3] = {mk(4096, 0x01), mk(20000, 0x03), mk(50000, 0x02)};
  CHECK_EQ(stateAt(ev, 3, 0), 0x02);          // before the first event: the last event's state
  CHECK_EQ(stateAt(ev, 3, 4095), 0x02);
  CHECK_EQ(stateAt(ev, 3, 4096), 0x01);       // at the event: inclusive
  CHECK_EQ(stateAt(ev, 3, 19999), 0x01);
  CHECK_EQ(stateAt(ev, 3, 20000), 0x03);
  CHECK_EQ(stateAt(ev, 3, 49999), 0x03);
  CHECK_EQ(stateAt(ev, 3, 50000), 0x02);
  CHECK_EQ(stateAt(ev, 3, 65535), 0x02);
}

static void testErrors() {
  const Bytes t4 = {1, 0, 1, 0};
  EdgeEvent out[8];
  size_t n = 99;
  CHECK(tableToEvents(t4.data(), 0, out, 8, &n) == Status::BadArgument);
  CHECK(tableToEvents(t4.data(), 32769, out, 8, &n) == Status::BadArgument);
  CHECK(tableToEvents(nullptr, 4, out, 8, &n) == Status::BadArgument);
  CHECK(tableToEvents(t4.data(), 4, nullptr, 8, &n) == Status::BadArgument);
  CHECK(tableToEvents(t4.data(), 4, out, 8, nullptr) == Status::BadArgument);
  {
    const Bytes bad = {0, 1, 8, 0};
    CHECK(tableToEvents(bad.data(), 4, out, 8, &n) == Status::BadTable);
    const Bytes bad2 = {0x10, 1, 0, 0};
    CHECK(tableToEvents(bad2.data(), 4, out, 8, &n) == Status::BadTable);
  }
  CHECK(tableToEvents(t4.data(), 4, out, 8, &n) == Status::Ok);
  CHECK_EQ(n, 4);
  CHECK(tableToEvents(t4.data(), 4, out, 4, &n) == Status::Ok);        // cap == count is enough
  CHECK(tableToEvents(t4.data(), 4, out, 3, &n) == Status::TooManyEvents);   // cap = count - 1
  {
    // a larger table: cap = count - 1
    Bytes t(120, 0);
    for (size_t j = 0; j < 120; j += 2) t[j] = 1;
    EvList big(200);
    size_t c = 0;
    CHECK(tableToEvents(t.data(), 120, big.data(), 200, &c) == Status::Ok);
    CHECK_EQ(c, 120);
    CHECK(tableToEvents(t.data(), 120, big.data(), c - 1, &c) == Status::TooManyEvents);
  }

  // EV1..EV6, one hand-made list per rule: checkEvents and eventsToTable both say BadEvents.
  struct Bad { const char* what; EvList ev; } bads[] = {
      {"EV1 empty", {}},
      {"EV2 equal angles", {mk(0, 1), mk(0, 0)}},
      {"EV2 decreasing angles", {mk(0, 1), mk(500, 0), mk(400, 1)}},
      {"EV3 single event not at 0", {mk(5, 1)}},
      {"EV4 equal consecutive states", {mk(0, 1), mk(100, 1), mk(200, 0)}},
      {"EV4 first equals last (cyclic)", {mk(0, 1), mk(100, 0), mk(200, 1)}},
      {"EV5 bit 7 set", {mk(0, 0x81), mk(100, 0x00)}},
      {"EV5 rsvd non-zero", {mk(0, 1, 1), mk(100, 0)}},
      {"EV6 VR CKP pair both HIGH", {mk(0, 0x18), mk(100, 0x00)}},
      {"EV6 VR CMP pair both HIGH", {mk(0, 0x60), mk(100, 0x00)}},
  };
  uint8_t tab[16];
  for (size_t i = 0; i < sizeof bads / sizeof bads[0]; ++i) {
    const EvList& e = bads[i].ev;
    const EdgeEvent dummy = mk(0, 0);
    const EdgeEvent* p = e.empty() ? &dummy : e.data();      // n == 0 with a non-null pointer
    NCHECK(checkEvents(p, e.size()) == Status::BadEvents, "checkEvents BadEvents", bads[i].what);
    NCHECK(eventsToTable(p, e.size(), 16, tab) == Status::BadEvents, "eventsToTable BadEvents", bads[i].what);
  }
  // valid lists pass, including VR bits one at a time
  {
    const EvList good[] = {{mk(0, 0)}, {mk(0, 0x2F)}, {mk(0, 0x09), mk(100, 0x11), mk(200, 0x00)},
                           {mk(0, 0x01), mk(65535, 0x00)}};
    for (size_t i = 0; i < sizeof good / sizeof good[0]; ++i)
      CHECK(checkEvents(good[i].data(), good[i].size()) == Status::Ok);
  }
  CHECK(checkEvents(nullptr, 3) == Status::BadArgument);
  CHECK(checkEvents(nullptr, 0) == Status::BadArgument);

  const EdgeEvent ok2[2] = {mk(0, 1), mk(100, 0)};
  CHECK(eventsToTable(ok2, 2, 0, tab) == Status::BadArgument);
  CHECK(eventsToTable(ok2, 2, 32769, tab) == Status::BadArgument);
  CHECK(eventsToTable(nullptr, 2, 4, tab) == Status::BadArgument);
  CHECK(eventsToTable(ok2, 2, 4, nullptr) == Status::BadArgument);

  // shiftLines argument errors; the list is left intact on failure
  {
    EdgeEvent w[8] = {mk(0, 1), mk(100, 0)};
    size_t c = 0;
    CHECK(shiftLines(nullptr, 2, 8, 1, 5, &c) == Status::BadArgument);
    CHECK(shiftLines(w, 2, 8, 1, 5, nullptr) == Status::BadArgument);
    CHECK(shiftLines(w, 2, 8, 0x80, 5, &c) == Status::BadArgument);        // mask outside 0x7F
    EdgeEvent bad[2] = {mk(0, 1), mk(0, 0)};
    CHECK(shiftLines(bad, 2, 8, 1, 5, &c) == Status::BadEvents);
    // a single-line shift of a one-tooth wave: rotation by 50 units
    CHECK(shiftLines(w, 2, 2, 1, 50, &c) == Status::Ok);
    CHECK_EQ(c, 2);
    CHECK_EQ(w[0].angle, 50);
    CHECK_EQ(w[0].state, 1);
    CHECK_EQ(w[1].angle, 150);
    CHECK_EQ(w[1].state, 0);
    // two lines, one shifted: events split; cap = number of line changes (4) is enough, 3 may fail
    EdgeEvent two[8] = {mk(0, 0x03), mk(100, 0x00)};
    CHECK(shiftLines(two, 2, 4, 0x02, 30, &c) == Status::Ok);
    CHECK_EQ(c, 4);
    CHECK(two[0].angle == 0 && two[0].state == 0x01);
    CHECK(two[1].angle == 30 && two[1].state == 0x03);
    CHECK(two[2].angle == 100 && two[2].state == 0x02);
    CHECK(two[3].angle == 130 && two[3].state == 0x00);
    // a constant list is unchanged by any shift
    EdgeEvent k[2] = {mk(0, 5)};
    CHECK(shiftLines(k, 1, 2, 0x07, 777, &c) == Status::Ok);
    CHECK(c == 1 && k[0].angle == 0 && k[0].state == 5);
    // wrap: the shifted edge crosses the cycle end
    EdgeEvent wr[4] = {mk(0, 1), mk(65000, 0)};
    CHECK(shiftLines(wr, 2, 4, 1, 1000, &c) == Status::Ok);
    CHECK(c == 2 && wr[0].angle == 464 && wr[0].state == 0 && wr[1].angle == 1000 && wr[1].state == 1);
  }

  // addVrLines is declared with the full contract (body arrives in G5); the type must exist.
  VrSpec spec = {line::kHallCkp, false, VrPair::Ckp, VrPolarity::Normal};
  CHECK_EQ(spec.src_line, 1);
  CHECK_EQ(int(VrPair::Cmp), 1);
}


// ---------------------------------------------------------------------------------------------
// Revision 3: shiftLines with VR lines (T8-T11, D33, I5, I6)
// ---------------------------------------------------------------------------------------------

typedef std::pair<unsigned, unsigned> AS;                       // angle, state
static EvList L(std::initializer_list<AS> l) {
  EvList ev;
  for (const AS& e : l) ev.push_back(mk(uint16_t(e.first), uint8_t(e.second)));
  return ev;
}

struct ShiftRun {
  Status st = Status::Ok;
  size_t cnt = 12345;
  bool unchanged = false;        // failure: the whole buffer, spare room included, is as before
  EvList out;                    // Ok: the first cnt events
};
static ShiftRun runShift(const EvList& in, size_t cap, uint8_t mask, Bam delta) {
  ShiftRun r;
  const size_t room = (cap > in.size() ? cap : in.size()) + 8;
  EvList buf(room);
  memset(buf.data(), 0xEE, room * sizeof(EdgeEvent));
  for (size_t i = 0; i < in.size(); ++i) buf[i] = in[i];
  const EvList before = buf;
  r.st = shiftLines(buf.data(), in.size(), cap, mask, delta, &r.cnt);
  if (r.st == Status::Ok) r.out.assign(buf.begin(), buf.begin() + (r.cnt <= room ? r.cnt : room));
  else r.unchanged = memcmp(buf.data(), before.data(), room * sizeof(EdgeEvent)) == 0 && r.cnt == 0;
  return r;
}

static bool pairSplit(uint8_t m) {
  return (m & 0x18) == 0x08 || (m & 0x18) == 0x10 || (m & 0x60) == 0x20 || (m & 0x60) == 0x40;
}

static void testShiftVectors() {                                // T8
  const EvList pulse = L({{0, 0x08}, {100, 0x10}, {200, 0x00}});
  const EvList centre = L({{0, 0x09}, {16384, 0x11}, {32768, 0x00}});
  const EvList cam2 = L({{0, 0x01}, {8192, 0x25}, {12288, 0x45}, {16384, 0x00}, {32768, 0x01}, {49152, 0x00}});
  struct Row { const char* name; const EvList* in; EvList own; unsigned mask; unsigned delta; Status st; EvList want; };
  const EvList wrapT = L({{5000, 0x00}, {60000, 0x09}, {65268, 0x11}});
  const EvList bothHigh = L({{0, 0x18}, {100, 0x00}});
  const EvList notInc = L({{100, 0x01}, {50, 0x00}});
  const Row rows[] = {
      {"pair_whole", &pulse, {}, 0x18, 150, Status::Ok, L({{150, 0x08}, {250, 0x10}, {350, 0x00}})},
      {"pair_whole_across_wrap", &pulse, {}, 0x18, 65436, Status::Ok, L({{0, 0x10}, {100, 0x00}, {65436, 0x08}})},
      {"pair_pos_only", &pulse, {}, 0x08, 150, Status::BadArgument, {}},
      {"pair_neg_only", &pulse, {}, 0x10, 150, Status::BadArgument, {}},
      {"pair_pos_only_delta_0", &pulse, {}, 0x08, 0, Status::BadArgument, {}},
      {"mask_bit_7", &pulse, {}, 0x98, 150, Status::BadArgument, {}},
      {"hall_only", &centre, {}, 0x01, 100, Status::Ok, L({{0, 0x08}, {100, 0x09}, {16384, 0x11}, {32768, 0x01}, {32868, 0x00}})},
      {"ckp_pair_only", &centre, {}, 0x18, 8192, Status::Ok, L({{0, 0x01}, {8192, 0x09}, {24576, 0x11}, {32768, 0x10}, {40960, 0x00}})},
      {"ckp_hall_and_pair", &centre, {}, 0x19, 8192, Status::Ok, L({{8192, 0x09}, {24576, 0x11}, {40960, 0x00}})},
      {"ckp_hall_and_pos_only", &centre, {}, 0x09, 8192, Status::BadArgument, {}},
      {"cmp_pair_and_cmp2", &cam2, {}, 0x64, 60000, Status::Ok,
       L({{0, 0x01}, {2656, 0x25}, {6752, 0x45}, {10848, 0x01}, {16384, 0x00}, {32768, 0x01}, {49152, 0x00}})},
      {"cmp_pair_only", &cam2, {}, 0x60, 4096, Status::Ok,
       L({{0, 0x01}, {8192, 0x05}, {12288, 0x25}, {16384, 0x40}, {20480, 0x00}, {32768, 0x01}, {49152, 0x00}})},
      {"cmp_pos_only", &cam2, {}, 0x20, 1, Status::BadArgument, {}},
      {"cmp2_and_neg_only", &cam2, {}, 0x44, 1, Status::BadArgument, {}},
      {"wrap_tooth_all_lines", &wrapT, {}, 0x7F, 1000, Status::Ok, L({{732, 0x11}, {6000, 0x00}, {61000, 0x09}})},
      {"input_both_pins_high", &bothHigh, {}, 0x7F, 1, Status::BadEvents, {}},
      {"input_both_pins_high_mask_0", &bothHigh, {}, 0x00, 1, Status::BadEvents, {}},
      {"input_not_increasing", &notInc, {}, 0x01, 1, Status::BadEvents, {}},
      {"split_mask_and_bad_input", &bothHigh, {}, 0x08, 1, Status::BadArgument, {}},
  };
  CHECK_EQ(sizeof rows / sizeof rows[0], 19);
  for (const Row& r : rows) {
    const ShiftRun run = runShift(*r.in, 32, uint8_t(r.mask), Bam(r.delta));
    char msg[160];
    snprintf(msg, sizeof msg, "T8 %s: status %d, want %d", r.name, int(run.st), int(r.st));
    ++checks();
    if (run.st != r.st) { fail(__FILE__, __LINE__, msg); continue; }
    if (r.st == Status::Ok) {
      NCHECK(run.cnt == r.want.size(), "T8 count", r.name);
      NCHECK(sameEvents(run.out, r.want), "T8 events", r.name);
      NCHECK(checkEvents(run.out.data(), run.out.size()) == Status::Ok, "T8 checkEvents", r.name);
    } else {
      NCHECK(run.unchanged, "T8 list unchanged and count 0", r.name);
    }
  }
}

static void testShiftMaskSweep() {                              // T9
  const EvList pulse = L({{0, 0x08}, {100, 0x10}, {200, 0x00}});
  int accepted = 0, refused = 0;
  const unsigned deltas[3] = {0, 1, 150};
  for (unsigned m = 0; m < 256; ++m) {
    const bool bad = (m & 0x80) != 0 || pairSplit(uint8_t(m));
    for (unsigned d : deltas) {
      const ShiftRun run = runShift(pulse, 32, uint8_t(m), Bam(d));
      char nm[40];
      snprintf(nm, sizeof nm, "mask %02x delta %u", m, d);
      if (bad) {
        NCHECK(run.st == Status::BadArgument && run.unchanged, "T9 refused, list unchanged", nm);
      } else {
        NCHECK(run.st == Status::Ok, "T9 accepted", nm);
        if (run.st != Status::Ok) continue;
        NCHECK(checkEvents(run.out.data(), run.out.size()) == Status::Ok, "T9 checkEvents", nm);
        const ShiftRun back = runShift(run.out, 32, uint8_t(m), Bam(65536u - d));
        NCHECK(back.st == Status::Ok && sameEvents(back.out, pulse), "T9 opposite shift restores", nm);
      }
    }
    if (bad) ++refused; else ++accepted;
  }
  CHECK_EQ(accepted, 32);
  CHECK_EQ(refused, 224);
}

static void testShiftPaintingOracle() {                         // T10
  uint32_t rs = 0x5B1F7u;
  auto next = [&rs]() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; };
  std::vector<uint8_t> states72, masks32;
  for (unsigned h = 0; h < 8; ++h)
    for (unsigned c = 0; c < 3; ++c)
      for (unsigned m = 0; m < 3; ++m)
        states72.push_back(uint8_t(h | (c == 0 ? 0 : c == 1 ? 0x08 : 0x10) | (m == 0 ? 0 : m == 1 ? 0x20 : 0x40)));
  for (unsigned m = 0; m < 128; ++m) if (!pairSplit(uint8_t(m))) masks32.push_back(uint8_t(m));
  CHECK_EQ(states72.size(), 72);
  CHECK_EQ(masks32.size(), 32);
  std::vector<uint8_t> A(65536), B(65536);
  auto paint = [](const EvList& ev, std::vector<uint8_t>* out) {
    // S(theta): state of the last event with angle <= theta, else the state of the last event
    size_t k = 0;
    uint8_t cur = ev.back().state;
    for (uint32_t a = 0; a < 65536; ++a) {
      while (k < ev.size() && ev[k].angle <= a) cur = ev[k++].state;
      (*out)[a] = cur;
    }
  };
  for (int iter = 0; iter < 300; ++iter) {
    const size_t n = (iter % 10 == 0) ? 1 : 1 + next() % 40;
    EvList in;
    if (n == 1) {
      in.push_back(mk(0, states72[next() % 72]));
    } else {
      std::vector<uint16_t> ang;
      while (ang.size() < n) {
        const uint16_t a = uint16_t(next());
        if (std::find(ang.begin(), ang.end(), a) == ang.end()) ang.push_back(a);
      }
      std::sort(ang.begin(), ang.end());
      for (size_t i = 0; i < n; ++i) {
        uint8_t st;
        do {
          st = states72[next() % 72];
        } while ((i > 0 && st == in[i - 1].state) || (i == n - 1 && st == in[0].state));
        in.push_back(mk(ang[i], st));
      }
    }
    CHECK(checkEvents(in.data(), in.size()) == Status::Ok);
    const uint8_t mask = masks32[next() % 32];
    const Bam delta = Bam(next());
    const ShiftRun run = runShift(in, 7 * n, mask, delta);
    char nm[48];
    snprintf(nm, sizeof nm, "iter %d mask %02x delta %u", iter, mask, unsigned(delta));
    NCHECK(run.st == Status::Ok, "T10 Ok", nm);
    if (run.st != Status::Ok) continue;
    NCHECK(checkEvents(run.out.data(), run.out.size()) == Status::Ok, "T10 checkEvents", nm);
    paint(in, &A);
    paint(run.out, &B);
    bool same = true;
    for (uint32_t a = 0; a < 65536 && same; ++a) {
      const uint8_t want = uint8_t((A[a] & ~mask) | (A[uint16_t(a - delta)] & mask));
      if (B[a] != want) same = false;
    }
    NCHECK(same, "T10 equals S' at every angle", nm);
    const ShiftRun back = runShift(run.out, 7 * n, mask, Bam(65536u - delta));
    NCHECK(back.st == Status::Ok && sameEvents(back.out, in), "T10 opposite shift restores", nm);
  }
}

static void testShiftErrorsAndOrder() {                         // T11
  EdgeEvent w[4] = {mk(0, 1), mk(100, 0)};
  size_t c = 777;
  CHECK(shiftLines(nullptr, 2, 8, 1, 5, &c) == Status::BadArgument);
  CHECK(shiftLines(w, 2, 8, 1, 5, nullptr) == Status::BadArgument);
  struct Bad { const char* name; EvList ev; };
  EvList noEvents;
  EvList rsvd = L({{0, 0x01}, {100, 0x00}});
  rsvd[1].rsvd = 1;
  const Bad bad[] = {
      {"EV1 empty", noEvents},
      {"EV2 equal angles", L({{10, 0x01}, {10, 0x00}})},
      {"EV2 decreasing", L({{100, 0x01}, {50, 0x00}})},
      {"EV3 single not at 0", L({{5, 0x01}})},
      {"EV4 equal neighbours", L({{0, 0x01}, {100, 0x01}})},
      {"EV4 cyclic", L({{0, 0x01}, {100, 0x00}, {200, 0x01}})},
      {"EV5 bit 7", L({{0, 0x01}, {100, 0x81}})},
      {"EV5 rsvd", rsvd},
      {"EV6 0x18", L({{0, 0x18}, {100, 0x00}})},
      {"EV6 0x60", L({{0, 0x60}, {100, 0x00}})},
  };
  for (const Bad& b : bad) {
    const struct { uint8_t mask; Bam delta; } calls[] = {{0x7F, 1}, {0x00, 1}, {0x7F, 0}};
    for (const auto& call : calls) {
      const ShiftRun run = runShift(b.ev, 16, call.mask, call.delta);
      char nm[64];
      snprintf(nm, sizeof nm, "%s mask %02x delta %u", b.name, call.mask, unsigned(call.delta));
      NCHECK(run.st == Status::BadEvents && run.unchanged, "T11 BadEvents, list unchanged, count 0", nm);
    }
  }
  const EvList ok = L({{0, 0x01}, {100, 0x00}, {200, 0x03}, {300, 0x02}});
  const ShiftRun tight = runShift(ok, ok.size() - 1, 0x01, 5);
  NCHECK(tight.st == Status::BadArgument && tight.unchanged, "T11 cap = n - 1", "valid list");
  const ShiftRun room = runShift(L({{0, 0x03}, {100, 0x00}}), 2, 0x02, 30);
  NCHECK(room.st == Status::TooManyEvents && room.unchanged, "T11 too little room", "two lines");
}

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IOLBF, 0);   // a crashing mutant must still leave its FAIL lines (R3.11)
  const char* tablesPath = kDefaultTables;
  const char* eventsPath = kDefaultEvents;
  for (int i = 1; i + 1 < argc; ++i) {
    if (!strcmp(argv[i], "--tables")) tablesPath = argv[++i];
    else if (!strcmp(argv[i], "--events")) eventsPath = argv[++i];
  }
  std::vector<Table> tabs;
  std::vector<EvFix> fix;
  long long total = -1;
  if (!loadTables(tablesPath, &tabs)) { ++checks(); fail(__FILE__, __LINE__, "cannot read table fixture"); return finish("test_sig_table_events"); }
  if (!loadEvents(eventsPath, &fix, &total)) { ++checks(); fail(__FILE__, __LINE__, "cannot read events fixture"); return finish("test_sig_table_events"); }
  testBuiltins(tabs, fix, total);
  testOffGridRaster();
  testRandomTables();
  testConstant();
  testGaps(fix);
  testStateAt();
  testErrors();
  testShiftVectors();
  testShiftMaskSweep();
  testShiftPaintingOracle();
  testShiftErrorsAndOrder();
  return finish("test_sig_table_events");
}
