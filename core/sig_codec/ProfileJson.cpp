// ProfileJson.cpp - profile <-> interchange JSON v1 (plan 18, section 6.2; contracts/profile_json).
// Standard library only, no heap, no floating point, no recursion.
//
// profileFromJson runs in three passes over the text, each iterative:
//   1. syntax (J3): one RFC 8259 value, nesting at most 16, held in a 16-bit stack;
//   2. J4a: the root is an object, and every root member "format" / "version" is right;
//   3. the shape walk (J4b) in document order, then validateProfile (J5).
// Pass 1 runs to the end of the text first, so a syntax error beats every other status.
#include "sig_codec/ProfileJson.h"

#include <string.h>

namespace sig {
namespace {

constexpr int kMaxDepth = 16;

inline bool isWs(uint8_t c) noexcept { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
inline bool isDigit(uint8_t c) noexcept { return c >= '0' && c <= '9'; }
inline int hexVal(uint8_t c) noexcept {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// ---- pass 1: syntax -----------------------------------------------------------------------

// Four hex digits at s[i, i+4); false if short or not hex.
bool hex4(const uint8_t* s, size_t n, size_t i, uint32_t* v) noexcept {
  if (i + 4 > n) return false;
  uint32_t r = 0;
  for (size_t k = 0; k < 4; ++k) {
    const int h = hexVal(s[i + k]);
    if (h < 0) return false;
    r = (r << 4) | uint32_t(h);
  }
  *v = r;
  return true;
}

// s[i] is the opening quote. On success *end is the index after the closing quote.
bool checkString(const uint8_t* s, size_t n, size_t i, size_t* end) noexcept {
  ++i;
  while (i < n) {
    const uint8_t c = s[i];
    if (c == '"') { *end = i + 1; return true; }
    if (c < 0x20) return false;
    if (c == '\\') {
      if (i + 1 >= n) return false;
      const uint8_t e = s[i + 1];
      if (e == '"' || e == '\\' || e == '/' || e == 'b' || e == 'f' || e == 'n' || e == 'r' || e == 't') {
        i += 2;
      } else if (e == 'u') {
        uint32_t u;
        if (!hex4(s, n, i + 2, &u)) return false;
        i += 6;
        if (u >= 0xDC00 && u <= 0xDFFF) return false;
        if (u >= 0xD800 && u <= 0xDBFF) {
          uint32_t lo;
          if (i + 2 > n || s[i] != '\\' || s[i + 1] != 'u' || !hex4(s, n, i + 2, &lo)) return false;
          if (lo < 0xDC00 || lo > 0xDFFF) return false;
          i += 6;
        }
      } else {
        return false;
      }
    } else if (c < 0x80) {
      ++i;
    } else {
      size_t need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
      if (i + need > n) return false;
      if (!utf8WellFormed(s + i, need)) return false;
      i += need;
    }
  }
  return false;
}

// s[i] is '-' or a digit. On success *end is the index after the number.
bool checkNumber(const uint8_t* s, size_t n, size_t i, size_t* end) noexcept {
  if (s[i] == '-') ++i;
  if (i >= n || !isDigit(s[i])) return false;
  if (s[i] == '0') ++i;
  else while (i < n && isDigit(s[i])) ++i;
  if (i < n && s[i] == '.') {
    ++i;
    if (i >= n || !isDigit(s[i])) return false;
    while (i < n && isDigit(s[i])) ++i;
  }
  if (i < n && (s[i] == 'e' || s[i] == 'E')) {
    ++i;
    if (i < n && (s[i] == '+' || s[i] == '-')) ++i;
    if (i >= n || !isDigit(s[i])) return false;
    while (i < n && isDigit(s[i])) ++i;
  }
  *end = i;
  return true;
}

bool literalAt(const uint8_t* s, size_t n, size_t i, const char* w, size_t wl) noexcept {
  return i + wl <= n && memcmp(s + i, w, wl) == 0;
}

bool syntaxOk(const uint8_t* s, size_t n) noexcept {
  enum St { Value, ValueOrEnd, KeyOrEnd, Key, Colon, After };
  St st = Value;
  uint32_t isObj = 0;   // bit d-1 set: the container at depth d is an object
  int depth = 0;
  size_t i = 0;
  for (;;) {
    while (i < n && isWs(s[i])) ++i;
    if (i >= n) return false;                    // the value or a closer is still owed
    const uint8_t c = s[i];
    if (st == Key || st == KeyOrEnd) {
      if (st == KeyOrEnd && c == '}') { --depth; ++i; st = depth == 0 ? Value : After; if (depth == 0) break; continue; }
      if (c != '"') return false;
      size_t e;
      if (!checkString(s, n, i, &e)) return false;
      i = e;
      st = Colon;
      continue;
    }
    if (st == Colon) {
      if (c != ':') return false;
      ++i;
      st = Value;
      continue;
    }
    if (st == After) {
      const bool obj = (isObj >> (depth - 1)) & 1u;
      if (c == ',') { ++i; st = obj ? Key : Value; continue; }
      if (c == (obj ? '}' : ']')) {
        --depth; ++i;
        if (depth == 0) break;
        continue;
      }
      return false;
    }
    // st is Value or ValueOrEnd: a value starts here
    if (st == ValueOrEnd && c == ']') {
      --depth; ++i;
      if (depth == 0) break;
      st = After;
      continue;
    }
    bool scalar = true;
    if (c == '{' || c == '[') {
      if (depth == kMaxDepth) return false;
      ++depth;
      if (c == '{') isObj |= 1u << (depth - 1); else isObj &= ~(1u << (depth - 1));
      ++i;
      st = c == '{' ? KeyOrEnd : ValueOrEnd;
      scalar = false;
    } else if (c == '"') {
      size_t e;
      if (!checkString(s, n, i, &e)) return false;
      i = e;
    } else if (c == '-' || isDigit(c)) {
      size_t e;
      if (!checkNumber(s, n, i, &e)) return false;
      i = e;
    } else if (c == 't' && literalAt(s, n, i, "true", 4)) {
      i += 4;
    } else if (c == 'f' && literalAt(s, n, i, "false", 5)) {
      i += 5;
    } else if (c == 'n' && literalAt(s, n, i, "null", 4)) {
      i += 4;
    } else {
      return false;
    }
    if (scalar) {
      if (depth == 0) break;
      st = After;
    }
  }
  while (i < n && isWs(s[i])) ++i;
  return i == n;
}

// ---- tokens over a text that passed syntaxOk ----------------------------------------------

enum Tk : uint8_t { TObj, TObjEnd, TArr, TArrEnd, TComma, TColon, TStr, TNum, TTrue, TFalse, TNull, TEnd };

struct Lx {
  const uint8_t* s;
  size_t n;
  size_t i;
  size_t b, e;   // span of the last string (without quotes, raw) or number token
};

Tk nextTok(Lx& x) noexcept {
  while (x.i < x.n && isWs(x.s[x.i])) ++x.i;
  if (x.i >= x.n) return TEnd;
  const uint8_t c = x.s[x.i];
  switch (c) {
    case '{': ++x.i; return TObj;
    case '}': ++x.i; return TObjEnd;
    case '[': ++x.i; return TArr;
    case ']': ++x.i; return TArrEnd;
    case ',': ++x.i; return TComma;
    case ':': ++x.i; return TColon;
    case 't': x.i += 4; return TTrue;
    case 'f': x.i += 5; return TFalse;
    case 'n': x.i += 4; return TNull;
    case '"': {
      size_t j = x.i + 1;
      x.b = j;
      while (x.s[j] != '"') j += x.s[j] == '\\' ? 2 : 1;
      x.e = j;
      x.i = j + 1;
      return TStr;
    }
    default: {
      x.b = x.i;
      size_t j = x.i;
      while (j < x.n && !isWs(x.s[j]) && x.s[j] != ',' && x.s[j] != ']' && x.s[j] != '}') ++j;
      x.e = j;
      x.i = j;
      return TNum;
    }
  }
}

// Decoded bytes of the string span [b, e): the first `cap` are stored, `*total` is the full length.
void decodeStr(const Lx& x, uint8_t* buf, size_t cap, size_t* total) noexcept {
  size_t t = 0, i = x.b;
  auto put = [&](uint8_t v) noexcept { if (t < cap) buf[t] = v; ++t; };
  while (i < x.e) {
    const uint8_t c = x.s[i];
    if (c != '\\') { put(c); ++i; continue; }
    const uint8_t e = x.s[i + 1];
    i += 2;
    switch (e) {
      case 'b': put('\b'); break;
      case 'f': put('\f'); break;
      case 'n': put('\n'); break;
      case 'r': put('\r'); break;
      case 't': put('\t'); break;
      case 'u': {
        uint32_t u = 0, lo = 0;
        hex4(x.s, x.n, i, &u);
        i += 4;
        if (u >= 0xD800 && u <= 0xDBFF) {
          hex4(x.s, x.n, i + 2, &lo);
          i += 6;
          u = 0x10000u + ((u - 0xD800u) << 10) + (lo - 0xDC00u);
        }
        if (u < 0x80) {
          put(uint8_t(u));
        } else if (u < 0x800) {
          put(uint8_t(0xC0 | (u >> 6))); put(uint8_t(0x80 | (u & 0x3F)));
        } else if (u < 0x10000) {
          put(uint8_t(0xE0 | (u >> 12))); put(uint8_t(0x80 | ((u >> 6) & 0x3F))); put(uint8_t(0x80 | (u & 0x3F)));
        } else {
          put(uint8_t(0xF0 | (u >> 18))); put(uint8_t(0x80 | ((u >> 12) & 0x3F)));
          put(uint8_t(0x80 | ((u >> 6) & 0x3F))); put(uint8_t(0x80 | (u & 0x3F)));
        }
        break;
      }
      default: put(e); break;   // " \ /
    }
  }
  *total = t;
}

bool strIs(const Lx& x, const char* w) noexcept {
  uint8_t b[24];
  size_t t;
  const size_t wl = strlen(w);
  decodeStr(x, b, sizeof b, &t);
  return t == wl && wl <= sizeof b && memcmp(b, w, wl) == 0;
}

// An index number: 0|[1-9][0-9]* with value <= 65535, as the token of a TNum.
bool indexNum(const Lx& x, uint32_t* v) noexcept {
  const size_t len = x.e - x.b;
  if (len == 0 || len > 5) return false;
  uint32_t r = 0;
  for (size_t k = x.b; k < x.e; ++k) {
    if (!isDigit(x.s[k])) return false;
    r = r * 10 + (x.s[k] - '0');
  }
  if (len > 1 && x.s[x.b] == '0') return false;
  if (r > 65535) return false;
  *v = r;
  return true;
}

// ---- pass 2: J4a --------------------------------------------------------------------------

// True when a root member "format" / "version" has a wrong value. Root is known to be an object.
bool versionBad(const uint8_t* s, size_t n) noexcept {
  Lx x{s, n, 0, 0, 0};
  int depth = 0;
  bool expectName = false;
  int which = 0;   // 1 format, 2 version: the next value token is checked
  for (;;) {
    const Tk t = nextTok(x);
    if (t == TEnd) return false;
    if (which != 0) {
      if (t == TColon) continue;
      const bool ok = which == 1 ? (t == TStr && strIs(x, "siggen.profile"))
                                 : (t == TNum && x.e - x.b == 1 && x.s[x.b] == '1');
      if (!ok) return true;
      which = 0;
    }
    const bool wasName = expectName;
    expectName = false;
    switch (t) {
      case TObj: case TArr: ++depth; if (depth == 1) expectName = true; break;
      case TObjEnd: case TArrEnd: --depth; break;
      case TComma: if (depth == 1) expectName = true; break;
      case TStr:
        if (wasName && depth == 1) {
          if (strIs(x, "format")) which = 1;
          else if (strIs(x, "version")) which = 2;
        }
        break;
      default: break;
    }
  }
}

// ---- pass 3: the shape walk ---------------------------------------------------------------

struct W {
  Lx x;
  Profile* out;
  size_t pool;
};

// Next member name of an object whose '{' is consumed. False at the closing brace.
bool member(W& w, bool first, uint8_t* nm, size_t cap, size_t* nlen) noexcept {
  Tk t = nextTok(w.x);
  if (!first) {
    if (t == TObjEnd) return false;
    t = nextTok(w.x);   // the comma was t; now the name
  } else if (t == TObjEnd) {
    return false;
  }
  decodeStr(w.x, nm, cap, nlen);
  nextTok(w.x);         // colon
  return true;
}

// Next array element: returns false at ']'; else *t is the element's first token.
bool element(W& w, bool first, Tk* t) noexcept {
  Tk k = nextTok(w.x);
  if (!first) {
    if (k == TArrEnd) return false;
    k = nextTok(w.x);
  } else if (k == TArrEnd) {
    return false;
  }
  *t = k;
  return true;
}

bool nameIs(const uint8_t* nm, size_t nlen, const char* w) noexcept {
  return nlen == strlen(w) && memcmp(nm, w, nlen) == 0;
}

enum Field : uint16_t {
  FMode = 1, FSensor = 2, FPolarity = 4, FInvert = 8, FPhase = 16, FTeeth = 32, FDuty = 64,
  FRuns = 128, FEdges = 256, FInitial = 512
};

Status walkDuty(W& w, Channel& c) noexcept {
  Tk t;
  uint32_t v[2] = {0, 0};
  int k = 0;
  if (!element(w, true, &t)) return Status::JsonShape;
  for (bool first = true;; first = false) {
    if (!first && !element(w, false, &t)) break;
    if (k == 2 || t != TNum || !indexNum(w.x, &v[k]) || v[k] > 255) return Status::JsonShape;
    ++k;
  }
  if (k != 2) return Status::JsonShape;
  c.duty_num = uint8_t(v[0]);
  c.duty_den = uint8_t(v[1]);
  return Status::Ok;
}

Status walkRuns(W& w, Channel& c) noexcept {
  Tk t;
  for (bool first = true; element(w, first, &t); first = false) {
    if (t != TArr) return Status::JsonShape;
    Tk u;
    if (!element(w, true, &u) || u != TStr) return Status::JsonShape;
    RunType rt;
    if (strIs(w.x, "t")) rt = RunType::Teeth;
    else if (strIs(w.x, "m")) rt = RunType::Missing;
    else if (strIs(w.x, "h")) rt = RunType::High;
    else return Status::BadRuns;
    uint32_t cnt;
    if (!element(w, false, &u) || u != TNum || !indexNum(w.x, &cnt)) return Status::JsonShape;
    if (cnt == 0 || cnt > 16383) return Status::BadRuns;
    if (element(w, false, &u)) return Status::JsonShape;
    if (w.pool >= kMaxPoolWords) return Status::PoolOverflow;
    w.out->pool[w.pool++] = makeRun(rt, uint16_t(cnt));
    ++c.word_count;
  }
  return Status::Ok;
}

Status walkEdges(W& w, Channel& c) noexcept {
  Tk t;
  for (bool first = true; element(w, first, &t); first = false) {
    uint32_t v;
    if (t != TNum || !indexNum(w.x, &v)) return Status::JsonShape;
    if (w.pool >= kMaxPoolWords) return Status::PoolOverflow;
    w.out->pool[w.pool++] = uint16_t(v);
    ++c.word_count;
  }
  return Status::Ok;
}

Status walkChannel(W& w, Channel& c) noexcept {
  uint16_t seen = 0;
  Mode mode = Mode::Symmetric;
  bool haveMode = false;
  uint8_t nm[16];
  size_t nlen;
  c.enabled = true;
  for (bool first = true; member(w, first, nm, sizeof nm, &nlen); first = false) {
    uint16_t f = 0;
    if (nameIs(nm, nlen, "mode")) f = FMode;
    else if (nameIs(nm, nlen, "sensor")) f = FSensor;
    else if (nameIs(nm, nlen, "polarity")) f = FPolarity;
    else if (nameIs(nm, nlen, "invert")) f = FInvert;
    else if (nameIs(nm, nlen, "phase")) f = FPhase;
    else if (nameIs(nm, nlen, "teeth")) f = FTeeth;
    else if (nameIs(nm, nlen, "duty")) f = FDuty;
    else if (nameIs(nm, nlen, "runs")) f = FRuns;
    else if (nameIs(nm, nlen, "edges")) f = FEdges;
    else if (nameIs(nm, nlen, "initial_high")) f = FInitial;
    else return Status::JsonShape;
    if (seen & f) return Status::JsonShape;
    if ((f == FRuns && (seen & FEdges)) || (f == FEdges && (seen & FRuns))) return Status::JsonShape;
    seen = uint16_t(seen | f);
    const Tk t = nextTok(w.x);
    uint32_t v;
    switch (f) {
      case FMode:
        if (t != TStr) return Status::JsonShape;
        if (strIs(w.x, "symmetric")) mode = Mode::Symmetric;
        else if (strIs(w.x, "missing")) mode = Mode::Missing;
        else if (strIs(w.x, "windows")) mode = Mode::Windows;
        else return Status::BadMode;
        haveMode = true;
        c.mode = mode;
        break;
      case FSensor:
        if (t != TStr) return Status::JsonShape;
        if (strIs(w.x, "hall")) c.sensor.type = SensorType::Hall;
        else if (strIs(w.x, "vr")) c.sensor.type = SensorType::Vr;
        else if (strIs(w.x, "optical")) c.sensor.type = SensorType::Optical;
        else return Status::BadSensor;
        break;
      case FPolarity:
        if (t != TStr) return Status::JsonShape;
        if (strIs(w.x, "normal")) c.sensor.polarity = VrPolarity::Normal;
        else if (strIs(w.x, "inverted")) c.sensor.polarity = VrPolarity::Inverted;
        else return Status::BadSensor;
        break;
      case FInvert:
        if (t != TTrue && t != TFalse) return Status::JsonShape;
        c.invert = t == TTrue;
        break;
      case FInitial:
        if (t != TTrue && t != TFalse) return Status::JsonShape;
        c.initial_high = t == TTrue;
        break;
      case FPhase:
        if (t != TNum || !indexNum(w.x, &v)) return Status::JsonShape;
        c.phase = uint16_t(v);
        break;
      case FTeeth:
        if (t != TNum || !indexNum(w.x, &v)) return Status::JsonShape;
        c.teeth = uint16_t(v);
        break;
      case FDuty: {
        if (t != TArr) return Status::JsonShape;
        const Status s = walkDuty(w, c);
        if (s != Status::Ok) return s;
        break;
      }
      case FRuns: {
        if (t != TArr) return Status::JsonShape;
        const Status s = walkRuns(w, c);
        if (s != Status::Ok) return s;
        break;
      }
      default: {   // FEdges
        if (t != TArr) return Status::JsonShape;
        const Status s = walkEdges(w, c);
        if (s != Status::Ok) return s;
        break;
      }
    }
  }
  if (!haveMode) return Status::JsonShape;
  const uint16_t common = FMode | FSensor | FPolarity | FInvert | FPhase;
  uint16_t want = common;
  if (mode == Mode::Symmetric) want = uint16_t(common | FTeeth | FDuty);
  else if (mode == Mode::Missing) want = uint16_t(common | FTeeth | FDuty | FRuns);
  else want = uint16_t(common | FInitial | FEdges);
  return seen == want ? Status::Ok : Status::JsonShape;
}

Status walkChannels(W& w) noexcept {
  Tk t;
  int idx = 0;
  for (bool first = true; element(w, first, &t); first = false) {
    if (idx == kChannels) return Status::JsonShape;
    if (t == TObj) {
      const Status s = walkChannel(w, w.out->ch[idx]);
      if (s != Status::Ok) return s;
    } else if (t != TNull) {
      return Status::JsonShape;
    }
    ++idx;
  }
  return idx == kChannels ? Status::Ok : Status::JsonShape;
}

Status copyText(const W& w, char* dst, bool key) noexcept {
  uint8_t b[kMaxTextLen + 1];
  size_t total;
  decodeStr(w.x, b, sizeof b, &total);
  const size_t m = total < sizeof b ? total : sizeof b;
  const Status s = key ? checkKeyBytes(b, m) : checkTextBytes(b, m);
  if (s != Status::Ok) return s;
  memcpy(dst, b, m);
  return Status::Ok;
}

Status walkRoot(W& w) noexcept {
  enum { RFormat = 1, RVersion = 2, RKey = 4, RName = 8, RTags = 16, RChannels = 32, RAll = 63 };
  uint8_t nm[16];
  size_t nlen;
  unsigned seen = 0;
  nextTok(w.x);   // '{'
  for (bool first = true; member(w, first, nm, sizeof nm, &nlen); first = false) {
    unsigned f = 0;
    if (nameIs(nm, nlen, "format")) f = RFormat;
    else if (nameIs(nm, nlen, "version")) f = RVersion;
    else if (nameIs(nm, nlen, "key")) f = RKey;
    else if (nameIs(nm, nlen, "name")) f = RName;
    else if (nameIs(nm, nlen, "tags")) f = RTags;
    else if (nameIs(nm, nlen, "channels")) f = RChannels;
    else return Status::JsonShape;
    if (seen & f) return Status::JsonShape;
    seen |= f;
    const Tk t = nextTok(w.x);
    Status s = Status::Ok;
    switch (f) {
      case RFormat: case RVersion: break;   // checked in J4a; one scalar token
      case RKey: case RName: case RTags:
        if (t != TStr) return Status::JsonShape;
        s = copyText(w, f == RKey ? w.out->key : f == RName ? w.out->name : w.out->tags, f == RKey);
        break;
      default:
        if (t != TArr) return Status::JsonShape;
        s = walkChannels(w);
        break;
    }
    if (s != Status::Ok) return s;
  }
  return seen == RAll ? Status::Ok : Status::JsonShape;
}

// ---- emitter ------------------------------------------------------------------------------

struct Sink {
  char* p;
  size_t cap, n;
  bool write;
  void put(char c) noexcept { if (write) p[n] = c; ++n; }
  void lit(const char* s) noexcept { while (*s) put(*s++); }
  void num(uint32_t v) noexcept {
    char d[10];
    int k = 0;
    do { d[k++] = char('0' + v % 10); v /= 10; } while (v != 0);
    while (k > 0) put(d[--k]);
  }
  void str(const char* s) noexcept {
    put('"');
    for (; *s; ++s) { if (*s == '"' || *s == '\\') put('\\'); put(*s); }
    put('"');
  }
};

void emitChannel(Sink& o, const Profile& p, int i) noexcept {
  const Channel& c = p.ch[i];
  if (!c.enabled) { o.lit("null"); return; }
  static constexpr const char* kModes[3] = {"symmetric", "missing", "windows"};
  static constexpr const char* kSensors[3] = {"hall", "vr", "optical"};
  o.lit("{\"mode\": "); o.str(kModes[uint8_t(c.mode)]);
  o.lit(", \"sensor\": "); o.str(kSensors[uint8_t(c.sensor.type)]);
  o.lit(", \"polarity\": "); o.str(c.sensor.polarity == VrPolarity::Normal ? "normal" : "inverted");
  o.lit(", \"invert\": "); o.lit(c.invert ? "true" : "false");
  o.lit(", \"phase\": "); o.num(c.phase);
  const uint16_t* w = channelWords(p, i);
  if (c.mode == Mode::Windows) {
    o.lit(", \"initial_high\": "); o.lit(c.initial_high ? "true" : "false");
    o.lit(", \"edges\": [");
    for (uint16_t k = 0; k < c.word_count; ++k) { if (k) o.lit(", "); o.num(w[k]); }
    o.put(']');
  } else {
    o.lit(", \"teeth\": "); o.num(c.teeth);
    o.lit(", \"duty\": ["); o.num(c.duty_num); o.lit(", "); o.num(c.duty_den); o.put(']');
    if (c.mode == Mode::Missing) {
      o.lit(", \"runs\": [");
      for (uint16_t k = 0; k < c.word_count; ++k) {
        if (k) o.lit(", ");
        const uint8_t t = runTypeBits(w[k]);
        o.lit("[\""); o.put(t == 0 ? 't' : t == 1 ? 'm' : 'h'); o.lit("\", "); o.num(runCount(w[k])); o.put(']');
      }
      o.put(']');
    }
  }
  o.put('}');
}

void emitAll(Sink& o, const Profile& p) noexcept {
  o.lit("{\n  \"format\": \"siggen.profile\",\n  \"version\": 1,\n  \"key\": "); o.str(p.key);
  o.lit(",\n  \"name\": "); o.str(p.name);
  o.lit(",\n  \"tags\": "); o.str(p.tags);
  o.lit(",\n  \"channels\": [\n");
  for (int i = 0; i < kChannels; ++i) {
    o.lit("    ");
    emitChannel(o, p, i);
    o.lit(i + 1 < kChannels ? ",\n" : "\n");
  }
  o.lit("  ]\n}\n");
}

}  // namespace

Status profileToJson(const Profile& p, char* out, size_t cap, size_t* len) noexcept {
  if (len != nullptr) *len = 0;
  if (out == nullptr || len == nullptr) return Status::BadArgument;
  const Status v = validateProfile(p);
  if (v != Status::Ok) return v;
  Sink count{nullptr, 0, 0, false};
  emitAll(count, p);
  if (count.n > cap || count.n > kMaxProfileJsonText) return Status::BadArgument;
  Sink w{out, cap, 0, true};
  emitAll(w, p);
  *len = w.n;
  return Status::Ok;
}

Status profileFromJson(const char* text, size_t len, Profile* out) noexcept {
  if (text == nullptr || out == nullptr) return Status::BadArgument;
  memset(out, 0, sizeof *out);
  if (len > kMaxProfileJsonInput) return Status::JsonTooLong;
  const uint8_t* s = reinterpret_cast<const uint8_t*>(text);
  if (!syntaxOk(s, len)) return Status::JsonSyntax;
  Status st;
  {
    Lx x{s, len, 0, 0, 0};
    if (nextTok(x) != TObj) { st = Status::JsonShape; goto done; }
  }
  if (versionBad(s, len)) { st = Status::JsonVersion; goto done; }
  {
    W w{{s, len, 0, 0, 0}, out, 0};
    st = walkRoot(w);
  }
  if (st == Status::Ok) st = validateProfile(*out);
done:
  if (st != Status::Ok) memset(out, 0, sizeof *out);
  return st;
}

}  // namespace sig
