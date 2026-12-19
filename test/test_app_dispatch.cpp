// test_app_dispatch.cpp - core/app_core/Dispatch.{h,cpp} (cycle 15, plan 15 §6.4, §6.10; M1-M35).
// Written in G1; red until G2 lands Dispatch.cpp and its siblings.
//
// Golden tables T (text), L (legacy), Q (detector quirks, F4), J (NDJSON and serial `{` lines),
// F (faults), E (emit counts) live in test/app_golden.h; they state the expected bytes
// independently of the new code and were run against the frozen 1659031 code (old_ok rows).
// This file adds: dispatchText direct calls, the text-balance and emit-contract checks on every
// row, and the serial-JSON property (rev 2).
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "app_core/Dispatch.h"
#include "app_fake_host.h"
#include "app_golden.h"
#include "sig_test_util.h"

static void report(const std::string& row, const std::vector<std::string>& d) {
  for (const std::string& s : d) {
    sigtest::fail(__FILE__, __LINE__, ("row [" + row + "] " + s).c_str());
  }
}

static void testGolden() {
  int n = 0;
  for (const golden::Row& r : golden::rows()) {
    ++n;
    bool bad_emit = false;
    const rt::Result got = r.json ? fake::runJson(r.sc, r.line.c_str(), &bad_emit)
                                  : fake::runSerial(r.sc, &bad_emit);
    ++sigtest::checks();
    const std::vector<std::string> d = golden::diff(r, got, true);
    report(r.name, d);
    CHECK(!bad_emit);       // Host::emit always gets bytes[n] == '\0'
    sigtest::checks() += (int)d.size();
  }
  printf("golden rows run: %d\n", n);
}

static void testDispatchTextDirect() {
  rt::Scenario sc;
  fake::Fake f(sc);
  app::SerialSession s;
  app::serialBegin(&s);
  CHECK_EQ(s.line_len, 0);
  CHECK_EQ(s.legacy_idx, 0);
  CHECK(!s.in_text_mode && !s.text_mode_decided && !s.json_mode);
  app::dispatchText(&s, "RPM 5", f.host);
  CHECK(f.r.out == "OK\r\n");
  CHECK(f.r.cmds.size() == 1 && f.r.cmds[0] == "rpm 5");
  f.r.out.clear();
  app::dispatchText(&s, "  SELECT nope", f.host);   // leading blanks are skipped
  CHECK(f.r.out == "ERR unknown key nope\n");
  f.r.out.clear();
  app::dispatchText(&s, "", f.host);                 // an empty line does nothing
  app::dispatchText(&s, "   ", f.host);
  CHECK(f.r.out.empty());
}

// M26b: LOAD must submit the text it read; a null text is a counted failure here, not a crash.
static void testLoadSubmitsText() {
  rt::Scenario sc;
  sc.store["foo"] = "DSL TEXT";
  fake::Fake f(sc);
  app::SerialSession s;
  app::serialBegin(&s);
  app::dispatchText(&s, "LOAD foo", f.host);
  CHECK(f.r.out == "OK\r\n");
  CHECK_EQ((int)f.r.cmds.size(), 1);
  if (f.r.cmds.size() == 1) {
    CHECK(f.r.cmds[0].find("<null>") == std::string::npos);
    CHECK(f.r.cmds[0] == "load DSL TEXT");
  }
}

static void testSerialNotReady() {
  rt::Scenario sc = rt::bytes("START\n");
  fake::Fake f(sc);
  f.serial_open = false;
  app::SerialSession s;
  app::serialBegin(&s);
  CHECK_EQ(app::serialPoll(&s, f.io, f.host), 0);   // `if (!Serial) return 0`
  CHECK(f.r.out.empty() && f.r.cmds.empty());
  CHECK_EQ(f.next, 0);
}

static void testHandledCount() {
  rt::Scenario sc = rt::bytes("START\nSTOP\nn\n");
  fake::Fake f(sc);
  app::SerialSession s;
  app::serialBegin(&s);
  // START, STOP, n (flushed by LF), the LF as a no-op opcode
  CHECK_EQ(app::serialPoll(&s, f.io, f.host), 4);
  CHECK_EQ(app::serialPoll(&s, f.io, f.host), 0);
}

// ---- serial-JSON property (plan 15 §6.10, rev 2) ------------------------------------------------
// A stream is a list of segments, each of which leaves the pump idle (no buffered letters, no
// pending payload) so that the next segment starts at a command boundary. The expectation is
// built from the pieces: non-JSON segments go through serialPoll one by one on the same session
// and fake; a JSON segment goes straight to dispatchJson with the CR/LF removed. The whole stream
// through serialPoll in one piece must give exactly the same bytes, commands, drops, balance and
// final state. That shows: a `{` at a boundary yields what dispatchJson yields, and the pump
// continues in text/legacy mode after it.
namespace {

struct Rng {
  uint64_t s;
  uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (uint32_t)(s >> 11); }
  uint32_t below(uint32_t n) { return next() % n; }
};

struct Seg { std::string bytes; bool json; std::string frame; };

std::string rpick(Rng& r, const std::vector<std::string>& v) { return v[r.below((uint32_t)v.size())]; }

Seg makeSeg(Rng& r) {
  static const std::vector<std::string> text = {
      "START\n", "STOP\n", "STAT\n", "STALLTEST\n", "ISRCOST\n", "RPM 3000\n", "RPM -5\n", "RPM x\n",
      "LIST\n", "SELECT sixty_minus_two\n", "SELECT nope\n", "COMPILE a b c\n", "SAVE user/foo\n",
      "LOAD foo\n", "LOAD zz\n", "DELETE foo\n", "CAPTURE START\n", "CAPTURE STOP\n",
      "SWEEP 1000 3000 1 500\n", "SWEEP 1 2\n", "COMP x\n", "FOO bar\n", "start\n", "rpm 7\n"};
  static const std::vector<std::string> idle = {"\n", "\r\n", "\r", "\x01", " ", "\t"};
  static const std::vector<std::string> legacy = {"n\n", "N\n", "p\n", "P\n", "R\n", "X\n", "L\n", "a\n", "s\n", "C\n"};
  static const std::vector<std::string> payload = {
      std::string("S\x03", 2), std::string("S\x3f", 2), std::string("S\x40", 2), std::string("S\xff", 2),
      std::string("r\x01\xF4\x13\x88\x03\xE8", 7), std::string("r\x02\x01\x02\x03\x04\x05", 7),
      std::string("c\x01") + std::string(20, '\x02'), std::string("S{", 2), std::string("r{abcde", 7),
      "COMPILE {x}\n", "COMPILE {\"t\":\"start\"}\n", "SELECT {x}\n"};
  static const std::vector<std::string> json = {
      "{\"t\":\"rpm\",\"v\":900,\"id\":3}", "{\"t\":\"rpm\"}", "{\"t\":\"start\"}", "{\"t\":\"stop\",\"id\":1}",
      "{\"t\":\"invert\",\"v\":1}", "{\"t\":\"selBuiltin\",\"i\":5}", "{\"t\":\"selBuiltin\",\"i\":-1}",
      "{\"t\":\"selNamed\",\"key\":\"sixty_minus_two\"}", "{\"t\":\"selNamed\",\"key\":\"nope\"}",
      "{\"t\":\"loadDsl\",\"src\":\"a b\"}", "{\"t\":\"loadDsl\"}", "{\"t\":\"sweep\",\"lo\":1,\"hi\":2,\"mode\":1,\"iv\":3}",
      "{\"t\":\"comp\"}", "{\"t\":\"capStart\",\"revs\":4}", "{\"t\":\"capStop\"}",
      "{\"t\":\"save\",\"key\":\"k\",\"src\":\"s\"}", "{\"t\":\"save\"}", "{\"t\":\"hello\"}", "{}", "{",
      "{\"t\":\"\\start\"}", "{\"t\":\"rpm\",\"v\":99999999999}"};
  Seg g;
  const uint32_t k = r.below(100);
  if (k < 30) { g.bytes = rpick(r, text); g.json = false; }
  else if (k < 38) { g.bytes = rpick(r, idle); g.json = false; }
  else if (k < 55) { g.bytes = rpick(r, legacy); g.json = false; }
  else if (k < 65) { g.bytes = rpick(r, payload); g.json = false; }
  else {
    g.json = true;
    g.frame = rpick(r, json);
    g.bytes = g.frame + (r.below(4) == 0 ? "\r\n" : "\n");
  }
  return g;
}

void faults(Rng& r, rt::Scenario* sc) {
  const uint32_t n = 12 + r.below(30);
  for (uint32_t i = 0; i < n; ++i) {
    sc->submit_fail.push_back(r.below(7) == 0);
    sc->alloc_fail.push_back(r.below(9) == 0);
  }
  static const char* names[] = {"foo", "bar"};
  for (const char* nm : names)
    if (r.below(2)) sc->store[nm] = std::string(r.below(40), 'd');
  sc->rpm = r.next();
}

}  // namespace

static void testSerialJsonProperty() {
  const uint32_t seed = 0x15A50001u;
  const int kStreams = 50000;
  int mismatches = 0;
  for (int n = 0; n < kStreams; ++n) {
    Rng r{0x9E3779B97F4A7C15ull ^ ((uint64_t)seed << 20) ^ (uint64_t)n * 2654435761u};
    std::vector<Seg> segs;
    const uint32_t count = 1 + r.below(8);
    for (uint32_t i = 0; i < count; ++i) segs.push_back(makeSeg(r));

    rt::Scenario base;
    faults(r, &base);

    // whole stream, one pump
    std::string all;
    for (const Seg& g : segs) all += g.bytes;
    rt::Scenario sa = base;
    for (unsigned char ch : all) sa.sched.push_back({0, ch});
    bool bad_a = false;
    const rt::Result a = fake::runSerial(sa, &bad_a);

    // piece by piece on one fake and one session
    fake::Fake f(base);
    app::SerialSession ses;
    app::serialBegin(&ses);
    int handled = 0;
    for (const Seg& g : segs) {
      if (g.json) {
        app::dispatchJson(g.frame.c_str(), f.host);
      } else {
        for (unsigned char ch : g.bytes) f.sc.sched.push_back({f.now, ch});
        handled += f.pump(&ses);
      }
    }
    const rt::Result b = f.result(&ses);

    const bool same = a.out == b.out && a.cmds == b.cmds && a.drops == b.drops && a.allocs == b.allocs &&
                      a.frees == b.frees && a.saves == b.saves && a.legacy_idx == b.legacy_idx &&
                      a.left == b.left && a.store == b.store && a.calls == b.calls && !bad_a &&
                      a.allocs == a.frees;
    if (!same) {
      ++mismatches;
      if (mismatches <= 5) {
        std::string hex;
        char t[8];
        for (unsigned char ch : all) { snprintf(t, sizeof t, "%02x", ch); hex += t; }
        printf("serial-json mismatch #%d seed=%u stream=%s\n", n, seed, hex.c_str());
      }
    }
    ++sigtest::checks();
  }
  printf("serial-json streams=%d mismatches=%d seed=%u\n", kStreams, mismatches, seed);
  CHECK_EQ(mismatches, 0);
}

int main() {
  testGolden();
  testDispatchTextDirect();
  testLoadSubmitsText();
  testSerialNotReady();
  testHandledCount();
  testSerialJsonProperty();
  return sigtest::finish("test_app_dispatch");
}
