// test_stall_detect.cpp - host test for lib/ckp_gen/StallDetect.h (cycle 14, G1).
// Build (repo root):
//   g++ -std=c++17 -Wall -Wextra -pedantic -Ilib/ckp_gen test/test_stall_detect.cpp

#include <stdint.h>
#include <stdio.h>

#include "SlotPeriod.h"
#include "StallDetect.h"

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond, ...)                                  \
  do {                                                    \
    ++g_checks;                                           \
    if (!(cond)) {                                        \
      ++g_failures;                                       \
      if (g_failures <= 20) {                             \
        printf("FAIL %s:%d: ", __FILE__, __LINE__);       \
        printf(__VA_ARGS__);                              \
        printf("\n");                                     \
      }                                                   \
    }                                                     \
  } while (0)

using namespace stall_detect;
static const uint32_t HZ = 40000000u;

static Sample mk(uint32_t now, uint64_t tok, uint64_t bound, bool sup = true, bool rearm = false) {
  return Sample{now, tok, bound, HZ, sup, rearm};
}

static void testLimits() {
  struct L { uint64_t ticks; uint64_t us; };
  static const L v[] = {{40, 500004},        {741, 500076},       {1111, 500112},
                        {3333, 500336},      {6667, 500668},      {25000, 502500},
                        {200000, 520000},    {6000000, 1100000},  {480000000ULL, 48500000}};
  for (const L& l : v)
    CHECK(limitUs(l.ticks, HZ) == l.us, "limitUs(%llu) got %llu", (unsigned long long)l.ticks,
          (unsigned long long)limitUs(l.ticks, HZ));
  CHECK(limitUs(741, 0) == ~0ull, "limitUs hz 0");
  CHECK(limitUs(0x100000000ull, HZ) == ~0ull, "limitUs bound above 32 bits");
  CHECK(limitUs(0xFFFFFFFFull, HZ) != ~0ull, "limitUs bound at 32 bits");
}

static void testSequence() {
  State s;
  CHECK(step(s, mk(0, 5, 741)) == Event::None, "first poll primes");
  uint32_t now = 0;
  Event ev = Event::None;
  int stalled = 0;
  while (now < 600000) {
    now += 100000;
    ev = step(s, mk(now, 5, 741));
    if (now < 600000) CHECK(ev == Event::None, "none before limit at %u", (unsigned)now);
    if (ev == Event::Stalled) ++stalled;
  }
  CHECK(ev == Event::Stalled && now == 600000, "Stalled at 600000");
  noteRecovery(s, 600000, 741);
  int persisting = 0;
  for (now = 700000; now <= 1100000; now += 100000)
    CHECK(step(s, mk(now, 5, 741)) == Event::None, "none until Persisting at %u", (unsigned)now);
  ev = step(s, mk(1200000, 5, 741));
  CHECK(ev == Event::Persisting, "Persisting at 1200000");
  if (ev == Event::Persisting) ++persisting;
  for (now = 1300000; now <= 5000000; now += 100000) {
    ev = step(s, mk(now, 5, 741));
    if (ev == Event::Stalled) ++stalled;
    if (ev == Event::Persisting) ++persisting;
  }
  CHECK(stalled == 1, "Stalled once");
  CHECK(persisting == 1, "Persisting once");
  CHECK(step(s, mk(5100000, 6, 741)) == Event::Resumed, "Resumed on new token");
  CHECK(step(s, mk(5200000, 6, 741)) == Event::None, "quiet after Resumed");
}

static void testNoRecoveryNeverPersists() {
  State s;
  step(s, mk(0, 1, 741));
  int stalled = 0, other = 0;
  for (uint32_t now = 100000; now < 20000000; now += 100000) {
    Event e = step(s, mk(now, 1, 741));
    if (e == Event::Stalled) ++stalled; else if (e != Event::None) ++other;
  }
  CHECK(stalled == 1 && other == 0, "report-only mode: one Stalled, no Persisting");
}

static void testClockWrap() {
  State s;
  const uint32_t t0 = 0xFFFFFF00u;
  step(s, mk(t0, 9, 741));
  CHECK(step(s, mk(t0 + 400000u, 9, 741)) == Event::None, "no stall across wrap, 400 ms");
  CHECK(step(s, mk(t0 + 500000u, 9, 741)) == Event::None, "no stall at 500 ms");
  CHECK(step(s, mk(t0 + 600000u, 9, 741)) == Event::Stalled, "Stalled across wrap");
}

static void testCleared() {
  for (int mode = 0; mode < 2; ++mode) {  // 0 = !supervised, 1 = rearmed
    State s;
    step(s, mk(0, 3, 741));
    // not stalled: no Cleared
    Sample q = mk(100000, 3, 741, mode != 0, mode == 1);
    CHECK(step(s, q) == Event::None, "mode %d: None when not stalled", mode);
    // stall it
    State t;
    step(t, mk(0, 3, 741));
    CHECK(step(t, mk(600000, 3, 741)) == Event::Stalled, "mode %d: stalled", mode);
    CHECK(step(t, mk(700000, 3, 741, mode != 0, mode == 1)) == Event::Cleared,
          "mode %d: Cleared when stalled", mode);
    CHECK(!t.stalled && !t.recover_spent && !t.persist_reported, "mode %d: flags cleared", mode);
    CHECK(step(t, mk(800000, 3, 741, mode != 0, mode == 1)) == Event::None,
          "mode %d: Cleared once", mode);
  }
  // rearmed re-primes: detection restarts from the re-arm poll.
  State s;
  step(s, mk(0, 3, 741));
  step(s, mk(400000, 3, 741, true, true));
  CHECK(step(s, mk(800000, 3, 741)) == Event::None, "rearm restarts the window");
  CHECK(step(s, mk(1000000, 3, 741)) == Event::Stalled, "stall measured from the re-arm poll");
  // unsupervised then supervised primes again
  State u;
  step(u, mk(0, 3, 741));
  step(u, mk(100, 3, 741, false));
  CHECK(!u.primed, "unsupervised unprimes");
  CHECK(step(u, mk(10000000, 3, 741)) == Event::None, "re-primes after unsupervised");
}

// --- randomised virtual timer ------------------------------------------------------------
struct Rng {
  uint64_t s;
  uint32_t next() { s = s * 6364136223846793005ULL + 1442695040888963407ULL; return (uint32_t)(s >> 33); }
  uint32_t range(uint32_t lo, uint32_t hi) { return lo + next() % (hi - lo + 1u); }
};

// Reload-carried period: the written period applies from the next reload.
struct VTimer {
  uint64_t now = 0;        // ticks
  uint64_t next_alarm = 0; // ticks
  uint64_t cur = 0, pending = 0;
  uint64_t alarms = 0;
  bool frozen = false;
  void start(uint64_t p) { cur = pending = p; next_alarm = now + p; }
  void advance(uint64_t dt) {
    now += dt;
    if (frozen || next_alarm > now) return;
    const uint64_t n = 1u + (now - next_alarm) / pending;
    alarms += n;
    // the in-flight slot ended at next_alarm with length cur; later slots use pending
    next_alarm = next_alarm + cur + (n - 1u) * pending;
    cur = pending;
  }
};

static void testRandomised() {
  Rng rng{20261216ULL};
  VTimer vt;
  State s;
  uint64_t period = 1111, window_max = 1111;
  vt.start(period);
  const uint32_t clock0 = 0xFFF00000u;  // the 32-bit clock wraps during the run
  int events = 0;
  const int kPolls = 12000;
  for (int i = 0; i < kPolls; ++i) {
    if (rng.range(0, 3) == 0) {  // task writes a new period (rejected requests keep the old one)
      const uint32_t rpm = rng.range(10, 6000);
      const uint16_t slots = (uint16_t)rng.range(1, 1080);
      const uint16_t deg = rng.range(0, 1) ? 720 : 360;
      const uint64_t t = slot_period::ticksPerSlot(rpm, slots, deg, HZ);
      if (slot_period::periodAllowed(t, HZ)) {
        vt.pending = t;
        period = t;
        if (t > window_max) window_max = t;
      }
    }
    const uint32_t r = rng.range(0, 99);
    const uint64_t dt_us = r < 10 ? 10000u : r < 15 ? 2000000u : 100000u;
    vt.advance(dt_us * 40u);
    const uint32_t now_us = clock0 + (uint32_t)(vt.now / 40u);
    const Event e = step(s, mk(now_us, vt.alarms, window_max));
    window_max = period;
    if (e != Event::None) { ++events; CHECK(false, "poll %d: unexpected event %d", i, (int)e); }
  }
  CHECK(events == 0, "randomised run returned %d event(s)", events);
}

static void testFrozen() {
  Rng rng{77ULL};
  for (int trial = 0; trial < 200; ++trial) {
    const uint32_t rpm = rng.range(10, 6000);
    const uint16_t slots = (uint16_t)rng.range(1, 1080);
    const uint16_t deg = rng.range(0, 1) ? 720 : 360;
    uint64_t t = slot_period::ticksPerSlot(rpm, slots, deg, HZ);
    if (!slot_period::periodAllowed(t, HZ)) continue;
    VTimer vt;
    State s;
    vt.start(t);
    const uint32_t clock0 = rng.next();
    const uint32_t poll_us = rng.range(0, 1) ? 100000u : 10000u;
    uint32_t last_progress_us = 0;
    uint64_t last_tok = ~0ull;
    bool primed_seen = false;
    for (int i = 0; i < 50; ++i) {
      vt.advance((uint64_t)poll_us * 40u);
      const uint32_t now_us = clock0 + (uint32_t)(vt.now / 40u);
      CHECK(step(s, mk(now_us, vt.alarms, t)) == Event::None, "trial %d warmup", trial);
      if (vt.alarms != last_tok) { last_tok = vt.alarms; last_progress_us = now_us; }
      primed_seen = true;
    }
    CHECK(primed_seen, "primed");
    vt.frozen = true;
    const uint64_t limit = limitUs(t, HZ);
    bool got = false;
    for (int i = 0; i < 2000000 && !got; ++i) {
      vt.advance((uint64_t)poll_us * 40u);
      const uint32_t now_us = clock0 + (uint32_t)(vt.now / 40u);
      const Event e = step(s, mk(now_us, vt.alarms, t));
      if (vt.alarms != last_tok) { last_tok = vt.alarms; last_progress_us = now_us; }
      if (e == Event::Stalled) {
        got = true;
        const uint32_t since = now_us - last_progress_us;
        CHECK((uint64_t)since <= limit + poll_us, "trial %d stalled late: %u > %llu", trial,
              (unsigned)since, (unsigned long long)(limit + poll_us));
        CHECK((uint64_t)since > limit, "trial %d stalled early", trial);
      }
    }
    CHECK(got, "trial %d: frozen timer never reported Stalled", trial);
  }
}

int main() {
  testLimits();
  testSequence();
  testNoRecoveryNeverPersists();
  testClockWrap();
  testCleared();
  testRandomised();
  testFrozen();
  if (g_failures == 0) {
    printf("test_stall_detect: %d checks, 0 failure(s)\n", g_checks);
    return 0;
  }
  printf("test_stall_detect: %d checks, %d failure(s)\n", g_checks, g_failures);
  return 1;
}
