// Editing operations on a profile (plan 18, sections 6.3 and 6.4). Standard library only, no
// heap, no float, no recursion; every calculation uses fixed-width integers. The candidate is
// built in the caller's scratch profile and copied to the working profile only after validation.
#include "sig_edit/Ops.h"

#include <string.h>

#include "sig_edit/View.h"
#include "sig_model/Angle.h"

namespace sig::edit {

namespace {

uint32_t poolUsed(const Profile& p) noexcept {
  uint32_t n = 0;
  for (int i = 0; i < kChannels; ++i) n += p.ch[i].word_count;
  return n;
}

uint32_t wordStart(const Profile& p, int ch) noexcept {
  uint32_t n = 0;
  for (int i = 0; i < ch; ++i) n += p.ch[i].word_count;
  return n;
}

// Gives channel `ch` of `q` exactly `n` words: the words of the higher channels move, the tail
// of the pool is zeroed, new words are zero. The caller has checked that the pool has room.
void resizeWords(Profile& q, int ch, uint32_t n) noexcept {
  const uint32_t start = wordStart(q, ch), old = q.ch[ch].word_count, total = poolUsed(q);
  const uint32_t tail = total - start - old;
  memmove(q.pool + start + n, q.pool + start + old, size_t(tail) * sizeof(uint16_t));
  const uint32_t now = total - old + n;
  if (now < total) memset(q.pool + now, 0, size_t(total - now) * sizeof(uint16_t));
  if (n > old) memset(q.pool + start + old, 0, size_t(n - old) * sizeof(uint16_t));
  q.ch[ch].word_count = uint16_t(n);
}

uint16_t runSum(const uint16_t* w, uint32_t n) noexcept {
  uint32_t t = 0;
  for (uint32_t i = 0; i < n; ++i) t += runCount(w[i]);
  return uint16_t(t);
}

// ---- PaintLevel: the new level function as a sorted merge of three candidate streams ----------

struct Paint {
  const uint16_t* e;   // the channel's edges before the paint
  uint32_t n;
  bool init;           // level at unit 65535
  uint32_t a, b;       // painted range
  bool level;
  bool oldAt(uint32_t u) const noexcept {   // old level at unit u (0..65535)
    uint32_t lo = 0, hi = n;
    while (lo < hi) {
      const uint32_t mid = (lo + hi) / 2;
      if (e[mid] <= u) lo = mid + 1; else hi = mid;
    }
    return init != ((lo & 1u) != 0);
  }
  bool newAt(uint32_t u) const noexcept { return (u >= a && u < b) ? level : oldAt(u); }
};

// Number of edges of the new level function; writes them to `out` when it is not null.
uint32_t paintEdges(const Paint& pt, uint16_t* out) noexcept {
  uint32_t i = 0, count = 0;
  bool usedA = false, usedB = false;
  const uint32_t cb = pt.b & 0xFFFFu;
  for (;;) {
    uint32_t next = 0x10000u;
    if (i < pt.n) next = pt.e[i];
    if (!usedA && pt.a < next) next = pt.a;
    if (!usedB && cb < next) next = cb;
    if (next >= 0x10000u) break;
    while (i < pt.n && pt.e[i] == next) ++i;
    if (!usedA && pt.a == next) usedA = true;
    if (!usedB && cb == next) usedB = true;
    if (pt.newAt(next) != pt.newAt((next + 0xFFFFu) & 0xFFFFu)) {
      if (out != nullptr) out[count] = uint16_t(next);
      ++count;
    }
  }
  return count;
}

bool knownCode(uint8_t c) noexcept {
  return c <= 5 || (c >= 7 && c <= 10) || c == 12 || c == 14 || c == 16 || c == 17;
}

Status setText(Profile& q, const Op& op) noexcept {
  if (op.text == nullptr && op.text_len > 0) return Status::BadArgument;
  const uint8_t* b = reinterpret_cast<const uint8_t*>(op.text);
  const bool key = op.code == OpCode::SetKey;
  const Status s = key ? checkKeyBytes(b, op.text_len) : checkTextBytes(b, op.text_len);
  if (s != Status::Ok) return s;
  char* dst = key ? q.key : q.name;
  memset(dst, 0, kMaxTextLen + 1);
  if (op.text_len > 0) memcpy(dst, op.text, op.text_len);
  return Status::Ok;
}

Status setEnabled(Profile& q, int ch, uint32_t a) noexcept {
  if (a > 1) return Status::BadArgument;
  Channel& c = q.ch[ch];
  if (a == (c.enabled ? 1u : 0u)) return Status::Ok;
  if (a == 0) {
    resizeWords(q, ch, 0);
    memset(&c, 0, sizeof c);
    return Status::Ok;
  }
  memset(&c, 0, sizeof c);
  c.enabled = true;
  c.mode = Mode::Symmetric;
  c.teeth = ch == 0 ? 60 : 1;
  c.duty_num = 1;
  c.duty_den = 2;
  return Status::Ok;
}

Status setMode(const Profile& p, Profile& q, int ch, uint32_t a, uint32_t free_words) noexcept {
  Channel& c = q.ch[ch];
  if (a > 2) return Status::BadMode;
  if (a == uint32_t(c.mode)) return Status::Ok;
  if (c.mode == Mode::Windows) return Status::BadMode;
  const uint32_t start = wordStart(q, ch);
  if (a == uint32_t(Mode::Missing)) {
    if (c.teeth > 16383) return Status::BadRuns;
    if (free_words < 1) return Status::PoolOverflow;
    resizeWords(q, ch, 1);
    q.pool[start] = makeRun(RunType::Teeth, c.teeth);
    c.mode = Mode::Missing;
  } else if (a == uint32_t(Mode::Symmetric)) {
    const uint16_t* w = q.pool + start;
    for (uint16_t i = 0; i < c.word_count; ++i)
      if (runTypeBits(w[i]) != uint8_t(RunType::Teeth)) return Status::BadMode;
    resizeWords(q, ch, 0);
    c.mode = Mode::Symmetric;
  } else {
    size_t n = 0;
    bool init = false;
    domainEdges(p, uint8_t(ch), nullptr, 0, &n, &init);        // the true count
    if (n > size_t(free_words) + c.word_count) return Status::PoolOverflow;
    resizeWords(q, ch, uint32_t(n));
    domainEdges(p, uint8_t(ch), q.pool + start, n, &n, &init);
    c.mode = Mode::Windows;
    c.teeth = 0;
    c.duty_num = 0;
    c.duty_den = 0;
    c.initial_high = init;
  }
  return Status::Ok;
}

Status runOp(Profile& q, int ch, const Op& op, uint32_t free_words) noexcept {
  Channel& c = q.ch[ch];
  if (c.mode != Mode::Missing) return Status::BadMode;
  const uint32_t start = wordStart(q, ch), wc = c.word_count;
  const bool ins = op.code == OpCode::RunInsert, del = op.code == OpCode::RunDelete;
  if (ins ? op.index > wc : op.index >= wc) return Status::BadArgument;
  if (!del && (op.a > 2 || op.b < 1 || op.b > 16383)) return Status::BadRuns;
  if (ins && free_words < 1) return Status::PoolOverflow;
  if (ins) {
    resizeWords(q, ch, wc + 1);
    uint16_t* w = q.pool + start;
    memmove(w + op.index + 1, w + op.index, size_t(wc - op.index) * sizeof(uint16_t));
    w[op.index] = makeRun(RunType(op.a), uint16_t(op.b));
  } else if (del) {
    uint16_t* w = q.pool + start;
    memmove(w + op.index, w + op.index + 1, size_t(wc - op.index - 1) * sizeof(uint16_t));
    resizeWords(q, ch, wc - 1);
  } else {
    q.pool[start + op.index] = makeRun(RunType(op.a), uint16_t(op.b));
  }
  c.teeth = runSum(q.pool + start, c.word_count);
  return Status::Ok;
}

Status paintLevel(const Profile& p, Profile& q, int ch, const Op& op, uint32_t free_words) noexcept {
  Channel& c = q.ch[ch];
  if (c.mode != Mode::Windows) return Status::BadMode;
  if (!(op.a < op.b && op.b <= 65536u) || op.c > 1) return Status::BadArgument;
  Paint pt = {channelWords(p, ch), c.word_count, c.initial_high, op.a, op.b, op.c != 0};
  const uint32_t n = paintEdges(pt, nullptr);
  if (n > free_words + c.word_count) return Status::PoolOverflow;
  const uint32_t start = wordStart(q, ch);
  resizeWords(q, ch, n);
  paintEdges(pt, q.pool + start);
  c.initial_high = pt.newAt(65535u);
  return Status::Ok;
}

Status channelOp(const Profile& p, Profile& q, const Op& op) noexcept {
  if (op.ch >= kChannels) return Status::BadArgument;
  const int ch = op.ch;
  if (op.code == OpCode::SetEnabled) return setEnabled(q, ch, op.a);
  Channel& c = q.ch[ch];
  if (!c.enabled) return Status::BadArgument;
  const uint32_t free_words = kMaxPoolWords - poolUsed(p);
  switch (op.code) {
    case OpCode::SetMode: return setMode(p, q, ch, op.a, free_words);
    case OpCode::SetTeeth:
      if (c.mode != Mode::Symmetric) return Status::BadMode;
      if (op.a > 65535u) return Status::BadTeeth;
      c.teeth = uint16_t(op.a);
      return Status::Ok;
    case OpCode::SetDuty:
      if (c.mode == Mode::Windows) return Status::BadMode;
      if (op.a > 255u || op.b > 255u) return Status::BadDuty;
      c.duty_num = uint8_t(op.a);
      c.duty_den = uint8_t(op.b);
      return Status::Ok;
    case OpCode::SetPhase:
      if (op.a > 65535u) return Status::BadArgument;
      c.phase = uint16_t(op.a);
      return Status::Ok;
    case OpCode::SetInvert:
      if (op.a > 1) return Status::BadArgument;
      c.invert = op.a != 0;
      return Status::Ok;
    case OpCode::SetSensor:
      if (op.a > 255u || op.b > 255u) return Status::BadSensor;
      c.sensor.type = SensorType(uint8_t(op.a));
      c.sensor.polarity = VrPolarity(uint8_t(op.b));
      return Status::Ok;
    case OpCode::RunInsert:
    case OpCode::RunSet:
    case OpCode::RunDelete: return runOp(q, ch, op, free_words);
    case OpCode::PaintLevel: return paintLevel(p, q, ch, op, free_words);
    case OpCode::EdgeMove: {
      if (c.mode != Mode::Windows) return Status::BadMode;
      if (op.index >= c.word_count || op.a > 65535u) return Status::BadArgument;
      channelWords(q, ch)[op.index] = uint16_t(op.a);
      return Status::Ok;
    }
    default: return Status::BadArgument;
  }
}

}  // namespace

void defaultProfile(Profile* out) noexcept {
  if (out == nullptr) return;
  memset(out, 0, sizeof *out);
  memcpy(out->key, "untitled", 8);
  Channel& c = out->ch[0];
  c.enabled = true;
  c.mode = Mode::Symmetric;
  c.teeth = 60;
  c.duty_num = 1;
  c.duty_den = 2;
}

Status apply(Profile& p, const Op& op, Profile& scratch) noexcept {
  if (&p == &scratch) return Status::BadArgument;
  const Status v = validateProfile(p);
  if (v != Status::Ok) return v;
  if (!knownCode(uint8_t(op.code))) return Status::BadArgument;
  scratch = p;
  const bool text = op.code == OpCode::SetKey || op.code == OpCode::SetName;
  Status s = text ? setText(scratch, op) : channelOp(p, scratch, op);
  if (s != Status::Ok) return s;
  s = validateProfile(scratch);
  if (s != Status::Ok) return s;
  if ((op.code == OpCode::PaintLevel || op.code == OpCode::EdgeMove) && windowsTooFine(scratch, op.ch))
    return Status::TooFine;
  p = scratch;
  return Status::Ok;
}

}  // namespace sig::edit
