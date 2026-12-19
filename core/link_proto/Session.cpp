// core/link_proto/Session.cpp - see Session.h.
#include "link_proto/Session.h"

#include <string.h>

#include "link_proto/Base64.h"
#include "sig_codec/Crc32.h"
#include "sig_codec/Record.h"
#include "sig_compile/Compile.h"
#include "sig_compile/Events.h"
#include "sig_model/Status.h"

namespace linkp {
namespace {

using app::ProfErr;
using sig::Status;

constexpr int64_t kIdMax = 2147483647;
constexpr size_t kRecMax = 1247;
constexpr uint8_t kStr = 1, kInt = 2, kNum = 3, kBool = 4, kNull = 5;

enum class Code : uint8_t {
  BadFrame, UnknownVerb, BadArgs, BadBase64, BadRecord, TooLarge, BadKey, NotFound, StoreFull, StoreIo, StoreDamaged,
  Compile, PeriodTooShort, NoProfile, Unsupported, Busy, QueueFull, TooManyEvents, PlayerLimit
};

const char* codeName(Code c) {
  switch (c) {
    case Code::BadFrame: return "BAD_FRAME";
    case Code::UnknownVerb: return "UNKNOWN_VERB";
    case Code::BadArgs: return "BAD_ARGS";
    case Code::BadBase64: return "BAD_BASE64";
    case Code::BadRecord: return "BAD_RECORD";
    case Code::TooLarge: return "TOO_LARGE";
    case Code::BadKey: return "BAD_KEY";
    case Code::NotFound: return "NOT_FOUND";
    case Code::StoreFull: return "STORE_FULL";
    case Code::StoreIo: return "STORE_IO";
    case Code::StoreDamaged: return "STORE_DAMAGED";
    case Code::Compile: return "COMPILE";
    case Code::PeriodTooShort: return "PERIOD_TOO_SHORT";
    case Code::NoProfile: return "NO_PROFILE";
    case Code::Unsupported: return "UNSUPPORTED";
    case Code::Busy: return "BUSY";
    case Code::QueueFull: return "QUEUE_FULL";
    case Code::TooManyEvents: return "TOO_MANY_EVENTS";
    case Code::PlayerLimit: return "PLAYER_LIMIT";
  }
  return "BAD_FRAME";
}

const char* codeText(Code c) {   // the lower-case words of the code; the D-L22 words for BUSY
  switch (c) {
    case Code::BadFrame: return "bad frame";
    case Code::UnknownVerb: return "unknown verb";
    case Code::BadArgs: return "bad args";
    case Code::BadBase64: return "bad base64";
    case Code::BadRecord: return "bad record";
    case Code::TooLarge: return "too large";
    case Code::BadKey: return "bad key";
    case Code::NotFound: return "not found";
    case Code::StoreFull: return "store full";
    case Code::StoreIo: return "store io";
    case Code::StoreDamaged: return "store damaged";
    case Code::Compile: return "compile";
    case Code::PeriodTooShort: return "period too short";
    case Code::NoProfile: return "no profile";
    case Code::Unsupported: return "unsupported";
    case Code::Busy: return "stop the output to save";
    case Code::QueueFull: return "queue full";
    case Code::TooManyEvents: return "too many events";
    case Code::PlayerLimit: return "player limit";
  }
  return "bad frame";
}

Code codeOf(ProfErr e) {
  switch (e) {
    case ProfErr::None: return Code::BadArgs;
    case ProfErr::BadRecord: return Code::BadRecord;
    case ProfErr::TooLarge: return Code::TooLarge;
    case ProfErr::BadKey: return Code::BadKey;
    case ProfErr::NotFound: return Code::NotFound;
    case ProfErr::StoreFull: return Code::StoreFull;
    case ProfErr::StoreIo: return Code::StoreIo;
    case ProfErr::StoreDamaged: return Code::StoreDamaged;
    case ProfErr::Compile: return Code::Compile;
    case ProfErr::PeriodTooShort: return Code::PeriodTooShort;
    case ProfErr::NoProfile: return Code::NoProfile;
    case ProfErr::BadArgs: return Code::BadArgs;
    case ProfErr::Unsupported: return Code::Unsupported;
    case ProfErr::TooManyEvents: return Code::TooManyEvents;
    case ProfErr::Busy: return Code::Busy;
    case ProfErr::PlayerLimit: return Code::PlayerLimit;
  }
  return Code::BadArgs;
}

// ---- output ---------------------------------------------------------------------------------------------

struct Out {
  char* p;
  size_t cap, n;
  bool over;
};

void put(Out* o, const char* s, size_t n) {
  if (o->over || o->n + n > o->cap) { o->over = true; return; }
  memcpy(o->p + o->n, s, n);
  o->n += n;
}
void lit(Out* o, const char* s) { put(o, s, strlen(s)); }
void ch(Out* o, char c) { put(o, &c, 1); }

void num(Out* o, uint32_t v) {
  char b[12];
  size_t i = sizeof b;
  do { b[--i] = char('0' + v % 10); v /= 10; } while (v != 0);
  put(o, b + i, sizeof b - i);
}
void snum(Out* o, int32_t v) {
  if (v < 0) { ch(o, '-'); num(o, uint32_t(-(int64_t(v)))); }
  else num(o, uint32_t(v));
}

// Length of the well-formed UTF-8 sequence at s[i] (RFC 3629), or 0 when the byte there starts none: a stray
// continuation byte, an overlong form, a surrogate, a value above U+10FFFF, or a sequence cut short by n.
size_t utf8Seq(const char* s, size_t i, size_t n) {
  const unsigned char b = static_cast<unsigned char>(s[i]);
  size_t need;
  unsigned lo = 0x80, hi = 0xBF;
  if (b >= 0xC2 && b <= 0xDF) need = 1;
  else if (b == 0xE0) { need = 2; lo = 0xA0; }
  else if (b == 0xED) { need = 2; hi = 0x9F; }
  else if (b >= 0xE1 && b <= 0xEF) need = 2;
  else if (b == 0xF0) { need = 3; lo = 0x90; }
  else if (b == 0xF4) { need = 3; hi = 0x8F; }
  else if (b >= 0xF1 && b <= 0xF3) need = 3;
  else return 0;
  if (i + need >= n) return 0;
  for (size_t k = 1; k <= need; ++k) {
    const unsigned char c = static_cast<unsigned char>(s[i + k]);
    if (c < (k == 1 ? lo : 0x80u) || c > (k == 1 ? hi : 0xBFu)) return 0;
  }
  return need + 1;
}

// A JSON string. The device never sends invalid UTF-8 (R-L1): a byte that is not part of a well-formed
// sequence is written as the escape \ufffd, so the frame stays ASCII there and a browser keeps the link.
void jstr(Out* o, const char* s, size_t n) {
  ch(o, '"');
  for (size_t i = 0; i < n; ++i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c == '"') {
      lit(o, "\\\"");
    } else if (c == '\\') {
      lit(o, "\\\\");
    } else if (c < 0x20) {
      constexpr char hex[] = "0123456789abcdef";
      const char b[6] = {'\\', 'u', '0', '0', hex[c >> 4], hex[c & 15]};
      put(o, b, 6);
    } else if (c < 0x80) {
      ch(o, char(c));
    } else {
      const size_t k = utf8Seq(s, i, n);
      if (k == 0) {
        lit(o, "\\ufffd");
      } else {
        put(o, s + i, k);
        i += k - 1;
      }
    }
  }
  ch(o, '"');
}
void jcstr(Out* o, const char* s) { jstr(o, s, strlen(s)); }

void member(Out* o, const char* name) {   // ,"name":
  ch(o, ',');
  ch(o, '"');
  lit(o, name);
  lit(o, "\":");
}
void mnum(Out* o, const char* name, uint32_t v) { member(o, name); num(o, v); }
void mbool(Out* o, const char* name, bool v) { member(o, name); lit(o, v ? "true" : "false"); }
void mstr(Out* o, const char* name, const char* v) { member(o, name); jcstr(o, v); }

Out begin(Session* s) { return Out{s->b.out, s->b.out_cap, 0, false}; }

// {"t":"<t>"[,"id":N]  -- the caller adds members and calls finish()
void open(Session* s, Out* o, const char* t, bool with_id) {
  lit(o, "{\"t\":\"");
  lit(o, t);
  ch(o, '"');
  if (with_id && s->id >= 0) { lit(o, ",\"id\":"); num(o, uint32_t(s->id)); }
}

void sendRaw(Session* s, const Host& h, Out* o) {
  if (o->over) {   // a frame that does not fit: the request fails, the connection stays usable
    Out e = begin(s);
    open(s, &e, "ack", true);
    lit(&e, ",\"ok\":false,\"err\":\"too large\",\"code\":\"TOO_LARGE\"}\n");
    if (e.over) return;
    h.emit(h.ctx, e.p, e.n);
    return;
  }
  h.emit(h.ctx, o->p, o->n);
}

void finish(Session* s, const Host& h, Out* o) {
  lit(o, "}\n");
  sendRaw(s, h, o);
}

void fail(Session* s, const Host& h, Code c, bool with_id, Status st = Status::Ok) {
  ++s->rejected;
  Out o = begin(s);
  open(s, &o, "ack", with_id);
  lit(&o, ",\"ok\":false");
  mstr(&o, "err", codeText(c));
  mstr(&o, "code", codeName(c));
  if (st != Status::Ok) mstr(&o, "status", sig::statusName(st));
  finish(s, h, &o);
}

void failId(Session* s, const Host& h, Code c, Status st = Status::Ok) { fail(s, h, c, true, st); }

void okAck(Session* s, Out* o) {   // {"t":"ack","id":N,"ok":true
  open(s, o, "ack", true);
  lit(o, ",\"ok\":true");
}

// ---- parsing ----------------------------------------------------------------------------------------------

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isHex(char c) { return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

size_t skipWs(const char* l, size_t i, size_t n) {
  while (i < n && (l[i] == ' ' || l[i] == '\t' || l[i] == '\n' || l[i] == '\r')) ++i;
  return i;
}

// l[*pi] is the opening quote. On success *pi is the index after the closing quote.
bool scanString(const char* l, size_t* pi, size_t n, uint8_t* esc) {
  size_t i = *pi + 1;
  *esc = 0;
  while (i < n) {
    const unsigned char c = static_cast<unsigned char>(l[i]);
    if (c == '"') { *pi = i + 1; return true; }
    if (c < 0x20) return false;
    if (c == '\\') {
      *esc = 1;
      if (i + 1 >= n) return false;
      const char e = l[i + 1];
      if (e == 'u') {
        if (i + 5 >= n || !isHex(l[i + 2]) || !isHex(l[i + 3]) || !isHex(l[i + 4]) || !isHex(l[i + 5])) return false;
        i += 6;
      } else if (e == '"' || e == '\\' || e == '/' || e == 'b' || e == 'f' || e == 'n' || e == 'r' || e == 't') {
        i += 2;
      } else {
        return false;
      }
      continue;
    }
    ++i;
  }
  return false;
}

// The JSON number grammar. An integer has no fraction and no exponent; its value saturates.
bool scanNumber(const char* l, size_t* pi, size_t n, uint8_t* type, int64_t* iv) {
  size_t i = *pi;
  bool neg = false;
  if (i < n && l[i] == '-') { neg = true; ++i; }
  if (i >= n || !isDigit(l[i])) return false;
  uint64_t v = 0;
  if (l[i] == '0') {
    ++i;
  } else {
    while (i < n && isDigit(l[i])) {
      if (v < 922337203685477580ull) v = v * 10 + uint64_t(l[i] - '0');
      else v = 9223372036854775807ull;
      ++i;
    }
  }
  bool frac = false;
  if (i < n && l[i] == '.') {
    ++i;
    if (i >= n || !isDigit(l[i])) return false;
    while (i < n && isDigit(l[i])) ++i;
    frac = true;
  }
  if (i < n && (l[i] == 'e' || l[i] == 'E')) {
    ++i;
    if (i < n && (l[i] == '+' || l[i] == '-')) ++i;
    if (i >= n || !isDigit(l[i])) return false;
    while (i < n && isDigit(l[i])) ++i;
    frac = true;
  }
  *pi = i;
  *type = frac ? kNum : kInt;
  *iv = neg ? -int64_t(v) : int64_t(v);
  return true;
}

bool literal(const char* l, size_t* pi, size_t n, const char* word) {
  const size_t k = strlen(word);
  if (*pi + k > n || memcmp(l + *pi, word, k) != 0) return false;
  *pi += k;
  return true;
}

// A flat JSON object as Python's json.loads reads it, every value a string, number, bool or null.
// False: not valid JSON, not an object, or a nested value. At most kMembers members are kept.
bool parseFrame(Session* s, char* l, size_t n) {
  s->nm = 0;
  size_t i = skipWs(l, 0, n);
  if (i >= n || l[i] != '{') return false;
  i = skipWs(l, i + 1, n);
  if (i < n && l[i] == '}') return skipWs(l, i + 1, n) == n;
  for (;;) {
    if (i >= n || l[i] != '"') return false;
    Member m;
    memset(&m, 0, sizeof m);
    uint8_t kesc = 0;
    const size_t kstart = i + 1;
    if (!scanString(l, &i, n, &kesc)) return false;
    const size_t klen = i - 1 - kstart;
    m.key = l + kstart;
    m.key_len = (kesc != 0 || klen >= 255) ? uint8_t(255) : uint8_t(klen);   // a name with an escape matches no member
    i = skipWs(l, i, n);
    if (i >= n || l[i] != ':') return false;
    i = skipWs(l, i + 1, n);
    if (i >= n) return false;
    const char c = l[i];
    if (c == '"') {
      const size_t vstart = i + 1;
      if (!scanString(l, &i, n, &m.esc)) return false;
      m.type = kStr;
      m.val = l + vstart;
      m.val_len = uint32_t(i - 1 - vstart);
    } else if (c == '-' || isDigit(c)) {
      const size_t vstart = i;
      if (!scanNumber(l, &i, n, &m.type, &m.ival)) return false;
      m.val = l + vstart;
      m.val_len = uint32_t(i - vstart);
    } else if (c == 't') {
      if (!literal(l, &i, n, "true")) return false;
      m.type = kBool;
      m.ival = 1;
    } else if (c == 'f') {
      if (!literal(l, &i, n, "false")) return false;
      m.type = kBool;
    } else if (c == 'n') {
      if (!literal(l, &i, n, "null")) return false;
      m.type = kNull;
    } else {
      return false;   // an object or an array (a nested value), or garbage
    }
    if (s->nm < kMembers) s->m[s->nm++] = m;
    i = skipWs(l, i, n);
    if (i >= n) return false;
    if (l[i] == ',') { i = skipWs(l, i + 1, n); continue; }
    if (l[i] == '}') return skipWs(l, i + 1, n) == n;
    return false;
  }
}

Member* find(Session* s, const char* name) {   // the last member of that name wins
  const size_t k = strlen(name);
  for (size_t i = s->nm; i > 0; --i) {
    Member& m = s->m[i - 1];
    if (m.key_len == k && memcmp(m.key, name, k) == 0) return &m;
  }
  return nullptr;
}

void putUtf8(char* dst, size_t cap, size_t* n, uint32_t cp) {
  char b[4];
  size_t k;
  if (cp < 0x80) { b[0] = char(cp); k = 1; }
  else if (cp < 0x800) { b[0] = char(0xC0 | (cp >> 6)); b[1] = char(0x80 | (cp & 63)); k = 2; }
  else if (cp < 0x10000) { b[0] = char(0xE0 | (cp >> 12)); b[1] = char(0x80 | ((cp >> 6) & 63)); b[2] = char(0x80 | (cp & 63)); k = 3; }
  else { b[0] = char(0xF0 | (cp >> 18)); b[1] = char(0x80 | ((cp >> 12) & 63)); b[2] = char(0x80 | ((cp >> 6) & 63)); b[3] = char(0x80 | (cp & 63)); k = 4; }
  for (size_t i = 0; i < k; ++i) {
    if (dst != nullptr && *n + 1 < cap) dst[*n] = b[i];
    ++*n;
  }
}

uint32_t hex4(const char* p) {
  uint32_t v = 0;
  for (int i = 0; i < 4; ++i) {
    const char c = p[i];
    v = v * 16 + uint32_t(isDigit(c) ? c - '0' : (c | 0x20) - 'a' + 10);
  }
  return v;
}

// One escape at r[*i] (a backslash): appends its text to dst, advances *i.
void unescape(const char* r, size_t len, size_t* i, char* dst, size_t cap, size_t* n) {
  const char e = r[*i + 1];
  if (e == 'u') {
    uint32_t cp = hex4(r + *i + 2);
    *i += 6;
    if (cp >= 0xD800 && cp < 0xDC00 && *i + 5 < len && r[*i] == '\\' && r[*i + 1] == 'u') {
      const uint32_t lo = hex4(r + *i + 2);
      if (lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); *i += 6; }
    }
    putUtf8(dst, cap, n, cp);
    return;
  }
  char c = e;
  if (e == 'b') c = '\b'; else if (e == 'f') c = '\f'; else if (e == 'n') c = '\n'; else if (e == 'r') c = '\r'; else if (e == 't') c = '\t';
  if (dst != nullptr && *n + 1 < cap) dst[*n] = c;
  ++*n;
  *i += 2;
}

// The decoded text of a string member, NUL-terminated, cut at cap - 1. Returns the full decoded length.
// Nothing in the line is written.
size_t copyStr(const Member& m, char* dst, size_t cap) {
  size_t n = 0;
  for (size_t i = 0; i < m.val_len;) {
    if (m.val[i] != '\\') {
      if (dst != nullptr && n + 1 < cap) dst[n] = m.val[i];
      ++n;
      ++i;
    } else {
      unescape(m.val, m.val_len, &i, dst, cap, &n);
    }
  }
  if (dst != nullptr && cap > 0) dst[n < cap ? n : cap - 1] = 0;
  return n;
}

// Decodes a string member where it stands (the result is never longer than the text). Used on members
// of a protocol-2 request only: the protocol-1 path hands the line on as it came.
void decodeInPlace(Member* m) {
  if (m->esc == 0) return;
  size_t out = 0;
  for (size_t i = 0; i < m->val_len;) {
    if (m->val[i] != '\\') m->val[out++] = m->val[i++];
    else unescape(m->val, m->val_len, &i, m->val, 0xFFFFFFFFu, &out);   // the write position stays behind the read position
  }
  m->val_len = uint32_t(out);
  m->esc = 0;
}

// An integer member in lo..hi; absent gives `def` when has_default. 0: ok, 1: bad.
int intArg(Session* s, const char* name, int64_t lo, int64_t hi, bool has_default, int64_t def, int64_t* out) {
  const Member* m = find(s, name);
  if (m == nullptr) {
    if (!has_default) return 1;
    *out = def;
    return 0;
  }
  if (m->type != kInt || m->ival < lo || m->ival > hi) return 1;
  *out = m->ival;
  return 0;
}

// ---- the verbs -------------------------------------------------------------------------------------------------------

enum class V : uint8_t { Put, Get, List, Delete, Apply, Status, Compile, Phase, None };

V v2verb(const char* t) {
  if (strcmp(t, "profile.put") == 0) return V::Put;
  if (strcmp(t, "profile.get") == 0) return V::Get;
  if (strcmp(t, "profile.list") == 0) return V::List;
  if (strcmp(t, "profile.delete") == 0) return V::Delete;
  if (strcmp(t, "profile.apply") == 0) return V::Apply;
  if (strcmp(t, "profile.status") == 0) return V::Status;
  if (strcmp(t, "profile.compile") == 0) return V::Compile;
  if (strcmp(t, "phase.set") == 0) return V::Phase;
  return V::None;
}

bool isLegacy(const char* t) {
  const char* const verbs[] = {"hello", "list", "scan", "provision", "forgetWifi", "rpm", "start", "stop", "invert",
                               "selBuiltin", "selNamed", "loadDsl", "sweep", "comp", "capStart", "capStop", "save"};
  for (const char* v : verbs)
    if (strcmp(t, v) == 0) return true;
  return false;
}

bool verbOn(const Caps& c, V v) {
  switch (v) {
    case V::Put: case V::Get: case V::List: case V::Delete: return c.store;
    case V::Apply: return c.play;
    case V::Phase: return c.play && c.phase;
    case V::Status: case V::Compile: return true;
    case V::None: return false;
  }
  return false;
}

// The record argument: base64 in member "rec", decoded into the session's record buffer.
bool recArg(Session* s, const Host& h, size_t* len) {
  Member* m = find(s, "rec");
  if (m == nullptr || m->type != kStr) { failId(s, h, Code::BadArgs); return false; }
  decodeInPlace(m);
  size_t n = 0;
  if (!b64Decode(m->val, m->val_len, s->b.rec, s->b.rec_cap, &n)) { failId(s, h, Code::BadBase64); return false; }
  if (n > kRecMax || n > s->b.rec_cap) { failId(s, h, Code::TooLarge, Status::RecTooLong); return false; }
  *len = n;
  return true;
}

// The key argument: member "key", at most 63 bytes (its characters are checked by the profile library).
bool keyArg(Session* s, const Host& h, char key[64]) {
  const Member* m = find(s, "key");
  if (m == nullptr || m->type != kStr) { failId(s, h, Code::BadArgs); return false; }
  char tmp[72];
  const size_t n = copyStr(*m, tmp, sizeof tmp);
  if (n > 63 || strlen(tmp) != n) { failId(s, h, Code::BadKey, Status::BadKey); return false; }
  memcpy(key, tmp, n + 1);
  return true;
}

// Calls the profile library for the request in s->call. True on success; else the reply has been sent.
bool callProfile(Session* s, const Host& h, app::CmdType type) {
  app::Command cmd;
  cmd.type = type;
  cmd.u.prof = &s->call;
  app::CallResult res;
  res.status = app::CallStatus::Ok;
  res.text = nullptr;
  if (h.call == nullptr || !h.call(h.ctx, cmd, &res)) { failId(s, h, Code::QueueFull); return false; }
  if (res.status == app::CallStatus::Unsupported) { failId(s, h, Code::Unsupported); return false; }
  if (res.status == app::CallStatus::NotFound) { failId(s, h, Code::NotFound); return false; }
  if (res.status != app::CallStatus::Ok) { failId(s, h, Code::QueueFull); return false; }
  if (s->call.err != ProfErr::None) {
    failId(s, h, codeOf(s->call.err), s->call.sig_status != 0 ? Status(s->call.sig_status) : Status::Ok);
    return false;
  }
  return true;
}

void prepare(Session* s) { memset(&s->call, 0, sizeof s->call); }

void doPut(Session* s, const Host& h) {
  size_t len = 0;
  if (!recArg(s, h, &len)) return;
  prepare(s);
  s->call.rec = s->b.rec;
  s->call.rec_len = uint16_t(len);
  if (!callProfile(s, h, app::CmdType::ProfilePut)) return;
  Out o = begin(s);
  okAck(s, &o);
  member(&o, "key");
  jcstr(&o, s->call.out_key);
  mnum(&o, "crc", s->call.crc);
  mnum(&o, "len", uint32_t(len));
  mnum(&o, "gen", s->call.store_gen);
  finish(s, h, &o);
}

void doGet(Session* s, const Host& h) {
  char key[64];
  if (!keyArg(s, h, key)) return;
  prepare(s);
  s->call.key = key;
  s->call.dst = s->b.rec;
  s->call.dst_cap = uint16_t(s->b.rec_cap > 0xFFFF ? 0xFFFF : s->b.rec_cap);
  if (!callProfile(s, h, app::CmdType::ProfileGet)) return;
  Out o = begin(s);
  okAck(s, &o);
  member(&o, "key");
  jcstr(&o, key);
  member(&o, "rec");
  ch(&o, '"');
  const size_t need = b64EncodedLen(s->call.out_len);
  if (!o.over && o.n + need + 1 <= o.cap) o.n += b64Encode(s->b.rec, s->call.out_len, o.p + o.n, o.cap - o.n);
  else o.over = true;
  ch(&o, '"');
  mnum(&o, "crc", s->call.crc);
  finish(s, h, &o);
}

void doDelete(Session* s, const Host& h) {
  char key[64];
  if (!keyArg(s, h, key)) return;
  prepare(s);
  s->call.key = key;
  if (!callProfile(s, h, app::CmdType::ProfileDelete)) return;
  Out o = begin(s);
  okAck(s, &o);
  member(&o, "key");
  jcstr(&o, key);
  mnum(&o, "gen", s->call.store_gen);
  finish(s, h, &o);
}

void doList(Session* s, const Host& h) {
  int64_t from = 0, mx = 0;
  if (intArg(s, "from", 0, kIdMax, true, 0, &from) != 0 || intArg(s, "max", 1, kIdMax, true, s->caps.list_page, &mx) != 0) {
    failId(s, h, Code::BadArgs);
    return;
  }
  if (mx > s->caps.list_page) mx = s->caps.list_page;
  uint32_t total = 0, gen = 0, done = 0;
  while (done < uint32_t(mx)) {   // mx >= 1 (list_page >= 1): the first call always runs and sets total and gen
    uint32_t want = uint32_t(mx) - done;
    if (want > kListBatch) want = kListBatch;
    const uint32_t got = h.list(h.ctx, uint32_t(from) + done, s->rows, want, &total, &gen);
    for (uint32_t k = 0; k < got; ++k) {
      char name[64];
      name[0] = 0;
      if (!h.name(h.ctx, s->rows[k].key, name)) name[0] = 0;
      name[63] = 0;
      Out o = begin(s);
      open(s, &o, "prof", true);
      mnum(&o, "i", uint32_t(from) + done + k);
      mstr(&o, "key", s->rows[k].key);
      mstr(&o, "name", name);
      mnum(&o, "len", s->rows[k].rec_len);
      mnum(&o, "crc", s->rows[k].crc);
      finish(s, h, &o);
    }
    done += got;
    if (got < want) break;
  }
  Out o = begin(s);
  okAck(s, &o);
  mnum(&o, "n", done);
  mnum(&o, "total", total);
  member(&o, "next");
  snum(&o, uint64_t(from) + done < total ? int32_t(uint64_t(from) + done) : -1);
  mnum(&o, "gen", gen);
  finish(s, h, &o);
}

// Exactly one of rec and key. A record is decoded into s->b.rec (*len); a key is copied (*by_key).
bool pick(Session* s, const Host& h, bool* by_key, size_t* len, char key[64]) {
  const bool has_rec = find(s, "rec") != nullptr;
  const bool has_key = find(s, "key") != nullptr;
  if (has_rec == has_key) { failId(s, h, Code::BadArgs); return false; }
  *by_key = has_key;
  return has_key ? keyArg(s, h, key) : recArg(s, h, len);
}

void playFields(Out* o, const app::ProfileCall& c) {
  mnum(o, "ecrc", c.ecrc);
  mnum(o, "events", c.events);
  mnum(o, "cycle_deg", c.cycle_deg);
  mnum(o, "p0", c.phase[0]);
  mnum(o, "p1", c.phase[1]);
  mnum(o, "p2", c.phase[2]);
  mstr(o, "player", c.slots != 0 ? "table" : "events");
  mnum(o, "slots", c.slots);
  mnum(o, "q_units", c.q_units);
}

void doApply(Session* s, const Host& h) {
  bool by_key = false;
  size_t len = 0;
  char key[64];
  if (!pick(s, h, &by_key, &len, key)) return;
  prepare(s);
  if (by_key) {
    s->call.key = key;
  } else {
    s->call.rec = s->b.rec;
    s->call.rec_len = uint16_t(len);
  }
  if (!callProfile(s, h, app::CmdType::ProfileApply)) return;
  Out o = begin(s);
  okAck(s, &o);
  member(&o, "key");
  jcstr(&o, s->call.out_key);
  mnum(&o, "crc", s->call.crc);
  playFields(&o, s->call);
  finish(s, h, &o);
}

void doStatus(Session* s, const Host& h) {
  memset(&s->st, 0, sizeof s->st);
  h.status(h.ctx, &s->st);
  Out o = begin(s);
  okAck(s, &o);
  mbool(&o, "applied", s->st.applied != 0);
  if (s->st.applied != 0) {
    mbool(&o, "scratch", s->st.scratch != 0);
    member(&o, "key");
    jcstr(&o, s->st.key);
    mnum(&o, "crc", s->st.crc);
    mnum(&o, "ecrc", s->st.ecrc);
    mnum(&o, "events", s->st.events);
    mnum(&o, "cycle_deg", s->st.cycle_deg);
    mnum(&o, "p0", s->st.phase[0]);
    mnum(&o, "p1", s->st.phase[1]);
    mnum(&o, "p2", s->st.phase[2]);
    mstr(&o, "player", s->st.player != 0 ? "table" : "events");
    mnum(&o, "slots", s->st.slots);
    mnum(&o, "q_units", s->st.q_units);
  }
  finish(s, h, &o);
}

void doPhase(Session* s, const Host& h) {
  int64_t channel = 0, units = 0;
  if (intArg(s, "ch", 0, 2, false, 0, &channel) != 0 || intArg(s, "units", 0, 65535, false, 0, &units) != 0) {
    failId(s, h, Code::BadArgs);
    return;
  }
  prepare(s);
  s->call.channel = uint8_t(channel);
  s->call.units = uint16_t(units);
  if (!callProfile(s, h, app::CmdType::PhaseSet)) return;
  Out o = begin(s);
  okAck(s, &o);
  mnum(&o, "ch", uint32_t(channel));
  mnum(&o, "units", uint32_t(units));
  mnum(&o, "ecrc", s->call.ecrc);
  mnum(&o, "events", s->call.events);
  mnum(&o, "p0", s->call.phase[0]);
  mnum(&o, "p1", s->call.phase[1]);
  mnum(&o, "p2", s->call.phase[2]);
  mstr(&o, "player", s->call.slots != 0 ? "table" : "events");
  mnum(&o, "slots", s->call.slots);
  mnum(&o, "q_units", s->call.q_units);
  finish(s, h, &o);
}

uint32_t eventsCrc(const sig::EdgeEvent* ev, size_t n) {
  uint32_t crc = 0;
  for (size_t i = 0; i < n; ++i) {
    const uint8_t b[4] = {uint8_t(ev[i].angle & 0xFFu), uint8_t(ev[i].angle >> 8), ev[i].state, 0};
    crc = sig::crc32(b, 4, crc);
  }
  return crc;
}

// Base64 of `cnt` events, as the text of a JSON string (no quotes). Four bytes an event, little endian.
void putEvents(Out* o, const sig::EdgeEvent* ev, size_t cnt) {
  constexpr size_t kChunk = 48;   // events: 192 bytes, a multiple of 3, so padding can only end the last chunk
  uint8_t raw[kChunk * 4];
  for (size_t at = 0; at < cnt; at += kChunk) {
    const size_t k = cnt - at < kChunk ? cnt - at : kChunk;
    for (size_t i = 0; i < k; ++i) {
      raw[4 * i] = uint8_t(ev[at + i].angle & 0xFFu);
      raw[4 * i + 1] = uint8_t(ev[at + i].angle >> 8);
      raw[4 * i + 2] = ev[at + i].state;
      raw[4 * i + 3] = 0;
    }
    const size_t need = b64EncodedLen(4 * k);
    if (o->over || o->n + need > o->cap) { o->over = true; return; }
    o->n += b64Encode(raw, 4 * k, o->p + o->n, o->cap - o->n);
  }
}

void doCompile(Session* s, const Host& h) {
  bool by_key = false;
  size_t len = 0;
  char key[64];
  if (!pick(s, h, &by_key, &len, key)) return;
  if (by_key) {   // the stored record, through the profile library
    prepare(s);
    s->call.key = key;
    s->call.dst = s->b.rec;
    s->call.dst_cap = uint16_t(s->b.rec_cap > 0xFFFF ? 0xFFFF : s->b.rec_cap);
    if (!callProfile(s, h, app::CmdType::ProfileGet)) return;
    len = s->call.out_len;
  }
  const Status ds = sig::decodeProfile(s->b.rec, len, &s->prof);
  if (ds != Status::Ok) {
    failId(s, h, ds == Status::BadKey ? Code::BadKey : (ds == Status::RecTooLong ? Code::TooLarge : Code::BadRecord), ds);
    return;
  }
  int64_t from = 0, mx = 0;
  if (intArg(s, "from", 0, kIdMax, true, 0, &from) != 0 || intArg(s, "max", 1, kIdMax, true, s->caps.compile_page, &mx) != 0) {
    failId(s, h, Code::BadArgs);
    return;
  }
  if (mx > s->caps.compile_page) mx = s->caps.compile_page;
  const size_t cap = s->b.ev_cap < s->caps.events_max ? s->b.ev_cap : size_t(s->caps.events_max);
  sig::CompileInfo info;
  info.count = 0;
  info.cycle_deg = 0;
  const Status cs = sig::compileProfile(s->prof, sig::CompileOptions(), s->b.ev, cap, &info);
  if (cs == Status::TooManyEvents) { failId(s, h, Code::TooManyEvents); return; }
  if (cs != Status::Ok) { failId(s, h, Code::Compile, cs); return; }
  const size_t n = info.count;
  if (s->caps.player_slots_360 != 0 && uint64_t(sig::minEventGap(s->b.ev, n)) * info.cycle_deg < 65536u) {
    failId(s, h, Code::PlayerLimit);
    return;
  }
  size_t cnt = 0;
  if (uint64_t(from) < n) {
    cnt = n - size_t(from);
    if (cnt > size_t(mx)) cnt = size_t(mx);
  }
  Out o = begin(s);
  okAck(s, &o);
  mnum(&o, "total", uint32_t(n));
  mnum(&o, "n", uint32_t(cnt));
  member(&o, "next");
  snum(&o, cnt > 0 && uint64_t(from) + cnt < n ? int32_t(uint64_t(from) + cnt) : -1);
  mnum(&o, "cycle_deg", info.cycle_deg);
  mnum(&o, "ecrc", eventsCrc(s->b.ev, n));
  member(&o, "ev");
  ch(&o, '"');
  if (cnt > 0) putEvents(&o, s->b.ev + size_t(from), cnt);
  ch(&o, '"');
  finish(s, h, &o);
}

typedef void (*Handler)(Session*, const Host&);
constexpr Handler kHandlers[] = {doPut, doGet, doList, doDelete, doApply, doStatus, doCompile, doPhase};   // in the order of V

// ---- hello and caps ----------------------------------------------------------------------------------------------------

void putVerbs(Out* o, const Caps& c) {
  ch(o, '[');
  bool first = true;
  const char* v = c.verbs != nullptr ? c.verbs : "";
  while (*v != 0) {
    const char* e = v;
    while (*e != 0 && *e != ',') ++e;
    if (e > v) {
      if (!first) ch(o, ',');
      first = false;
      jstr(o, v, size_t(e - v));
    }
    v = *e == ',' ? e + 1 : e;
  }
  const V order[] = {V::Put, V::Get, V::List, V::Delete, V::Apply, V::Status, V::Compile, V::Phase};
  const char* const names[] = {"profile.put", "profile.get", "profile.list", "profile.delete", "profile.apply",
                               "profile.status", "profile.compile", "phase.set"};
  for (size_t i = 0; i < 8; ++i) {
    if (!verbOn(c, order[i])) continue;
    if (!first) ch(o, ',');
    first = false;
    jcstr(o, names[i]);
  }
  ch(o, ']');
}

void sendCaps(Session* s, const Host& h, uint8_t proto) {
  const Caps& c = s->caps;
  Out o = begin(s);
  open(s, &o, "caps", true);
  mnum(&o, "proto", proto);
  mnum(&o, "proto_min", c.proto_min);
  mnum(&o, "proto_max", c.proto_max);
  mstr(&o, "fw", c.fw != nullptr ? c.fw : "");
  mstr(&o, "board", c.board != nullptr ? c.board : "");
  mstr(&o, "player", c.player_table ? "table" : "events");
  mstr(&o, "ui_class", c.ui_class == app::UiClass::Compact ? "compact" : c.ui_class == app::UiClass::Expanded ? "expanded" : "headless");
  member(&o, "transports");
  lit(&o, c.ws ? "[\"tcp\",\"ws\"]" : "[\"tcp\"]");
  mnum(&o, "max_line", uint32_t(kMaxLine));
  member(&o, "limits");
  lit(&o, "{\"rec_min\":16,\"rec_max\":1247,\"key_max\":63,\"name_max\":63,\"pool_words\":512,\"channels\":3");
  mnum(&o, "player_slots_360", c.player_slots_360);
  mnum(&o, "store_records", c.store_records);
  mnum(&o, "store_bytes", c.store_bytes);
  mnum(&o, "list_page", c.list_page);
  mnum(&o, "compile_page", c.compile_page);
  mnum(&o, "events_max", c.events_max);
  ch(&o, '}');
  member(&o, "features");
  lit(&o, c.dsl ? "{\"dsl\":true" : "{\"dsl\":false");
  mbool(&o, "profile_store", c.store);
  mbool(&o, "profile_play", c.play);
  mbool(&o, "phase", c.phase);
  mbool(&o, "wifi", c.wifi);
  mbool(&o, "store_write_running", c.store_write_running);
  ch(&o, '}');
  member(&o, "verbs");
  putVerbs(&o, c);
  finish(s, h, &o);
}

void doHello(Session* s, const Host& h) {
  int64_t p = 0;
  const Member* m = find(s, "proto");
  if (m != nullptr) {
    if (m->type != kInt || m->ival < 0) { failId(s, h, Code::BadArgs); return; }
    p = m->ival;
  }
  if (p <= 1 || s->caps.proto_max < 2) { h.legacy(h.ctx, s->b.line); return; }
  const int64_t top = p < int64_t(s->caps.proto_max) ? p : int64_t(s->caps.proto_max);
  s->proto = uint8_t(top);
  sendCaps(s, h, uint8_t(top));
  h.hello2(h.ctx);
}

}  // namespace

void sessionInit(Session* s, const Caps& caps, const Buffers& b) {
  memset(s, 0, sizeof *s);
  s->caps = caps;
  s->b = b;
  s->id = -1;
}

void onOverflow(Session* s, const Host& h) {
  s->id = -1;
  fail(s, h, Code::BadFrame, false);
}

void onLine(Session* s, const Host& h, const char* line, size_t n) {
  ++s->frames;
  s->id = -1;
  if (n > kMaxLine || n + 1 > s->b.line_cap) { fail(s, h, Code::BadFrame, false); return; }
  memcpy(s->b.line, line, n);
  s->b.line[n] = 0;
  const bool v2 = s->proto >= 2;
  const Member* t = nullptr;
  if (parseFrame(s, s->b.line, n)) t = find(s, "t");
  if (t == nullptr || t->type != kStr) {
    if (v2) fail(s, h, Code::BadFrame, false);
    return;
  }
  const Member* idm = find(s, "id");
  if (idm != nullptr && idm->type == kInt && idm->ival >= 0 && idm->ival <= kIdMax) s->id = int32_t(idm->ival);
  char verb[40];
  const size_t vn = copyStr(*t, verb, sizeof verb);
  if (vn >= sizeof verb) verb[0] = 0;               // longer than any verb: it is none of them
  if (strcmp(verb, "hello") == 0) { doHello(s, h); return; }
  if (isLegacy(verb)) { h.legacy(h.ctx, s->b.line); return; }
  if (!v2) return;
  const V v = v2verb(verb);
  if (v == V::None) {
    if (s->id >= 0) failId(s, h, Code::UnknownVerb);
    return;
  }
  if (s->id < 0) { fail(s, h, Code::BadArgs, false); return; }
  if (!verbOn(s->caps, v)) { failId(s, h, Code::Unsupported); return; }
  kHandlers[size_t(v)](s, h);   // through a table, so that no handler's frame is added to this one
}

}  // namespace linkp
