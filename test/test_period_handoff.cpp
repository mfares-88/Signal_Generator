// test_period_handoff.cpp - host test for the reload-carried period scheme (cycle 14, G1).
// A virtual timer models the GPTimer behaviour assumed by plan 14 (F9, F10): counter, alarm,
// load, alarm_en cleared by hardware at the alarm, auto-reload, and an ISR service that sets
// alarm_en again. It proves the scheme and the stall detector under both readings of F10; it
// does not prove the hardware.
// Build (repo root):
//   g++ -std=c++17 -Wall -Wextra -pedantic -Ilib/ckp_gen test/test_period_handoff.cpp

#include <stdint.h>
#include <stdio.h>

#include <vector>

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

using slot_period::kAlarmTicks;
static const uint64_t K = kAlarmTicks;
static const uint64_t NEVER = ~0ull;
static const uint32_t HZ = slot_period::kTimerHz;
// Bench measurement (cycle 14 G9): a reload-carried slot lasts (K - R) + 2 ticks. Deliberately
// NOT taken from SlotPeriod.h, so the header constant and the hardware model are independent.
static const uint64_t kModelOverheadTicks = 2;

struct Rng {
  uint64_t s;
  uint32_t next() { s = s * 6364136223846793005ULL + 1442695040888963407ULL; return (uint32_t)(s >> 33); }
  uint64_t range(uint64_t lo, uint64_t hi) {  // inclusive
    const uint64_t r = ((uint64_t)next() << 31) ^ next();
    return lo + r % (hi - lo + 1u);
  }
};

struct Rec { uint64_t t; uint64_t load_at_alarm; uint64_t req_at_alarm; };

struct HwTimer {
  uint64_t t = 0, count = 0, alarm = 0, load = 0, req = 0;
  bool alarm_en = false, auto_reload = true, fires_when_past = false;
  uint64_t isr_at = NEVER, isr_delay = 0;
  std::vector<Rec> recs;
  uint64_t violations = 0;

  uint64_t alarmTime() const {
    if (!alarm_en) return NEVER;
    if (alarm > count) return t + (alarm - count);
    return fires_when_past ? t + 1u : NEVER;
  }
  // Task write as the driver does it (F6): load, alarm = K, auto-reload, alarm_en = 1.
  // ticks is the period the caller asked for; the reload value comes from planPeriod.
  void writeReload(uint64_t ticks);
  void armFresh(uint64_t ticks);  // stop, program, set count to R, start: first slot is K - R
  void runUntil(uint64_t target) {
    for (;;) {
      const uint64_t a = alarmTime();
      const uint64_t e = a < isr_at ? a : isr_at;
      if (e == NEVER || e > target) break;
      count += e - t;
      t = e;
      if (e == a) {
        recs.push_back({t, load, req});
        alarm_en = false;
        if (auto_reload) count = load - kModelOverheadTicks;  // reload costs 2 ticks
        isr_at = t + isr_delay;
      } else {
        alarm_en = true;
        isr_at = NEVER;
      }
      if (count > K) ++violations;
    }
    count += target - t;
    t = target;
    if (count > K) ++violations;
  }
  void runToAlarms(size_t n) {
    while (recs.size() < n) {
      const uint64_t a = alarmTime();
      const uint64_t e = a < isr_at ? a : isr_at;
      if (e == NEVER) return;
      runUntil(e);
    }
  }
};

static uint64_t randTicks(Rng& r) {
  switch (r.next() % 6) {
    case 0: return 740 + r.next() % 4;
    case 1: return r.range(740, 5000);
    case 2: return r.range(740, 200000);
    case 3: return r.range(740, 6000000);
    case 4: return r.range(740, 480000000ULL);
    default: return r.range(740, K - 1u);
  }
}
static uint64_t reloadFor(uint64_t ticks) {
  const slot_period::AlarmPlan p = slot_period::planPeriod(ticks);
  CHECK(p.valid && p.alarm_count == K, "planPeriod(%llu)", (unsigned long long)ticks);
  return p.reload_count;
}
void HwTimer::writeReload(uint64_t ticks) {
  load = reloadFor(ticks); req = ticks; alarm = K; auto_reload = true; alarm_en = true;
}
void HwTimer::armFresh(uint64_t ticks) { writeReload(ticks); count = load; }

// H1: one task write at a random phase; old slot keeps its length, next slot is new.
static void testH1() {
  Rng rng{14001ULL};
  int bad = 0;
  for (int i = 0; i < 100000; ++i) {
    const uint64_t p0 = randTicks(rng), p1 = randTicks(rng);
    HwTimer hw;
    hw.armFresh(p0);
    const uint64_t first = p0 - kModelOverheadTicks;  // armFresh: counter starts at R, no overhead
    const uint64_t w = rng.range(1, first - 1);  // strictly inside the first slot
    hw.runUntil(w);
    hw.writeReload(p1);
    hw.runToAlarms(3);
    const bool ok = hw.violations == 0 && hw.recs.size() >= 3 && hw.recs[0].t == first &&
                    hw.recs[1].t - hw.recs[0].t == p1 && hw.recs[2].t - hw.recs[1].t == p1;
    if (!ok && ++bad <= 5) CHECK(false, "H1 trial %d p0=%llu p1=%llu w=%llu", i,
                                 (unsigned long long)p0, (unsigned long long)p1, (unsigned long long)w);
  }
  CHECK(bad == 0, "H1: %d bad trials", bad);
}

// H2: random write sequences; every slot length equals the load value at its start.
static void testH2() {
  Rng rng{14002ULL};
  int bad = 0;
  for (int i = 0; i < 100000; ++i) {
    const uint64_t p0 = randTicks(rng);
    HwTimer hw;
    hw.armFresh(p0);
    const int writes = 1 + (int)(rng.next() % 6);
    for (int k = 0; k < writes; ++k) {
      hw.runUntil(hw.t + rng.range(1, 3 * 5000));
      hw.writeReload(randTicks(rng));
    }
    hw.runToAlarms(hw.recs.size() + 2);
    bool ok = hw.violations == 0 && hw.recs.size() >= 1 && hw.recs[0].t == p0 - kModelOverheadTicks;
    for (size_t n = 1; ok && n < hw.recs.size(); ++n)
      ok = hw.recs[n].t - hw.recs[n - 1].t == hw.recs[n - 1].req_at_alarm;
    if (!ok && ++bad <= 5) CHECK(false, "H2 trial %d", i);
  }
  CHECK(bad == 0, "H2: %d bad trials", bad);
}

// H3: characterisation of the rejected scheme (alarm rewritten, reload 0): when the period
// gets shorter, the new alarm can already be at or below the count.
static void testH3() {
  Rng rng{14003ULL};
  int hits = 0;
  for (int i = 0; i < 100000; ++i) {
    const uint64_t p0 = randTicks(rng), p1 = randTicks(rng);
    const uint64_t phase = rng.range(0, p0 - 1);
    if (p1 <= phase) ++hits;  // new alarm value p1 <= count (= phase)
  }
  CHECK(hits >= 1, "H3: the rejected scheme never put the alarm at or below the count");
  CHECK(hits < 100000, "H3: sanity, not every trial hits");
}

// H4: ISR service later than one period.
static void runH4(bool fires_when_past, int* stalled_out, int* resumed_out, int* persisting_out) {
  const uint64_t period = 1111;
  HwTimer hw;
  hw.fires_when_past = fires_when_past;
  hw.isr_delay = 3 * period;
  hw.armFresh(period);
  stall_detect::State st;
  int stalled = 0, resumed = 0, persisting = 0;
  bool rearmed_done = false;
  for (int poll = 0; poll < 40; ++poll) {  // 100 ms polls, 4 s
    hw.runUntil(hw.t + 4000000ULL);         // 100 ms at 40 MHz
    const uint32_t now_us = (uint32_t)(hw.t / 40u);
    const stall_detect::Sample s{now_us, hw.recs.size(), period, HZ, true, false};
    const stall_detect::Event e = stall_detect::step(st, s);
    if (e == stall_detect::Event::Stalled) {
      ++stalled;
      if (!rearmed_done) {  // the engine's one re-arm; later alarms are served promptly
        hw.isr_delay = 0;
        hw.armFresh(period);
        stall_detect::noteRecovery(st, now_us, period);
        rearmed_done = true;
      }
    }
    if (e == stall_detect::Event::Resumed) ++resumed;
    if (e == stall_detect::Event::Persisting) ++persisting;
  }
  *stalled_out = stalled; *resumed_out = resumed; *persisting_out = persisting;
}

static void testH4() {
  int stalled = 0, resumed = 0, persisting = 0;
  runH4(false, &stalled, &resumed, &persisting);
  CHECK(stalled == 1, "H4 equality model: Stalled count %d", stalled);
  CHECK(resumed == 1, "H4 equality model: Resumed after re-arm, got %d", resumed);
  CHECK(persisting == 0, "H4 equality model: no Persisting after a good re-arm");
  runH4(true, &stalled, &resumed, &persisting);
  CHECK(stalled == 0 && resumed == 0 && persisting == 0,
        "H4 fires-when-past model: no stall (%d,%d,%d)", stalled, resumed, persisting);
}

// H4b: the equality model really loses alarms, and a re-arm brings them back.
static void testH4Counts() {
  HwTimer hw;
  hw.isr_delay = 3333;
  hw.armFresh(1111);
  hw.runUntil(400000000ULL);
  CHECK(hw.recs.size() == 1, "equality model: exactly one alarm then silence, got %zu", hw.recs.size());
  hw.isr_delay = 0;
  hw.armFresh(1111);
  hw.runUntil(hw.t + 111100);
  CHECK(hw.recs.size() == 101, "re-arm restores alarms, got %zu", hw.recs.size());
  HwTimer fp;
  fp.fires_when_past = true;
  fp.isr_delay = 3333;
  fp.armFresh(1111);
  fp.runUntil(40000000ULL);
  CHECK(fp.recs.size() > 1000, "fires-when-past model keeps producing alarms, got %zu", fp.recs.size());
}

// H5: the task write sets alarm_en = 1 at any phase, including the window between an alarm
// and its ISR service.
static void testH5() {
  Rng rng{14005ULL};
  int bad = 0, window_writes = 0;
  for (int i = 0; i < 100000; ++i) {
    const uint64_t p0 = randTicks(rng);
    HwTimer hw;
    hw.isr_delay = rng.range(1, 300);  // shorter than the shortest slot (740)
    hw.armFresh(p0);
    const int writes = 1 + (int)(rng.next() % 4);
    for (int k = 0; k < writes; ++k) {
      if (rng.next() % 2) {  // inside the alarm-to-ISR window
        hw.runToAlarms(hw.recs.size() + 1);
        hw.runUntil(hw.t + rng.range(0, hw.isr_delay - 1));
        if (!hw.alarm_en) ++window_writes;
      } else {
        hw.runUntil(hw.t + rng.range(1, 20000));
      }
      hw.writeReload(randTicks(rng));
    }
    hw.runToAlarms(hw.recs.size() + 3);
    bool ok = hw.violations == 0 && hw.recs.size() >= 3 && hw.recs[0].t == p0 - kModelOverheadTicks;
    for (size_t n = 1; ok && n < hw.recs.size(); ++n)
      ok = hw.recs[n].t - hw.recs[n - 1].t == hw.recs[n - 1].req_at_alarm;
    if (!ok && ++bad <= 5) CHECK(false, "H5 trial %d", i);
  }
  CHECK(bad == 0, "H5: %d bad trials", bad);
  CHECK(window_writes > 10000, "H5: only %d writes landed in the window", window_writes);
}

int main() {
  testH1();
  testH2();
  testH3();
  testH4();
  testH4Counts();
  testH5();
  if (g_failures == 0) {
    printf("test_period_handoff: %d checks, 0 failure(s)\n", g_checks);
    return 0;
  }
  printf("test_period_handoff: %d checks, %d failure(s)\n", g_checks, g_failures);
  return 1;
}
