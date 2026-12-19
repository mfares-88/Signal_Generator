// NumEntry.cpp - numeric keypad model (cycle 17, plan 17 §5.8, addendum 17.a §4.3).
#include "NumEntry.h"

#include <string.h>

namespace ui {

namespace {

constexpr uint8_t kMaxDecimals = 6;
constexpr uint8_t kCap = sizeof(NumEntry::buf);   // characters + NUL

int64_t pow10i(uint8_t n) {
  int64_t p = 1;
  while (n--) p *= 10;
  return p;
}

int64_t absl(int64_t v) { return v < 0 ? -v : v; }

void setEmpty(NumEntry* e) {
  e->len = 0;
  e->buf[0] = '\0';
  e->fresh = false;
}

bool put(NumEntry* e, char c) {     // append; false when the buffer is full
  if ((uint8_t)(e->len + 1) >= kCap) return false;
  e->buf[e->len++] = c;
  e->buf[e->len] = '\0';
  return true;
}

bool hasPoint(const NumEntry* e) { return strchr(e->buf, '.') != nullptr; }
bool negative(const NumEntry* e) { return e->len > 0 && e->buf[0] == '-'; }

// Digits before the point, and after it.
void counts(const NumEntry* e, uint8_t* ints, uint8_t* fracs) {
  *ints = 0;
  *fracs = 0;
  bool after = false;
  for (uint8_t i = 0; i < e->len; ++i) {
    const char c = e->buf[i];
    if (c == '.') after = true;
    else if (c >= '0' && c <= '9') { if (after) ++*fracs; else ++*ints; }
  }
}

// Integer digits the range allows: those of the larger magnitude, before the scale.
uint8_t maxIntDigits(const NumEntry* e) {
  int64_t m = absl((int64_t)e->min);
  const int64_t mx = absl((int64_t)e->max);
  if (mx > m) m = mx;
  m /= pow10i(e->decimals);
  uint8_t n = 1;
  while (m >= 10) { m /= 10; ++n; }
  return n;
}

// The scaled value of the text; false when it holds no digit.
bool parse(const NumEntry* e, int64_t* out) {
  int64_t ip = 0, fp = 0;
  uint8_t ints, fracs;
  counts(e, &ints, &fracs);
  if (ints + fracs == 0) return false;
  bool after = false;
  uint8_t used = 0;
  for (uint8_t i = 0; i < e->len; ++i) {
    const char c = e->buf[i];
    if (c == '.') { after = true; continue; }
    if (c < '0' || c > '9') continue;
    if (!after) ip = ip * 10 + (c - '0');
    else { fp = fp * 10 + (c - '0'); ++used; }
  }
  for (; used < e->decimals; ++used) fp *= 10;
  int64_t v = ip * pow10i(e->decimals) + fp;
  *out = negative(e) ? -v : v;
  return true;
}

void startTyping(NumEntry* e) {
  if (e->fresh) setEmpty(e);
}

}  // namespace

void numBegin(NumEntry* e, int32_t min, int32_t max, int32_t initial, uint8_t decimals) {
  e->min = min;
  e->max = max;
  e->initial = initial;
  e->decimals = decimals > kMaxDecimals ? kMaxDecimals : decimals;
  setEmpty(e);
  // The old value as text: digits of |initial| padded to decimals + 1, the point inserted.
  char digits[24];
  uint8_t n = 0;
  uint64_t a = initial < 0 ? (uint64_t)(-(int64_t)initial) : (uint64_t)initial;
  do { digits[n++] = (char)('0' + (a % 10)); a /= 10; } while (a);
  while (n < e->decimals + 1) digits[n++] = '0';
  if (initial < 0) put(e, '-');
  for (int i = n - 1; i >= 0; --i) {
    if (!put(e, digits[i])) break;
    if (i == e->decimals && e->decimals > 0 && !put(e, '.')) break;
  }
  e->fresh = true;
}

void numDigit(NumEntry* e, uint8_t d) {
  if (d > 9) return;
  startTyping(e);
  const char c = (char)('0' + d);
  uint8_t ints, fracs;
  counts(e, &ints, &fracs);
  if (hasPoint(e)) {
    if (fracs < e->decimals) put(e, c);
    return;
  }
  const bool lone_zero = ints == 1 && e->buf[e->len - 1] == '0';   // "0" or "-0"
  if (lone_zero) {
    if (d != 0) e->buf[e->len - 1] = c;                          // no leading zero
    return;
  }
  if (ints >= maxIntDigits(e)) return;
  put(e, c);
}

void numPoint(NumEntry* e) {
  if (e->decimals == 0) return;
  startTyping(e);
  if (hasPoint(e)) return;
  uint8_t ints, fracs;
  counts(e, &ints, &fracs);
  if (ints == 0 && !put(e, '0')) return;
  put(e, '.');
}

void numSign(NumEntry* e) {
  if (e->min >= 0) return;
  startTyping(e);
  if (negative(e)) {
    memmove(e->buf, e->buf + 1, e->len);       // includes the NUL
    --e->len;
  } else if ((uint8_t)(e->len + 1) < kCap) {
    memmove(e->buf + 1, e->buf, (size_t)e->len + 1);
    e->buf[0] = '-';
    ++e->len;
  }
}

void numBackspace(NumEntry* e) {
  if (e->fresh) { setEmpty(e); return; }
  if (e->len > 0) e->buf[--e->len] = '\0';
}

void numClear(NumEntry* e) { setEmpty(e); }

const char* numText(const NumEntry* e) { return e->buf; }

NumState numState(const NumEntry* e) {
  if (e->fresh) return NumState::Fresh;
  int64_t v;
  if (!parse(e, &v)) return NumState::Empty;
  if (v < e->min) return NumState::TooLow;
  if (v > e->max) return NumState::TooHigh;
  return NumState::Valid;
}

bool numCommit(const NumEntry* e, int32_t* out) {
  const NumState s = numState(e);
  if (s == NumState::Fresh) { *out = e->initial; return true; }
  if (s != NumState::Valid) return false;
  int64_t v = 0;
  parse(e, &v);
  *out = (int32_t)v;
  return true;
}

}  // namespace ui
