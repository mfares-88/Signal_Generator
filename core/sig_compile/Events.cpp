// Event-list functions (plan 13, section 6.3). Standard library only, no heap, no static storage.
#include "sig_compile/Events.h"

#include <algorithm>

namespace sig {

namespace {
constexpr uint32_t kMaxSlots = 32768u;

inline bool byAngle(const EdgeEvent& a, const EdgeEvent& b) noexcept { return a.angle < b.angle; }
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
  std::sort(ev, ev + records, byAngle);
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

Status addVrLines(EdgeEvent* ev, size_t n, size_t cap,
                  const VrSpec& spec, size_t* count) noexcept {
  // The derivation arrives in gate G5 (plan 13, section 7); until then every call is refused.
  (void)ev; (void)n; (void)cap; (void)spec; (void)count;
  return Status::BadArgument;
}

}  // namespace sig
