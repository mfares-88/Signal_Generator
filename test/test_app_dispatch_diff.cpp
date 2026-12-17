#define FLOOR_RAND_REJ 83185
#define FLOOR_RAND_CLEAN 76814
#define FLOOR_BRACE_REJ 87020
#define FLOOR_BRACE_CLEAN 72980
// test_app_dispatch_diff.cpp - old dispatchers versus the new core (cycle 15, plan 15 D18, §6.10).
// Written in G1; red until G2 lands the core. The old side is the frozen 1659031 text of
// serial_cli.cpp and cmd_dispatch.cpp (test/reference/), compiled against shims that give it the
// target's 32-bit number rules. The new side is core/app_core through app_fake_host.h.
//
// Compared for the same bytes, arrival schedule and fault injection: emitted bytes, commands in
// order (type and payload; text by content), counted drops, text allocations and frees, settings
// saves, the poll return values, unread input, final legacy index, virtual time used and the
// storage state.
//
// Faults are injected by attempt index (the k-th enqueue / the k-th allocation fails), so both
// sides see the same fault for the same call. That is why LOAD, DELETE and `s` under a *queue
// full state* (residual E1: the new call waits for the owner) need no exclusion here; those rows
// are asserted against explicit values in test_app_dispatch (rows "F ... full queue").
// `{` is excluded from the random serial alphabet because the old code has no JSON mode; the
// explicit corpus holds the `{` cases that are payload bytes (rows J7-J9b), which both sides
// treat alike.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "app_core/Dispatch.h"
#include "app_fake_host.h"
#include "app_golden.h"
#include "PatternLibrary.h"
#include "reference/ref_world.h"
#include "sig_test_util.h"

namespace {

struct Rng {
  uint64_t s;
  uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (uint32_t)(s >> 11); }
  uint32_t below(uint32_t n) { return next() % n; }
  bool chance(uint32_t pct) { return below(100) < pct; }
};

std::string hexOf(const std::string& s) {
  std::string h;
  char t[8];
  for (unsigned char c : s) { snprintf(t, sizeof t, "%02x", c); h += t; }
  return h.size() > 600 ? h.substr(0, 600) + "..." : h;
}

std::string joinCmds(const std::vector<std::string>& v) {
  std::string s;
  for (const std::string& c : v) s += "{" + c + "}";
  return s.size() > 400 ? s.substr(0, 400) + "..." : s;
}

// Fields that must agree. compareJson: the poll-related fields do not exist for a single line.
std::vector<std::string> compare(const rt::Result& o, const rt::Result& n, bool serial) {
  std::vector<std::string> d;
  if (o.out != n.out) d.push_back("out old=[" + hexOf(o.out) + "] new=[" + hexOf(n.out) + "]");
  if (o.cmds != n.cmds) d.push_back("cmds old=" + joinCmds(o.cmds) + " new=" + joinCmds(n.cmds));
  if (o.drops != n.drops) d.push_back("drops old=" + std::to_string(o.drops) + " new=" + std::to_string(n.drops));
  if (o.allocs != n.allocs) d.push_back("allocs old=" + std::to_string(o.allocs) + " new=" + std::to_string(n.allocs));
  if (o.frees != n.frees) d.push_back("frees old=" + std::to_string(o.frees) + " new=" + std::to_string(n.frees));
  if (n.allocs != n.frees) d.push_back("new text not balanced");
  if (o.saves != n.saves) d.push_back("saves old=" + std::to_string(o.saves) + " new=" + std::to_string(n.saves));
  if (o.store != n.store) d.push_back("store differs");
  if (serial) {
    if (o.handled != n.handled) d.push_back("handled old=" + std::to_string(o.handled) + " new=" + std::to_string(n.handled));
    if (o.time_ms != n.time_ms) d.push_back("time old=" + std::to_string(o.time_ms) + " new=" + std::to_string(n.time_ms));
    if (o.legacy_idx != n.legacy_idx) d.push_back("legacy_idx old=" + std::to_string(o.legacy_idx) + " new=" + std::to_string(n.legacy_idx));
    if (o.left != n.left) d.push_back("left old=[" + hexOf(o.left) + "] new=[" + hexOf(n.left) + "]");
  }
  return d;
}

void addFaults(Rng& r, rt::Scenario* sc) {
  const uint32_t n = 6 + r.below(26);
  const uint32_t pq = r.chance(25) ? 0 : 5 + r.below(25);     // % of enqueues that fail
  const uint32_t pa = r.chance(40) ? 0 : 5 + r.below(20);     // % of allocations that fail
  for (uint32_t i = 0; i < n; ++i) {
    sc->submit_fail.push_back(r.chance(pq));
    sc->alloc_fail.push_back(r.chance(pa));
  }
}

// ---- serial streams --------------------------------------------------------------------------

const char* const kVerbs[] = {"LIST", "SELECT", "COMPILE", "SAVE", "LOAD", "DELETE", "CAPTURE", "SWEEP",
                              "COMP", "START", "STOP", "STAT", "STALLTEST", "ISRCOST", "RPM", "STARTX",
                              "STA", "S0", "FOO", "L", "R", "RPM-1", "ISR_COST", "LISTING"};
const char* const kArgs[] = {"sixty_minus_two", "nope", "user/foo", "foo", "bar", "START", "STOP", "x",
                             "1 2 3 4", "1000 3000 1 500", "70000 3000 257 4294967296", "1 2 3",
                             "dizzy_four_cylinder", "user/", ""};
const char* const kLegacy = "aLnNpPRrsSXcCZb";

std::string number(Rng& r) {
  std::string s;
  const uint32_t sg = r.below(4);
  if (sg == 1) s += '+';
  if (sg == 2) s += '-';
  const uint32_t digits = 1 + r.below(12);
  for (uint32_t i = 0; i < digits; ++i) s += (char)('0' + r.below(10));
  return s;
}

std::string mangleCase(Rng& r, std::string s) {
  const uint32_t m = r.below(10);
  if (m == 0) for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
  if (m == 1) for (size_t i = 0; i < s.size(); i += 2) if (s[i] >= 'A' && s[i] <= 'Z') s[i] = (char)(s[i] + 32);
  return s;
}

std::string eol(Rng& r) {
  const uint32_t k = r.below(20);
  if (k < 14) return "\n";
  if (k < 17) return "\r\n";
  if (k < 19) return "\r";
  return "";
}

std::string token(Rng& r) {
  const uint32_t k = r.below(100);
  if (k < 45) {                                            // a text-style command line
    std::string s = mangleCase(r, kVerbs[r.below(sizeof kVerbs / sizeof *kVerbs)]);
    const uint32_t sep = r.below(10);
    s += sep < 8 ? " " : (sep == 8 ? "\t" : "");
    const uint32_t a = r.below(10);
    if (a < 3) s += number(r);
    else if (a < 4) s += std::string(20 + r.below(280), (char)('a' + r.below(26)));
    else if (a < 5) s += number(r) + " " + number(r) + " " + number(r) + " " + number(r);
    else s += kArgs[r.below(sizeof kArgs / sizeof *kArgs)];
    return s + eol(r);
  }
  if (k < 65) {                                            // legacy letters
    std::string s;
    const uint32_t n = 1 + r.below(3);
    for (uint32_t i = 0; i < n; ++i) s += kLegacy[r.below(strlen(kLegacy))];
    return s;
  }
  if (k < 75) return number(r);
  if (k < 90) {                                            // binary bytes, never '{'
    std::string s;
    const uint32_t n = 1 + r.below(8);
    for (uint32_t i = 0; i < n; ++i) {
      uint8_t b;
      do { b = (uint8_t)r.below(256); } while (b == '{');
      s += (char)b;
    }
    return s;
  }
  static const char* const seps[] = {" ", "\t", "\r", "\n", "\r\n", "  "};
  return seps[r.below(6)];
}

std::string frameToken(Rng& r) {
  static const char* const f[] = {"{\"t\":\"start\",\"id\":1}\n", "{\"t\":\"stop\"}\n", "{\"t\":\"rpm\",\"v\":900,\"id\":7}\n",
                                  "{\"t\":\"hello\"}\n", "{\"t\":\"save\",\"key\":\"foo\",\"src\":\"d\"}\n", "{\"t\":\"rpm\"}\r\n"};
  return f[r.below(sizeof f / sizeof *f)];
}

// braces: the alphabet also holds NDJSON frames (the frozen code cannot read them).
rt::Scenario makeSerial(Rng& r, bool braces = false) {
  rt::Scenario sc;
  std::string s;
  const uint32_t toks = 1 + r.below(24);
  for (uint32_t i = 0; i < toks; ++i) s += (braces && r.chance(15)) ? frameToken(r) : token(r);
  static const uint32_t gaps[] = {1, 3, 10, 50, 1000, 1999, 2000, 2001, 2002, 2500, 4000};
  uint32_t t = 0;
  for (unsigned char ch : s) {
    if (r.below(30) == 0) t += gaps[r.below(sizeof gaps / sizeof *gaps)];
    sc.sched.push_back({t, ch});
  }
  if (r.chance(12)) { static const uint32_t stops[] = {0, 1, 2000, 2500, 5000}; sc.stop_ms = stops[r.below(5)]; }
  addFaults(r, &sc);
  static const char* const names[] = {"foo", "bar", "user"};
  for (const char* nm : names) {
    if (r.chance(50)) sc.store[nm] = std::string(r.chance(10) ? 2000 + r.below(300) : r.below(60), (char)('a' + r.below(26)));
  }
  sc.rpm = r.chance(20) ? 0 : r.next();
  return sc;
}

// ---- NDJSON lines -----------------------------------------------------------------------------

std::string jsonString(Rng& r, bool* open) {
  static const uint32_t lens[] = {0, 1, 5, 22, 23, 24, 62, 63, 64, 100, 254, 255, 256, 300, 2046, 2047, 2048, 2049, 2100};
  const uint32_t n = r.chance(85) ? lens[r.below(sizeof lens / sizeof *lens)] % 120 : lens[r.below(sizeof lens / sizeof *lens)];
  static const char* const escs[] = {"\\n", "\\t", "\\r", "\\\"", "\\\\", "\\/", "\\x", "\\q", "\\u"};
  std::string s;
  while (s.size() < n) {
    if (r.below(12) == 0) s += escs[r.below(9)];
    else s += (char)('a' + r.below(26));
  }
  *open = r.below(25) == 0;
  return "\"" + s + (*open ? "" : "\"");
}

std::string jsonValue(Rng& r, const char* key, bool* open) {
  *open = false;
  const uint32_t k = r.below(100);
  const bool strKey = !strcmp(key, "key") || !strcmp(key, "src");
  if (strKey) {
    if (k < 85) {
      if (!strcmp(key, "key") && r.chance(50)) {
        const PatternRef* p = PatternLibrary::findByLegacyIndex(r.below((uint32_t)PatternLibrary::builtinCount()));
        return std::string("\"") + p->name_key + "\"";
      }
      return jsonString(r, open);
    }
    if (k < 90) return "5";
    if (k < 95) return "true";
    return "null";
  }
  if (k < 55) return number(r);
  if (k < 62) return number(r) + "." + std::to_string(r.below(100));
  if (k < 68) return "true";
  if (k < 74) return "false";
  if (k < 80) return "\"" + number(r) + "\"";
  if (k < 85) return "null";
  if (k < 90) return "tru";
  if (k < 95) return std::to_string(r.below(70)) ;
  return "-" + std::to_string(r.below(8));
}

std::string makeJson(Rng& r) {
  static const char* const verbs[] = {"rpm", "start", "stop", "invert", "selBuiltin", "selNamed", "loadDsl",
                                      "sweep", "comp", "capStart", "capStop", "save", "hello", "list", "scan",
                                      "RPM", "rpmx", "\\start", "st\\art", "\\rpm", "sa\\ve", "cap\\Start",
                                      "startxxxxxxxxxxxxxxxxxxxxxxxxxx", "rpm  ", ""};
  static const char* const keys[] = {"v", "i", "key", "src", "lo", "hi", "mode", "iv", "revs", "id", "x", "t"};
  std::string line = "{";
  const char* colon[] = {":", " : ", "\t:\t", ": ", " :"};
  const std::string cs = colon[r.below(5)];
  bool first = true;
  bool open_last = false;
  // type
  if (r.chance(95)) {
    const uint32_t t = r.below(100);
    std::string tv = t < 90 ? std::string("\"") + verbs[r.below(sizeof verbs / sizeof *verbs)] + "\""
                            : (t < 95 ? "5" : "true");
    line += "\"t\"" + cs + tv;
    first = false;
  }
  const uint32_t fields = r.below(7);
  for (uint32_t i = 0; i < fields; ++i) {
    if (open_last) break;
    const char* key = keys[r.below(sizeof keys / sizeof *keys)];
    bool open = false;
    const std::string val = jsonValue(r, key, &open);
    line += std::string(first ? "" : (r.chance(80) ? "," : ", ")) + "\"" + key + "\"" + cs + val;
    first = false;
    open_last = open;
  }
  if (!open_last) line += r.chance(95) ? "}" : "";
  return line;
}

// ---- driver ------------------------------------------------------------------------------------

struct Counter {
  int run = 0, mismatches = 0;
  void note(const char* what, int idx, const std::string& input, const std::vector<std::string>& d) {
    ++run;
    ++sigtest::checks();
    if (d.empty()) return;
    ++mismatches;
    if (mismatches <= 5) {
      printf("%s mismatch #%d input=%s\n", what, idx, hexOf(input).c_str());
      for (const std::string& s : d) printf("    %s\n", s.c_str());
    }
  }
};

std::string inputOf(const rt::Scenario& sc) {
  std::string s;
  for (const rt::Arrival& a : sc.sched) s.push_back((char)a.b);
  return s;
}

}  // namespace

static void testGoldenOnReference() {
  int n = 0, bad = 0;
  for (const golden::Row& r : golden::rows()) {
    if (!r.old_ok) continue;
    ++n;
    const rt::Result got = r.json ? refw::runJson(r.sc, r.line.c_str()) : refw::runSerial(r.sc);
    const std::vector<std::string> d = golden::diff(r, got, false);
    ++sigtest::checks();
    if (!d.empty()) {
      ++bad;
      for (const std::string& s : d) sigtest::fail(__FILE__, __LINE__, ("golden row [" + r.name + "] on the old code: " + s).c_str());
    }
  }
  printf("golden-vs-reference rows=%d mismatches=%d\n", n, bad);
}

static void testCorpus() {
  Counter c;
  int idx = 0;
  for (const golden::Row& r : golden::rows()) {
    if (!r.old_ok) continue;
    const rt::Result o = r.json ? refw::runJson(r.sc, r.line.c_str()) : refw::runSerial(r.sc);
    const rt::Result n = r.json ? fake::runJson(r.sc, r.line.c_str()) : fake::runSerial(r.sc);
    c.note("corpus", idx++, r.json ? r.line : inputOf(r.sc), compare(o, n, !r.json));
  }
  // extra explicit streams: payload braces, partial payloads, schedule edges
  static const char* const extra[] = {
      "S{n\n", "r{abcdeN\n", "COMPILE {\"t\":\"start\"}\n", "SELECT {x}\n", "SAVE {a}\n", "LOAD {\n", "RPM {5}\n",
      "DELETE {\n", "SWEEP {1 2 3 4\n", "CAPTURE {\n"};
  for (const char* e : extra) {
    rt::Scenario sc = rt::bytes(e);
    sc.store["{"] = "x";
    c.note("corpus", idx++, e, compare(refw::runSerial(sc), fake::runSerial(sc), true));
  }
  printf("corpus lines=%d mismatches=%d\n", c.run, c.mismatches);
  CHECK_EQ(c.mismatches, 0);
}

static void testRandomSerial() {
  const uint32_t seed = 0x15D1FF01u;
  const int kStreams = 200000;
  Counter c;
  for (int i = 0; i < kStreams; ++i) {
    Rng r{0x9E3779B97F4A7C15ull ^ ((uint64_t)seed << 24) ^ ((uint64_t)i * 0x2545F4914F6CDD1Dull)};
    rt::Scenario sc = makeSerial(r);
    sc.legacy_runs = true;   // U5: the frozen code runs every run as opcodes; so does the switch
    bool bad_emit = false;
    const rt::Result o = refw::runSerial(sc);
    const rt::Result n = fake::runSerial(sc, &bad_emit);
    std::vector<std::string> d = compare(o, n, true);
    if (bad_emit) d.push_back("emit without a terminating NUL");
    c.note("serial", i, inputOf(sc), d);
  }
  printf("serial streams=%d mismatches=%d seed=%u\n", c.run, c.mismatches, seed);
  CHECK_EQ(c.mismatches, 0);
}

// ---- U5: the shipped rule against the inserted-bytes oracle (plan 17 §6.2, D8) --------------------
// Oracle: the stream with the two bytes space + LF inserted before the byte that ended each run the
// rule dispatches, run on the reference, equals the shipped-mode run in every compared field. The
// reference is the frozen code; for a stream that holds `{` (which it cannot read) it is the new
// core with legacy_runs true.
namespace {

bool wordChar(uint8_t c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}
bool letter(uint8_t c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// Each reported run, from the input alone: at least two word characters ending just before `p`, the
// first of them a letter, and the byte at `p` is not a word character, space or tab.
bool legitimateRun(const std::string& in, uint32_t p) {
  if (p < 2 || p >= in.size()) return false;
  const uint8_t nx = (uint8_t)in[p];
  if (wordChar(nx) || nx == ' ' || nx == '\t') return false;
  if (!wordChar((uint8_t)in[p - 1]) || !wordChar((uint8_t)in[p - 2])) return false;
  size_t q = p;
  while (q > 0 && wordChar((uint8_t)in[q - 1])) --q;
  for (size_t i = q; i + 2 <= p; ++i) if (letter((uint8_t)in[i])) return true;
  return false;
}

rt::Scenario withInserted(const rt::Scenario& sc, const std::vector<uint32_t>& pos, bool new_core_ref) {
  rt::Scenario o = sc;
  o.sched.clear();
  size_t pi = 0;
  for (size_t i = 0; i < sc.sched.size(); ++i) {
    while (pi < pos.size() && pos[pi] == i) {
      o.sched.push_back({sc.sched[i].at, ' ', true});
      o.sched.push_back({sc.sched[i].at, '\n', true});
      ++pi;
    }
    o.sched.push_back(sc.sched[i]);
  }
  o.legacy_runs = true;   // read by the new core only; the frozen runner ignores it
  (void)new_core_ref;
  return o;
}

bool hasBrace(const std::string& in) { return in.find('{') != std::string::npos; }

rt::Result runReference(const rt::Scenario& sc2, bool new_core_ref) {
  return new_core_ref ? fake::runSerial(sc2) : refw::runSerial(sc2);
}

const char* const kKnown[] = {"LIST", "SELECT", "COMPILE", "SAVE", "LOAD", "DELETE", "CAPTURE", "SWEEP", "COMP",
                              "START", "STOP", "STAT", "STALLTEST", "ISRCOST", "RPM"};
bool knownWord(const std::string& w) {
  for (const char* k : kKnown) {
    if (w.size() != strlen(k)) continue;
    bool eq = true;
    for (size_t i = 0; i < w.size(); ++i) if ((w[i] & ~0x20) != k[i]) eq = false;
    if (eq) return true;
  }
  return false;
}

struct Built {
  rt::Scenario sc;
  std::vector<uint32_t> pos;
  bool brace = false;
};

Built makeBuilt(Rng& r) {
  static const char* const lines[] = {"START\n", "STOP\n", "STAT\n", "RPM 900\n", "RPM x\n", "n\n", "N\n", "FOO bar\n",
                                      "SELECT sixty_minus_two\n", "SAVE foo\n", "s\n", "X\n", "\n", "LOAD foo\n",
                                      "SWEEP 1000 3000 1 500\n", "ISRCOST\n"};
  static const uint8_t bins[] = {0x00, 0x01, 0x03, 0x1b, 0x7f, 0x80, 0xff, ';', '!', '.', ',', ':'};
  Built b;
  std::string in;
  auto someLines = [&]() { const uint32_t n = r.below(4); for (uint32_t i = 0; i < n; ++i) in += lines[r.below(sizeof lines / sizeof *lines)]; };
  someLines();
  const uint32_t runs = 1 + r.below(3);
  for (uint32_t k = 0; k < runs; ++k) {
    std::string w;
    do {
      w.clear();
      const uint32_t len = 2 + r.below(19);
      w += (char)(r.chance(50) ? 'a' + r.below(26) : 'A' + r.below(26));
      static const char alpha[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-";
      while (w.size() < len) w += alpha[r.below(sizeof alpha - 1)];
    } while (knownWord(w));
    in += w;
    b.pos.push_back((uint32_t)in.size());
    const uint32_t t = r.below(10);
    if (t < 3) in += "\n";
    else if (t < 5) in += "\r";
    else if (t < 6) in += "\r\n";
    else if (t < 8) in += (char)bins[r.below(sizeof bins)];
    else { in += frameToken(r); b.brace = true; }
    // a '{' terminator is followed by its frame: frameToken starts with '{'
    if (t >= 8) { /* the frame carries its own LF */ }
    someLines();
  }
  // A frame token is the terminator itself: pos was taken before it, which is its first byte.
  static const uint32_t gaps[] = {1, 3, 10, 50, 1000, 2001};
  uint32_t at = 0;
  for (unsigned char ch : in) {
    if (r.below(40) == 0) at += gaps[r.below(sizeof gaps / sizeof *gaps)];
    b.sc.sched.push_back({at, ch});
  }
  addFaults(r, &b.sc);
  b.sc.rpm = r.next();
  return b;
}

}  // namespace

static void testBuiltU5() {
  const uint32_t seed = 0x15D1FF03u;
  const int kStreams = 50000;
  Counter c;
  int bad_runs = 0;
  for (int i = 0; i < kStreams; ++i) {
    Rng r{0xA24BAED4963EE407ull ^ ((uint64_t)seed << 24) ^ ((uint64_t)i * 0x9E3779B97F4A7C15ull)};
    const Built b = makeBuilt(r);
    rt::Scenario sc = b.sc;
    sc.legacy_runs = false;
    std::vector<uint32_t> got;
    const rt::Result n = fake::runSerialPos(sc, &got);
    std::vector<std::string> d;
    if (got != b.pos) {   // the rule did not fire where the stream was built to make it fire
      ++bad_runs;
      d.push_back("positions built=" + std::to_string(b.pos.size()) + " reported=" + std::to_string(got.size()));
    }
    if (n.word_runs != b.pos.size()) d.push_back("word_runs " + std::to_string(n.word_runs));
    const bool nc = b.brace || hasBrace(inputOf(b.sc));
    const rt::Result o = runReference(withInserted(b.sc, b.pos, nc), nc);
    for (const std::string& x : compare(o, n, true)) d.push_back(x);
    c.note("u5-built", i, inputOf(sc), d);
  }
  printf("u5 built streams=%d mismatches=%d\n", c.run, c.mismatches);
  CHECK_EQ(c.mismatches, 0);
  CHECK_EQ(bad_runs, 0);
}

static void testRandomU5(bool braces) {
  const uint32_t seed = braces ? 0x15D1FF05u : 0x15D1FF04u;
  const int kStreams = 200000;
  // Floors: 80 % of the counts measured on the first green run (measured: plain alphabet 103,982 rejecting /
  // 96,018 clean; brace alphabet 108,775 / 91,225).
  const int kFloorRejecting = braces ? FLOOR_BRACE_REJ : FLOOR_RAND_REJ;
  const int kFloorClean = braces ? FLOOR_BRACE_CLEAN : FLOOR_RAND_CLEAN;
  Counter c;
  int rejecting = 0, clean = 0, bad_positions = 0, wait_straddles = 0;
  for (int i = 0; i < kStreams; ++i) {
    Rng r{0x9E3779B97F4A7C15ull ^ ((uint64_t)seed << 24) ^ ((uint64_t)i * 0x2545F4914F6CDD1Dull)};
    rt::Scenario sc = makeSerial(r, braces);
    sc.legacy_runs = false;
    const std::string in = inputOf(sc);
    std::vector<uint32_t> pos;
    std::vector<std::pair<uint32_t, uint32_t>> sleeps;
    const rt::Result n = fake::runSerialPos(sc, &pos, &sleeps);
    std::vector<std::string> d;
    for (size_t k = 0; k < pos.size(); ++k) {
      if (!legitimateRun(in, pos[k]) || (k && pos[k] <= pos[k - 1])) { ++bad_positions; d.push_back("illegitimate run position " + std::to_string(pos[k])); }
    }
    if (n.word_runs != pos.size()) d.push_back("word_runs does not match the reported positions");
    pos.empty() ? ++clean : ++rejecting;
    // The frozen code counts the inserted bytes in a pending legacy payload wait ('r' needs 6 bytes,
    // 'c' 21) once the insertion point has arrived; the new-core fake does not (rt::Arrival.synth).
    // Those streams therefore take the new core with legacy_runs true as the reference, as the `{`
    // streams do. That reference is pinned to the frozen code by testRandomSerial.
    bool straddles = false;
    for (const auto& w : sleeps) for (uint32_t q : pos) if (w.first <= q && q < w.second) straddles = true;
    if (straddles) ++wait_straddles;
    const bool nc = braces || hasBrace(in) || straddles;
    const rt::Result o = runReference(withInserted(sc, pos, nc), nc);
    for (const std::string& x : compare(o, n, true)) d.push_back(x);
    if (!d.empty() && c.mismatches < 2) {   // schedule and run positions of the first failures
      std::string t;
      for (size_t k = 0; k < sc.sched.size(); ++k) if (k == 0 || sc.sched[k].at != sc.sched[k - 1].at) t += "[" + std::to_string(k) + "@" + std::to_string(sc.sched[k].at) + "]";
      std::string ps;
      for (uint32_t q : pos) ps += std::to_string(q) + " ";
      printf("  detail stop_ms=%u arrivals=%s runs_end_at=%s\n", sc.stop_ms, t.c_str(), ps.c_str());
    }
    c.note(braces ? "u5-brace" : "u5-random", i, in, d);
  }
  printf("u5 %s streams=%d rejecting=%d clean=%d floors=%d,%d mismatches=%d bad_positions=%d new_core_ref_for_waits=%d\n", braces ? "brace" : "random",
         c.run, rejecting, clean, kFloorRejecting, kFloorClean, c.mismatches, bad_positions, wait_straddles);
  CHECK_EQ(c.mismatches, 0);
  CHECK_EQ(bad_positions, 0);
  CHECK(rejecting >= kFloorRejecting && kFloorRejecting > 0);
  CHECK(clean >= kFloorClean && kFloorClean > 0);
}

static void testRandomJson() {
  const uint32_t seed = 0x15D1FF02u;
  const int kLines = 100000;
  Counter c;
  for (int i = 0; i < kLines; ++i) {
    Rng r{0xD1B54A32D192ED03ull ^ ((uint64_t)seed << 24) ^ ((uint64_t)i * 0x9E3779B97F4A7C15ull)};
    const std::string line = makeJson(r);
    rt::Scenario sc;
    addFaults(r, &sc);
    bool bad_emit = false;
    const rt::Result o = refw::runJson(sc, line.c_str());
    const rt::Result n = fake::runJson(sc, line.c_str(), &bad_emit);
    std::vector<std::string> d = compare(o, n, false);
    if (bad_emit) d.push_back("emit without a terminating NUL");
    c.note("json", i, line, d);
  }
  printf("json lines=%d mismatches=%d seed=%u\n", c.run, c.mismatches, seed);
  CHECK_EQ(c.mismatches, 0);
}

int main() {
  testGoldenOnReference();
  testCorpus();
  testRandomSerial();
  testBuiltU5();
  testRandomU5(false);
  testRandomU5(true);
  testRandomJson();
  return sigtest::finish("test_app_dispatch_diff");
}
