// Profile compiler (plan 13, sections 6.5 and 6.6): Hall lines. Standard library only, no heap,
// no static storage. The caller's output buffer doubles as working memory (D24).
//
// Method: every channel writes its toggle records (angle, lane bit) into `out`; the records are
// sorted by angle, records on one angle are merged by XOR, and the states are rebuilt from the
// level just before angle 0. The result is the unique normal-form list of the state function.
#include "sig_compile/Compile.h"

namespace sig {

namespace {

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

struct Sink {
  EdgeEvent* out;
  size_t cap;
  size_t n;
  bool over;
  void put(uint32_t angle, uint8_t bits) noexcept {
    if (n >= cap) { over = true; return; }
    out[n].angle = uint16_t(angle);
    out[n].state = bits;
    out[n].rsvd = 0;
    ++n;
  }
};

// Cycle angle of sub-slot boundary `s` of a symmetric or missing channel (section 6.5).
// r == 1: bamOfFraction(s, M) + phase; r == 2 (crank in a 720 cycle): the exact value halved,
// phase included, rounded half up once.
inline uint32_t boundary(uint32_t s, uint32_t m, uint32_t phase, uint32_t r) noexcept {
  if (r == 1) return (uint32_t(bamOfFraction(s, m)) + phase) & 0xFFFFu;
  return uint32_t((uint64_t(s) * kBamPerCycle + uint64_t(phase) * m + m) / (2u * uint64_t(m))) & 0xFFFFu;
}

// Writes the toggles of a symmetric or missing channel; returns its tooth level just before angle 0.
bool genTeeth(const Profile& p, int ch, uint32_t r, Sink* sink) noexcept {
  const Channel& c = p.ch[ch];
  const uint16_t* words = channelWords(p, ch);
  const uint8_t bit = uint8_t(1u << ch);
  const uint32_t teeth = c.teeth, d = c.duty_den, num = c.duty_num, phase = c.phase;
  const uint32_t m = teeth * d, total = m * r;       // sub-slots over the cycle
  uint32_t s = 0;
  bool first = false, prev = false, base = false;
  const uint32_t runs = c.mode == Mode::Missing ? c.word_count : 1u;
  for (uint32_t rev = 0; rev < r; ++rev) {
    for (uint32_t run = 0; run < runs; ++run) {
      const RunType type = c.mode == Mode::Missing ? RunType(runTypeBits(words[run])) : RunType::Teeth;
      const uint32_t count = c.mode == Mode::Missing ? runCount(words[run]) : teeth;
      for (uint32_t pos = 0; pos < count; ++pos) {
        for (uint32_t j = 0; j < d; ++j, ++s) {
          const bool level = type == RunType::High || (type == RunType::Teeth && j < num);
          const uint32_t a = boundary(s, m, phase, r);
          const uint32_t b = boundary(s + 1 == total ? 0u : s + 1, m, phase, r);
          if (a > b) base = level;                   // this sub-slot spans angle 65535 -> 0
          if (s == 0) first = level;
          else if (level != prev) sink->put(a, bit);
          prev = level;
        }
      }
    }
  }
  if (first != prev) sink->put(boundary(0, m, phase, r), bit);
  return base;
}

// Writes the toggles of a windows channel; returns its level just before angle 0.
bool genWindows(const Profile& p, int ch, uint32_t r, Sink* sink) noexcept {
  const Channel& c = p.ch[ch];
  const uint16_t* edges = channelWords(p, ch);
  const uint8_t bit = uint8_t(1u << ch);
  const uint32_t phase = c.phase;
  uint32_t le = 0;                                   // edges at or before the level reference
  const uint32_t ref = ((r == 1 ? 65535u : 65534u) - phase) & 0xFFFFu;
  for (uint32_t i = 0; i < c.word_count; ++i) {
    const uint32_t v = (uint32_t(edges[i]) + phase) & 0xFFFFu;
    if (edges[i] <= ref) ++le;
    if (r == 1) {
      sink->put(v, bit);
    } else {
      const uint32_t t = ((v + 1u) >> 1) & 0x7FFFu;  // round half up, once, in a 720 cycle
      sink->put(t, bit);
      sink->put(t + 0x8000u, bit);
    }
  }
  return c.initial_high != ((le & 1u) != 0);
}

}  // namespace

size_t compileWorkBound(const Profile& p, const CompileOptions& opt) noexcept {
  if (validateProfile(p) != Status::Ok) return 0;
  const bool cycle720 = cycleDegrees(p) == 720;
  size_t total = 0;
  for (int ch = 0; ch < kChannels; ++ch) {
    const Channel& c = p.ch[ch];
    if (!c.enabled) continue;
    size_t base;
    if (c.mode == Mode::Symmetric) {
      base = 2u * size_t(c.teeth);
    } else if (c.mode == Mode::Missing) {
      const uint16_t* w = channelWords(p, ch);
      size_t units = 0;
      for (uint16_t i = 0; i < c.word_count; ++i) {
        const uint8_t t = runTypeBits(w[i]);
        if (t == uint8_t(RunType::Teeth)) units += runCount(w[i]);
        else if (t == uint8_t(RunType::High)) units += 1;
      }
      base = 2u * units;
    } else {
      base = c.word_count;
    }
    const size_t revs = (ch == 0 && cycle720) ? 2u : 1u;
    const bool vr = (ch == 0 && opt.vr_ckp) || (ch != 0 && opt.vr_cam == ch);
    total += revs * base * (vr ? 3u : 1u);
  }
  return total < 1 ? 1 : total;
}

Status compileProfile(const Profile& p, const CompileOptions& opt,
                      EdgeEvent* out, size_t cap, CompileInfo* info) noexcept {
  if (info == nullptr) return Status::BadArgument;
  info->count = 0;
  info->cycle_deg = 0;
  const Status v = validateProfile(p);
  if (v != Status::Ok) return v;
  if (opt.vr_cam > 2) return Status::BadArgument;
  if (out == nullptr || cap == 0) return Status::BadArgument;
  const uint16_t cycle = cycleDegrees(p);
  Sink sink = {out, cap, 0, false};
  uint8_t base = 0;                                  // state just before angle 0
  for (int ch = 0; ch < kChannels; ++ch) {
    const Channel& c = p.ch[ch];
    if (!c.enabled) continue;
    const uint32_t r = (ch == 0 && cycle == 720) ? 2u : 1u;
    const bool level = c.mode == Mode::Windows ? genWindows(p, ch, r, &sink)
                                               : genTeeth(p, ch, r, &sink);
    if (level != c.invert) base = uint8_t(base | (1u << ch));
    if (sink.over) return Status::TooManyEvents;
  }

  sortByAngle(out, sink.n);
  uint8_t state = base;
  size_t w = 0;
  for (size_t i = 0; i < sink.n;) {
    const uint16_t a = out[i].angle;
    uint8_t bits = 0;
    while (i < sink.n && out[i].angle == a) {
      bits = uint8_t(bits ^ out[i].state);
      ++i;
    }
    if (bits == 0) continue;                         // toggles on one angle cancelled
    state = uint8_t(state ^ bits);
    out[w].angle = a;
    out[w].state = state;
    out[w].rsvd = 0;
    ++w;
  }
  if (w == 0) {                                      // a constant signal is one event at angle 0
    out[0].angle = 0;
    out[0].state = base;
    out[0].rsvd = 0;
    w = 1;
  }

  // VR pairs (section 6.7): CKP first, then the selected cam; a disabled channel adds nothing.
  if (opt.vr_ckp && p.ch[0].enabled) {
    const VrSpec spec = {line::kHallCkp, p.ch[0].invert, VrPair::Ckp, p.ch[0].sensor.polarity};
    const Status s = addVrLines(out, w, cap, spec, &w);
    if (s != Status::Ok) return s;
  }
  if (opt.vr_cam != 0 && p.ch[opt.vr_cam].enabled) {
    const Channel& c = p.ch[opt.vr_cam];
    const VrSpec spec = {uint8_t(1u << opt.vr_cam), c.invert, VrPair::Cmp, c.sensor.polarity};
    const Status s = addVrLines(out, w, cap, spec, &w);
    if (s != Status::Ok) return s;
  }
  info->count = w;
  info->cycle_deg = cycle;
  return Status::Ok;
}

}  // namespace sig
