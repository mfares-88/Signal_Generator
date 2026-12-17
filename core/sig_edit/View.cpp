// View and hit-test functions of the editor core (plan 18, section 6.5). Standard library only,
// no heap, no recursion, fixed-width arithmetic (wasm32 is ILP32).
#include "sig_edit/View.h"

#include "sig_compile/Compile.h"
#include "sig_edit/Ops.h"
#include "sig_model/Angle.h"

namespace sig::edit {

uint16_t domainDegrees(uint8_t ch) noexcept {
  return ch == 0 ? uint16_t(360) : (ch < kChannels ? uint16_t(720) : uint16_t(0));
}

uint32_t snapUnits(uint8_t ch, uint32_t raw, Snap mode) noexcept {
  if (raw > kBamPerCycle) raw = kBamPerCycle;
  const uint32_t d = domainDegrees(ch);
  const uint8_t m = uint8_t(mode);
  if (d == 0 || m < 1 || m > 3) return raw;
  const uint32_t div = m == 1 ? 2u * d : (m == 2 ? d : d / 5u);
  const uint32_t k = uint32_t((uint64_t(raw) * div + 32768u) / kBamPerCycle);
  return k == div ? kBamPerCycle : uint32_t(bamOfFraction(k, div));
}

uint32_t unitsFromMilliDeg(uint8_t ch, uint32_t mdeg) noexcept {
  const uint64_t d = domainDegrees(ch);
  if (d == 0) return 0;
  if (mdeg > d * 1000u) mdeg = uint32_t(d * 1000u);
  return uint32_t((uint64_t(mdeg) * kBamPerCycle + d * 500u) / (d * 1000u));
}

uint32_t milliDegFromUnits(uint8_t ch, uint32_t units) noexcept {
  if (units > kBamPerCycle) units = kBamPerCycle;
  const uint64_t d = domainDegrees(ch);
  return uint32_t((uint64_t(units) * d * 1000u + 32768u) / kBamPerCycle);
}

namespace {

// Level of sub-slot `s` of a symmetric or missing channel (before phase and invert).
bool slotLevel(const Channel& c, const uint16_t* words, uint32_t s) noexcept {
  const uint32_t d = c.duty_den, pos = s / d, j = s % d;
  RunType t = RunType::Teeth;
  if (c.mode == Mode::Missing) {
    uint32_t acc = 0;
    for (uint16_t i = 0; i < c.word_count; ++i) {
      acc += runCount(words[i]);
      if (pos < acc) { t = RunType(runTypeBits(words[i])); break; }
    }
  }
  return t == RunType::High || (t == RunType::Teeth && j < c.duty_num);
}

}  // namespace

Status domainEdges(const Profile& p, uint8_t ch, uint16_t* out, size_t cap,
                   size_t* count, bool* initial_high) noexcept {
  if (count == nullptr || initial_high == nullptr || ch >= kChannels || !p.ch[ch].enabled ||
      (out == nullptr && cap > 0))
    return Status::BadArgument;
  const Channel& c = p.ch[ch];
  const uint16_t* words = channelWords(p, ch);
  size_t n = 0;
  auto put = [&](uint32_t v) noexcept {
    if (n < cap) out[n] = uint16_t(v);
    ++n;
  };
  if (c.mode == Mode::Windows) {
    for (uint16_t i = 0; i < c.word_count; ++i) put(words[i]);
    *initial_high = c.initial_high;
  } else {
    const uint32_t d = c.duty_den, m = uint32_t(c.teeth) * d;
    const bool first = slotLevel(c, words, 0), last = slotLevel(c, words, m - 1);
    if (first != last) put(0);
    bool prev = first;
    const uint32_t runs = c.mode == Mode::Missing ? c.word_count : 1u;
    uint32_t pos = 0;
    for (uint32_t run = 0; run < runs; ++run) {
      const RunType type = c.mode == Mode::Missing ? RunType(runTypeBits(words[run])) : RunType::Teeth;
      const uint32_t cnt = c.mode == Mode::Missing ? runCount(words[run]) : c.teeth;
      for (uint32_t k = 0; k < cnt; ++k, ++pos) {
        for (uint32_t j = 0; j < d; ++j) {
          const uint32_t slot = pos * d + j;
          if (slot == 0) continue;
          const bool level = type == RunType::High || (type == RunType::Teeth && j < c.duty_num);
          if (level != prev) put(bamOfFraction(slot, m));
          prev = level;
        }
      }
    }
    *initial_high = last;
  }
  *count = n;
  return n > cap ? Status::TooManyEvents : Status::Ok;
}

int32_t hitEdge(const Profile& p, uint8_t ch, uint32_t raw, uint32_t tolerance) noexcept {
  if (ch >= kChannels || !p.ch[ch].enabled || p.ch[ch].mode != Mode::Windows) return -1;
  const uint16_t* e = channelWords(p, ch);
  int32_t best = -1;
  uint32_t best_d = 0;
  for (uint16_t i = 0; i < p.ch[ch].word_count; ++i) {
    const uint32_t d = e[i] > raw ? e[i] - raw : raw - e[i];
    if (d <= tolerance && (best < 0 || d < best_d)) { best = int32_t(i); best_d = d; }
  }
  return best;
}

bool windowsTooFine(const Profile& p, uint8_t ch) noexcept {
  if (ch >= kChannels || !p.ch[ch].enabled || p.ch[ch].mode != Mode::Windows) return false;
  const uint16_t n = p.ch[ch].word_count;
  if (n < 2) return false;
  const uint16_t* e = channelWords(p, ch);
  const uint32_t min = ch == 0 ? kMinWindowUnitsCkp : kMinWindowUnitsCmp;
  for (uint16_t i = 1; i < n; ++i)
    if (uint32_t(e[i]) - e[i - 1] < min) return true;
  return uint32_t(e[0]) + kBamPerCycle - e[n - 1] < min;
}

Status vrCheck(const Profile& p, EdgeEvent* work, size_t cap) noexcept {
  CompileInfo info;
  for (int sel = 0; sel < 3; ++sel) {
    if (!p.ch[sel].enabled) continue;
    CompileOptions opt;
    if (sel == 0) opt.vr_ckp = true; else opt.vr_cam = uint8_t(sel);
    const Status s = compileProfile(p, opt, work, cap, &info);
    if (s != Status::Ok) return s;
  }
  return Status::Ok;
}

}  // namespace sig::edit
