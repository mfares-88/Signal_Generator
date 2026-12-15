// Event-list functions (plan 13, section 6.3). Standard library only, no heap, no static storage.
#include "sig_compile/Events.h"

namespace sig {

namespace {
constexpr uint32_t kMaxSlots = 32768u;

// In-place heap sort by angle: no recursion, O(1) stack. (std::sort is introsort and recurses;
// its worst-case stack at the largest record counts is about 2.4 KB.) The order of records on one
// angle is not defined; the merge step that follows is commutative.
inline void siftDown(EdgeEvent* a, size_t root, size_t n) noexcept {
  const EdgeEvent v = a[root];
  for (;;) {
    size_t c = 2 * root + 1;
    if (c >= n) break;
    if (c + 1 < n && a[c].angle < a[c + 1].angle) ++c;
    if (!(v.angle < a[c].angle)) break;
    a[root] = a[c];
    root = c;
  }
  a[root] = v;
}

inline void sortByAngle(EdgeEvent* a, size_t n) noexcept {
  if (n < 2) return;
  for (size_t i = n / 2; i-- > 0;) siftDown(a, i, n);
  for (size_t end = n - 1; end > 0; --end) {
    const EdgeEvent t = a[0];
    a[0] = a[end];
    a[end] = t;
    siftDown(a, 0, end);
  }
}
}  // namespace

Status checkEvents(const EdgeEvent* ev, size_t n) noexcept {
  if (ev == nullptr) return Status::BadArgument;
  if (n == 0) return Status::BadEvents;                                       // EV1
  if (n == 1 && ev[0].angle != 0) return Status::BadEvents;                   // EV3
  for (size_t i = 0; i < n; ++i) {
    const uint8_t s = ev[i].state;
    if ((s & 0x80u) != 0 || ev[i].rsvd != 0) return Status::BadEvents;        // EV5
    if ((s & 0x18u) == 0x18u || (s & 0x60u) == 0x60u) return Status::BadEvents;  // EV6
    if (i > 0) {
      if (ev[i].angle <= ev[i - 1].angle) return Status::BadEvents;           // EV2
      if (s == ev[i - 1].state) return Status::BadEvents;                     // EV4
    }
  }
  if (n >= 2 && ev[0].state == ev[n - 1].state) return Status::BadEvents;     // EV4, cyclic
  return Status::Ok;
}

uint8_t stateAt(const EdgeEvent* ev, size_t n, Bam angle) noexcept {
  if (ev == nullptr || n == 0) return 0;
  size_t lo = 0, hi = n;                       // first index with ev[idx].angle > angle
  while (lo < hi) {
    const size_t mid = lo + (hi - lo) / 2;
    if (ev[mid].angle <= angle) lo = mid + 1;
    else hi = mid;
  }
  return lo == 0 ? ev[n - 1].state : ev[lo - 1].state;
}

uint32_t minEventGap(const EdgeEvent* ev, size_t n) noexcept {
  if (ev == nullptr || n <= 1) return kBamPerCycle;
  uint32_t best = (uint32_t(ev[0].angle) - uint32_t(ev[n - 1].angle)) & 0xFFFFu;
  for (size_t i = 1; i < n; ++i) {
    const uint32_t g = (uint32_t(ev[i].angle) - uint32_t(ev[i - 1].angle)) & 0xFFFFu;
    if (g < best) best = g;
  }
  return best;
}

Status tableToEvents(const uint8_t* table, uint32_t slot_count,
                     EdgeEvent* out, size_t cap, size_t* count) noexcept {
  if (table == nullptr || out == nullptr || count == nullptr) return Status::BadArgument;
  *count = 0;
  if (slot_count < 1 || slot_count > kMaxSlots) return Status::BadArgument;
  for (uint32_t i = 0; i < slot_count; ++i)
    if ((table[i] & ~line::kHallMask) != 0) return Status::BadTable;
  size_t n = 0;
  for (uint32_t i = 0; i < slot_count; ++i) {
    const uint8_t prev = table[i == 0 ? slot_count - 1 : i - 1];
    if (table[i] != prev) ++n;
  }
  const size_t need = n == 0 ? 1 : n;
  if (need > cap) return Status::TooManyEvents;
  if (n == 0) {
    out[0].angle = 0;
    out[0].state = table[0];
    out[0].rsvd = 0;
    *count = 1;
    return Status::Ok;
  }
  size_t w = 0;
  for (uint32_t i = 0; i < slot_count; ++i) {
    const uint8_t prev = table[i == 0 ? slot_count - 1 : i - 1];
    if (table[i] == prev) continue;
    out[w].angle = bamOfFraction(i, slot_count);
    out[w].state = table[i];
    out[w].rsvd = 0;
    ++w;
  }
  *count = w;
  return Status::Ok;
}

Status eventsToTable(const EdgeEvent* ev, size_t n,
                     uint32_t slot_count, uint8_t* table_out) noexcept {
  if (ev == nullptr || table_out == nullptr) return Status::BadArgument;
  if (slot_count < 1 || slot_count > kMaxSlots) return Status::BadArgument;
  if (checkEvents(ev, n) != Status::Ok) return Status::BadEvents;
  size_t idx = 0;                              // number of events with angle <= the slot centre
  for (uint32_t j = 0; j < slot_count; ++j) {
    const Bam centre = bamOfFraction(2u * j + 1u, 2u * slot_count);
    while (idx < n && ev[idx].angle <= centre) ++idx;
    table_out[j] = idx == 0 ? ev[n - 1].state : ev[idx - 1].state;
  }
  return Status::Ok;
}

Status shiftLines(EdgeEvent* ev, size_t n, size_t cap,
                  uint8_t line_mask, Bam delta, size_t* count) noexcept {
  if (ev == nullptr || count == nullptr) return Status::BadArgument;
  *count = 0;
  if ((line_mask & ~line::kAllMask) != 0) return Status::BadArgument;
  // A VR pair is shifted whole or not at all (I6, D33): exactly one line of a pair is refused.
  const uint8_t ckpPair = uint8_t(line_mask & 0x18u), cmpPair = uint8_t(line_mask & 0x60u);
  if (ckpPair == 0x08u || ckpPair == 0x10u || cmpPair == 0x20u || cmpPair == 0x40u)
    return Status::BadArgument;
  const Status chk = checkEvents(ev, n);
  if (chk != Status::Ok) return chk;
  if (cap < n) return Status::BadArgument;
  if (delta == 0 || line_mask == 0 || n == 1) {      // a constant list is unchanged by any shift
    *count = n;
    return Status::Ok;
  }
  const uint8_t mask = line_mask;
  const uint8_t keep = uint8_t(~mask & line::kAllMask);

  // Records needed: an event that changes both a kept and a shifted line splits in two.
  size_t records = 0;
  for (size_t i = 0; i < n; ++i) {
    const uint8_t prev = i == 0 ? ev[n - 1].state : ev[i - 1].state;
    const uint8_t d = uint8_t(ev[i].state ^ prev);
    if ((d & keep) != 0) ++records;
    if ((d & mask) != 0) ++records;
  }
  if (records > cap) return Status::TooManyEvents;

  // State just before angle 0 after the shift: S'(65535) = (S(65535) & keep) | (S(65535 - delta) & mask).
  const uint8_t base = uint8_t((stateAt(ev, n, Bam(65535u)) & keep) |
                               (stateAt(ev, n, Bam(65535u - delta)) & mask));

  // 1. States become change bits (backwards, so the previous state is still intact).
  const uint8_t last = ev[n - 1].state;
  for (size_t i = n - 1; i >= 1; --i) ev[i].state = uint8_t(ev[i].state ^ ev[i - 1].state);
  ev[0].state = uint8_t(ev[0].state ^ last);

  // 2. Expand into records, from the back so no event is overwritten before it is read.
  size_t w = records;
  for (size_t i = n; i-- > 0;) {
    const uint16_t a = ev[i].angle;
    const uint8_t d = ev[i].state;
    if ((d & keep) != 0) {
      --w;
      ev[w].angle = a;
      ev[w].state = uint8_t(d & keep);
      ev[w].rsvd = 0;
    }
    if ((d & mask) != 0) {
      --w;
      ev[w].angle = uint16_t(a + delta);
      ev[w].state = uint8_t(d & mask);
      ev[w].rsvd = 0;
    }
  }

  // 3. Sort by angle, merge records on one angle, and rebuild the states from `base`.
  sortByAngle(ev, records);
  uint8_t state = base;
  size_t out = 0;
  for (size_t i = 0; i < records;) {
    const uint16_t a = ev[i].angle;
    uint8_t bits = 0;
    while (i < records && ev[i].angle == a) {
      bits = uint8_t(bits | ev[i].state);
      ++i;
    }
    state = uint8_t(state ^ bits);
    ev[out].angle = a;
    ev[out].state = state;
    ev[out].rsvd = 0;
    ++out;
  }
  if (out == 0) {
    ev[0].angle = 0;
    ev[0].state = base;
    ev[0].rsvd = 0;
    out = 1;
  }
  *count = out;
  return Status::Ok;
}

namespace {

// Calls f(rise_angle, width) for every maximal cyclic tooth of the source level, in list order.
// A tooth is a rising event followed (cyclically) by the next event where the source is LOW.
template <class F>
inline void forEachTooth(const EdgeEvent* ev, size_t n, uint8_t src, bool inv, F f) noexcept {
  for (size_t i = 0; i < n; ++i) {
    const bool high = ((ev[i].state & src) != 0) != inv;
    const size_t pi = i == 0 ? n - 1 : i - 1;
    if (!high || (((ev[pi].state & src) != 0) != inv)) continue;
    size_t j = i;
    do { j = j + 1 == n ? 0 : j + 1; } while (((ev[j].state & src) != 0) != inv);
    f(uint32_t(ev[i].angle), (uint32_t(ev[j].angle) - uint32_t(ev[i].angle)) & 0xFFFFu);
  }
}

}  // namespace

Status addVrLines(EdgeEvent* ev, size_t n, size_t cap,
                  const VrSpec& spec, size_t* count) noexcept {
  if (count == nullptr) return Status::BadArgument;
  *count = 0;
  if (ev == nullptr) return Status::BadArgument;
  const uint8_t src = spec.src_line;
  if (src != line::kHallCkp && src != line::kHallCmp1 && src != line::kHallCmp2)
    return Status::BadArgument;
  const Status chk = checkEvents(ev, n);
  if (chk != Status::Ok) return chk;
  const bool cmp = spec.pair == VrPair::Cmp;
  const uint8_t pos = cmp ? line::kVrCmpPos : line::kVrCkpPos;
  const uint8_t neg = cmp ? line::kVrCmpNeg : line::kVrCkpNeg;
  const uint8_t pairMask = uint8_t(pos | neg);
  for (size_t i = 0; i < n; ++i)
    if ((ev[i].state & pairMask) != 0) return Status::BadEvents;
  const bool inv = spec.src_inverted;
  const uint8_t first = spec.polarity == VrPolarity::Normal ? pos : neg;    // first half of a tooth
  const uint8_t second = spec.polarity == VrPolarity::Normal ? neg : pos;

  // Pass 1 (read only): count teeth, refuse a one-unit tooth, size the work.
  size_t teeth = 0;
  bool narrow = false;
  forEachTooth(ev, n, src, inv, [&](uint32_t, uint32_t w) noexcept {
    ++teeth;
    if (w / 2 == 0) narrow = true;
  });
  if (narrow) return Status::VrToothTooNarrow;
  if (teeth == 0) {                                  // constant source: nothing to derive
    if (cap < n) return Status::TooManyEvents;
    *count = n;
    return Status::Ok;
  }
  const size_t records = n + 3u * teeth;             // change records: the list, then 3 per tooth
  if (cap < records) return Status::TooManyEvents;

  // Pass 2: append the VR change records after the list. `vr_before` is the pair level just
  // before angle 0 (the pulse that covers angle 65535, if any).
  const uint8_t last = ev[n - 1].state;
  uint8_t vr_before = 0;
  size_t w_at = n;
  forEachTooth(ev, n, src, inv, [&](uint32_t r, uint32_t w) noexcept {
    const uint32_t hw = w / 2;
    const uint32_t back = (65535u - r) & 0xFFFFu;    // distance from the rise to angle 65535
    if (back < hw) vr_before = first;
    else if (back < 2u * hw) vr_before = second;
    ev[w_at].angle = uint16_t(r);
    ev[w_at].state = first;
    ev[w_at].rsvd = 0;
    ++w_at;
    ev[w_at].angle = uint16_t(r + hw);
    ev[w_at].state = uint8_t(first | second);
    ev[w_at].rsvd = 0;
    ++w_at;
    ev[w_at].angle = uint16_t(r + 2u * hw);
    ev[w_at].state = second;
    ev[w_at].rsvd = 0;
    ++w_at;
  });

  // Pass 3: the list's states become change bits (backwards, so the previous state is intact).
  for (size_t i = n - 1; i >= 1; --i) ev[i].state = uint8_t(ev[i].state ^ ev[i - 1].state);
  ev[0].state = uint8_t(ev[0].state ^ last);

  // Pass 4: sort, merge records on one angle by XOR, rebuild the states from the level before 0.
  sortByAngle(ev, records);
  uint8_t state = uint8_t(last | vr_before);
  size_t out = 0;
  for (size_t i = 0; i < records;) {
    const uint16_t a = ev[i].angle;
    uint8_t bits = 0;
    while (i < records && ev[i].angle == a) {
      bits = uint8_t(bits ^ ev[i].state);
      ++i;
    }
    if (bits == 0) continue;
    state = uint8_t(state ^ bits);
    ev[out].angle = a;
    ev[out].state = state;
    ev[out].rsvd = 0;
    ++out;
  }
  *count = out;
  return Status::Ok;
}

}  // namespace sig
