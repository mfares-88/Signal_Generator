// test_slot_period.cpp - host test for lib/ckp_gen/SlotPeriod.h (cycle 12, G1).
// Integer-only oracles. Build (repo root):
//   g++ -std=c++17 -Wall -Wextra -Ilib/ckp_gen -Ilib/patterns test/test_slot_period.cpp

#include <stdint.h>
#include <stdio.h>

#include "SlotPeriod.h"
#include "builtin_tables_generated.h"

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

static_assert(slot_period::ticksPerSlot(6000, 720, 720, 40000000u) == 1111,
              "headline vector must be a constant expression");

static const uint32_t HZ = slot_period::kTimerHz;

struct Vec { uint32_t rpm; uint16_t slots; uint16_t deg; uint64_t ticks; };

static const Vec kVectors[] = {
    {6000, 720, 720, 1111},      {6000, 120, 360, 3333},   {3000, 120, 360, 6667},
    {800, 120, 360, 25000},      {800, 720, 720, 8333},    {3000, 240, 720, 6667},
    {6000, 240, 720, 3333},      {6000, 1080, 720, 741},   {100, 4, 360, 6000000},
    {10, 1, 720, 480000000ULL},  {1, 1, 720, 4800000000ULL}, {9600, 4000, 360, 63},
    {6000, 4096, 360, 98},       {6100, 10000, 360, 40},   {6000, 24576, 360, 40},
    {4294967295u, 65535, 360, 40}, {800, 120, 0, 40},      {0, 120, 360, 0},
    {800, 0, 360, 0},
};

// High timer_hz vectors (60 * timer_hz overflows 32 bits above 71.58 MHz). Expected values
// computed independently with python3 integer rounding, half up, floored at minTicks.
struct HzVec { uint32_t hz; uint32_t rpm; uint16_t slots; uint16_t deg; uint64_t ticks; };

static const HzVec kHzVectors[] = {
    {80000000u, 6000, 720, 720, 2222},      {80000000u, 800, 120, 360, 50000},
    {80000000u, 100, 4, 360, 12000000},     {80000000u, 6000, 24, 720, 66667},
    {80000000u, 1, 1, 720, 9600000000ULL},
    {4294967295u, 800, 120, 360, 2684355},  {4294967295u, 6000, 720, 720, 119305},
    {4294967295u, 6000, 1080, 720, 79536},  {4294967295u, 100, 4, 360, 644245094},
    {4294967295u, 10, 1, 720, 51539607540ULL},
};

// Today's formula (microsecond tick, truncating, 0 -> 1), copied for the P2 oracle.
static uint64_t legacyUs(uint32_t rpm, uint16_t slots, uint16_t deg) {
  uint64_t denom = 360ULL * rpm * slots;
  uint64_t us = 60000000ULL * deg / denom;
  return us == 0 ? 1 : us;
}

static uint64_t absDiff(uint64_t a, uint64_t b) { return a > b ? a - b : b - a; }

static void testVectors() {
  for (const Vec& v : kVectors) {
    uint64_t t = slot_period::ticksPerSlot(v.rpm, v.slots, v.deg, HZ);
    CHECK(t == v.ticks, "rpm=%u slots=%u deg=%u got %llu want %llu", (unsigned)v.rpm,
          (unsigned)v.slots, (unsigned)v.deg, (unsigned long long)t,
          (unsigned long long)v.ticks);
  }
  for (const HzVec& v : kHzVectors) {
    uint64_t t = slot_period::ticksPerSlot(v.rpm, v.slots, v.deg, v.hz);
    CHECK(t == v.ticks, "hz=%u rpm=%u slots=%u deg=%u got %llu want %llu", (unsigned)v.hz,
          (unsigned)v.rpm, (unsigned)v.slots, (unsigned)v.deg, (unsigned long long)t,
          (unsigned long long)v.ticks);
  }
  static_assert(slot_period::ticksPerSlot(6000, 720, 720, 80000000u) == 2222,
                "80 MHz must use a 64-bit numerator");
  CHECK(slot_period::minTicks(40000000u) == 40, "minTicks 40MHz");
  CHECK(slot_period::minTicks(1000000u) == 1, "minTicks 1MHz");
  CHECK(slot_period::minTicks(2500000u) == 3, "minTicks 2.5MHz ceil");
  CHECK(slot_period::minTicks(500000u) == 1, "minTicks 0.5MHz");
  CHECK(slot_period::minTicks(4294967295u) == 4295, "minTicks max hz");
  CHECK(slot_period::kPlaceholderTicks == 40000, "placeholder");
  CHECK(slot_period::ticksPerSlot(800, 120, 360, 0) == 0, "timer_hz 0");
}

static void testHeadline() {
  const uint64_t N = 60ULL * HZ * 720, D = 360ULL * 6000 * 720;
  uint64_t t = slot_period::ticksPerSlot(6000, 720, 720, HZ);
  CHECK(t == 1111, "headline ticks");
  CHECK(10000 * absDiff(t * D, N) <= N, "headline error > 0.01%%");
}

// P1 / P2 / P3 over the stated domain.
static void checkPoint(uint32_t hz, uint32_t rpm, uint32_t slots, uint16_t deg,
                       uint64_t* prev) {
  const uint64_t mult = hz / 1000000u;  // timer ticks per legacy microsecond tick
  const uint64_t N = 60ULL * hz * deg, D = 360ULL * rpm * slots;
  uint64_t t = slot_period::ticksPerSlot(rpm, (uint16_t)slots, deg, hz);
  if (t > mult) {
    CHECK(2 * absDiff(t * D, N) <= D, "P1 nearest rpm=%u slots=%u deg=%u", (unsigned)rpm,
          (unsigned)slots, (unsigned)deg);
  }
  uint64_t old = legacyUs(rpm, (uint16_t)slots, deg);
  CHECK(t >= mult * old && t <= mult * (old + 1), "P2 rpm=%u slots=%u deg=%u t=%llu old=%llu",
        (unsigned)rpm, (unsigned)slots, (unsigned)deg, (unsigned long long)t,
        (unsigned long long)old);
  if (*prev != 0) CHECK(t <= *prev, "P3 monotonic rpm=%u slots=%u deg=%u", (unsigned)rpm,
                        (unsigned)slots, (unsigned)deg);
  *prev = t;
}

static void testProperties(uint32_t hz) {
  // slots 1..1100 step 1, then to 24576 step 53, plus 4096, 24576, 65535.
  static const uint16_t degs[2] = {360, 720};
  for (uint16_t deg : degs) {
    for (uint32_t s = 1; s <= 24576; s += (s < 1100 ? 1 : 53)) {
      uint64_t prev = 0;
      for (uint32_t rpm = 1; rpm <= 7000; ++rpm) checkPoint(hz, rpm, s, deg, &prev);
    }
    static const uint16_t extra[] = {4096, 24576, 65535};
    for (uint16_t s : extra) {
      uint64_t prev = 0;
      for (uint32_t rpm = 1; rpm <= 7000; ++rpm) checkPoint(hz, rpm, s, deg, &prev);
    }
  }
}

static void testBuiltins() {
  for (size_t i = 0; i < builtin_pattern_count; ++i) {
    const PatternRef& p = builtin_patterns[i];
    uint16_t deg = (p.degrees == 720) ? 720 : 360;
    for (uint32_t rpm = 100; rpm <= 6000; ++rpm) {
      const uint64_t N = 60ULL * HZ * deg, D = 360ULL * rpm * p.slot_count;
      uint64_t t = slot_period::ticksPerSlot(rpm, p.slot_count, deg, HZ);
      if (t > 40) {
        CHECK(10000 * absDiff(t * D, N) <= 7 * N, "P4 %s rpm=%u", p.name_key, (unsigned)rpm);
      }
    }
  }
}

// Cycle 14: reload-carried period and the defended minimum period (plan 6.1, 6.13).
static void testCycle14() {
  using namespace slot_period;
  CHECK(kMinRpm == 10u, "kMinRpm");
  CHECK(kReloadOverheadTicks == 2u, "kReloadOverheadTicks");
  CHECK(kAlarmTicks == 0x80000000ULL, "kAlarmTicks");
  CHECK(maxTicks(HZ) == 480000000ULL, "maxTicks");
  struct PV { uint64_t ticks; uint64_t reload; bool valid; };
  static const PV pv[] = {
      {741, 2147482909ULL, true},         {1111, 2147482539ULL, true},
      {40, 2147483610ULL, true},          {480000000ULL, 1667483650ULL, true},
      {2147483647ULL, 3ULL, true},        {3, 2147483647ULL, true},
      {2, 0, false},                      {1, 0, false},                      {0, 0, false},
      {2147483648ULL, 0, false},          {4294967296ULL, 0, false},
  };
  for (const PV& v : pv) {
    const AlarmPlan a = planPeriod(v.ticks);
    CHECK(a.valid == v.valid, "planPeriod(%llu).valid", (unsigned long long)v.ticks);
    CHECK(a.alarm_count == 2147483648ULL, "planPeriod(%llu).alarm", (unsigned long long)v.ticks);
    CHECK(a.reload_count == v.reload, "planPeriod(%llu).reload got %llu",
          (unsigned long long)v.ticks, (unsigned long long)a.reload_count);
  }
  CHECK(minPeriodTicks(40000000u) == 740, "minPeriodTicks 40MHz");
  CHECK(minPeriodTicks(80000000u) == 1480, "minPeriodTicks 80MHz");
  CHECK(minPeriodTicks(1000000u) == 19, "minPeriodTicks 1MHz");
  CHECK(periodAllowed(740, HZ), "allowed 740");
  CHECK(!periodAllowed(739, HZ), "rejected 739");
  CHECK(!periodAllowed(40, HZ), "rejected 40");
  CHECK(!periodAllowed(2147483648ULL, HZ), "rejected K");
  CHECK(periodAllowed(2147483647ULL, HZ), "allowed K-1");
  CHECK(!periodAllowed(741, 0), "rejected hz 0");
  CHECK(periodAllowed(ticksPerSlot(6000, 1080, 720, HZ), HZ), "1080/720 at 6000");
  CHECK(!periodAllowed(ticksPerSlot(6000, 4096, 360, HZ), HZ), "4096/360 at 6000 rejected");
  CHECK(ticksPerSlot(792, 4096, 360, HZ) == 740 && periodAllowed(740, HZ), "792 allowed");
  CHECK(ticksPerSlot(793, 4096, 360, HZ) == 739 && !periodAllowed(739, HZ), "793 rejected");
  uint32_t best = 0;
  for (uint32_t rpm = kMinRpm; rpm <= 20000; ++rpm)
    if (periodAllowed(ticksPerSlot(rpm, 4096, 360, HZ), HZ)) best = rpm;
  CHECK(best == 792, "largest allowed rpm for 4096/360 is %u", (unsigned)best);

  // Every fixture table stays reachable at 6000 RPM.
  for (size_t i = 0; i < builtin_pattern_count; ++i) {
    const PatternRef& p = builtin_patterns[i];
    const uint16_t deg = (p.degrees == 720) ? 720 : 360;
    CHECK(periodAllowed(ticksPerSlot(6000, p.slot_count, deg, HZ), HZ),
          "fixture %s allowed at 6000", p.name_key);
  }

  // planPeriod round trip over the vector and sweep loops: alarm - reload + overhead == ticks.
  for (const Vec& v : kVectors) {
    const uint64_t t = ticksPerSlot(v.rpm, v.slots, v.deg, HZ);
    const AlarmPlan a = planPeriod(t);
    if (a.valid) CHECK(a.alarm_count - a.reload_count + kReloadOverheadTicks == t, "roundtrip vec %llu", (unsigned long long)t);
  }
  static const uint16_t kDegs[2] = {360, 720};
  for (uint16_t deg : kDegs)
    for (uint32_t s = 1; s <= 24576; s += (s < 1100 ? 1 : 53))
      for (uint32_t rpm = kMinRpm; rpm <= 7000; rpm += 7) {
        const uint64_t t = ticksPerSlot(rpm, (uint16_t)s, deg, HZ);
        const AlarmPlan a = planPeriod(t);
        CHECK(a.valid, "sweep valid rpm=%u slots=%u", (unsigned)rpm, (unsigned)s);
        if (a.valid)
          CHECK(a.alarm_count - a.reload_count + kReloadOverheadTicks == t, "roundtrip sweep rpm=%u slots=%u",
                (unsigned)rpm, (unsigned)s);
      }
}

int main() {
  testVectors();
  testHeadline();
  testProperties(HZ);
  testProperties(80000000u);
  testBuiltins();
  testCycle14();
  if (g_failures == 0) {
    printf("slot-period: %d checks, 0 failure(s)\n", g_checks);
    return 0;
  }
  printf("slot-period: %d checks, %d failure(s)\n", g_checks, g_failures);
  return 1;
}
