// test_link_session.cpp - core/link_proto (cycle 20 gate L3, plan 20 sections 6.5 and 6.6): the line assembler and the
// protocol session. Every non-board row of contracts/fixtures/protocol is replayed through the real
// onLine() on both transports (TCP through the line assembler, WebSocket through the frame decoder), over
// a record store and the profile library, against the expectations the Python reference wrote. The
// host's protocol-1 side (hello, list, rpm, ...) is a small stand-in written here; the rest is production code.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "app_profile/AppProfile.h"
#include "link_proto/Base64.h"
#include "link_proto/Line.h"
#include "link_proto/Session.h"
#include "link_ws/Ws.h"
#include "rec_ram_file.h"
#include "sig_codec/Crc32.h"
#include "sig_codec/Record.h"
#include "sig_compile/Compile.h"
#include "sig_test_util.h"

using app::ProfErr;

// ---- a small JSON value (test code) -----------------------------------------------------------------------

struct J {
  enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
  bool b = false;
  std::string s;                                   // Str: the text; Num: the token as written
  std::vector<J> a;
  std::vector<std::pair<std::string, J>> o;
  const J* get(const std::string& k) const {
    for (const auto& kv : o) if (kv.first == k) return &kv.second;
    return nullptr;
  }
  bool isInt() const { return t == Num && s.find_first_of(".eE") == std::string::npos; }
  std::string str(const char* k) const { const J* v = get(k); return v && v->t == Str ? v->s : std::string(); }
};

static void utf8(std::string* o, uint32_t cp) {
  if (cp < 0x80) *o += char(cp);
  else if (cp < 0x800) { *o += char(0xC0 | (cp >> 6)); *o += char(0x80 | (cp & 63)); }
  else if (cp < 0x10000) { *o += char(0xE0 | (cp >> 12)); *o += char(0x80 | ((cp >> 6) & 63)); *o += char(0x80 | (cp & 63)); }
  else { *o += char(0xF0 | (cp >> 18)); *o += char(0x80 | ((cp >> 12) & 63)); *o += char(0x80 | ((cp >> 6) & 63)); *o += char(0x80 | (cp & 63)); }
}

struct P {
  const std::string& s;
  size_t i = 0;
  bool ok = true;
  explicit P(const std::string& t) : s(t) {}
  void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\t' || s[i] == '\r')) ++i; }
  uint32_t hex4() {
    uint32_t v = 0;
    for (int k = 0; k < 4; ++k) {
      const char c = i < s.size() ? s[i++] : '0';
      v = v * 16 + uint32_t(c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
    }
    return v;
  }
  std::string str() {
    std::string o;
    ++i;
    while (i < s.size() && s[i] != '"') {
      if (s[i] == '\\') {
        ++i;
        const char c = s[i++];
        if (c == 'n') o += '\n'; else if (c == 't') o += '\t'; else if (c == 'r') o += '\r';
        else if (c == 'b') o += '\b'; else if (c == 'f') o += '\f';
        else if (c == 'u') {
          uint32_t cp = hex4();
          if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') { i += 2; cp = 0x10000 + ((cp - 0xD800) << 10) + (hex4() - 0xDC00); }
          utf8(&o, cp);
        } else o += c;
      } else o += s[i++];
    }
    ++i;
    return o;
  }
  J val() {
    J v;
    ws();
    if (i >= s.size()) { ok = false; return v; }
    if (s[i] == '{') {
      v.t = J::Obj;
      ++i; ws();
      if (s[i] == '}') { ++i; return v; }
      for (;;) {
        ws();
        std::string k = str();
        ws(); ++i;                                  // ':'
        v.o.push_back({k, val()});
        ws();
        if (s[i] == ',') { ++i; continue; }
        ++i;
        break;
      }
    } else if (s[i] == '[') {
      v.t = J::Arr;
      ++i; ws();
      if (s[i] == ']') { ++i; return v; }
      for (;;) {
        v.a.push_back(val());
        ws();
        if (s[i] == ',') { ++i; continue; }
        ++i;
        break;
      }
    } else if (s[i] == '"') {
      v.t = J::Str;
      v.s = str();
    } else if (s.compare(i, 4, "true") == 0) { v.t = J::Bool; v.b = true; i += 4; }
    else if (s.compare(i, 5, "false") == 0) { v.t = J::Bool; v.b = false; i += 5; }
    else if (s.compare(i, 4, "null") == 0) { v.t = J::Null; i += 4; }
    else {
      v.t = J::Num;
      const size_t b = i;
      while (i < s.size() && (strchr("+-0123456789.eE", s[i]) != nullptr)) ++i;
      if (i == b) ok = false;
      v.s = s.substr(b, i - b);
    }
    return v;
  }
};

static J parse(const std::string& text, bool* ok = nullptr) {
  P p(text);
  J v = p.val();
  p.ws();
  if (ok) *ok = p.ok && p.i == text.size();
  return v;
}

static void esc(std::string* o, const std::string& s) {
  *o += '"';
  for (unsigned char c : s) {
    if (c == '"') *o += "\\\""; else if (c == '\\') *o += "\\\\";
    else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); *o += b; }
    else *o += char(c);
  }
  *o += '"';
}

static void dump(const J& v, std::string* o) {
  switch (v.t) {
    case J::Null: *o += "null"; break;
    case J::Bool: *o += v.b ? "true" : "false"; break;
    case J::Num: *o += v.s; break;
    case J::Str: esc(o, v.s); break;
    case J::Arr: *o += '['; for (size_t k = 0; k < v.a.size(); ++k) { if (k) *o += ','; dump(v.a[k], o); } *o += ']'; break;
    case J::Obj: *o += '{'; for (size_t k = 0; k < v.o.size(); ++k) { if (k) *o += ','; esc(o, v.o[k].first); *o += ':'; dump(v.o[k].second, o); } *o += '}'; break;
  }
}
static std::string dumps(const J& v) { std::string o; dump(v, &o); return o; }

static std::string mem(const J& j, const char* k) {   // the value as text, "<none>" when the member is absent
  const J* v = j.get(k);
  return v ? (v->t == J::Bool ? (v->b ? "true" : "false") : v->s) : std::string("<none>");
}
static bool flag(const J& j, const char* k) { const J* v = j.get(k); return v && v->t == J::Bool && v->b; }
static J first(const std::vector<J>& v) { return v.empty() ? J() : v[0]; }

static bool sameKind(const J& a, const J& b) { return a.t == b.t; }

// A member that the expectation lists equals the frame's, unless it is volatile (same kind of value then).
static bool equalJ(const J& want, const J& got) {
  if (want.t != got.t) return false;
  switch (want.t) {
    case J::Null: return true;
    case J::Bool: return want.b == got.b;
    case J::Num: return want.s == got.s || (want.isInt() && got.isInt() && strtoll(want.s.c_str(), nullptr, 10) == strtoll(got.s.c_str(), nullptr, 10));
    case J::Str: return want.s == got.s;
    case J::Arr:
      if (want.a.size() != got.a.size()) return false;
      for (size_t k = 0; k < want.a.size(); ++k) if (!equalJ(want.a[k], got.a[k])) return false;
      return true;
    case J::Obj:
      if (want.o.size() != got.o.size()) return false;
      for (const auto& kv : want.o) { const J* g = got.get(kv.first); if (!g || !equalJ(kv.second, *g)) return false; }
      return true;
  }
  return false;
}

typedef std::map<std::string, std::vector<std::string>> Volatile;

static bool frameMatches(const J& want, const J& got, const Volatile& vol) {
  if (want.str("t") != got.str("t")) return false;
  const auto it = vol.find(want.str("t"));
  for (const auto& kv : want.o) {
    const J* g = got.get(kv.first);
    if (!g) return false;
    bool isvol = false;
    if (it != vol.end()) for (const auto& m : it->second) if (m == kv.first) isvol = true;
    if (isvol ? !sameKind(kv.second, *g) : !equalJ(kv.second, *g)) return false;
  }
  return true;
}

// ---- the device under test --------------------------------------------------------------------------------------

struct Opts {
  uint32_t records = 1000, max_bytes = 262144, events_max = 163840;
  app::UiClass ui = app::UiClass::Headless;
  bool proto1 = false;
  uint16_t slots = 0;       // 360: the board's table player
  bool store = true, play = true, phase = true, wifi = false, ws = true, write_running = true;
  const char* fw = "sim-1";
  const char* board = "host_sim";
  size_t ev_cap = 163840;
};

// Strict UTF-8 (RFC 3629): no overlong form, no surrogate, nothing above U+10FFFF, no truncated sequence.
// Written here on purpose: it must not be the code under test.
static bool strictUtf8(const std::string& s) {
  size_t i = 0;
  while (i < s.size()) {
    const unsigned char b = static_cast<unsigned char>(s[i]);
    size_t need = 0;
    unsigned lo = 0x80, hi = 0xBF;
    if (b < 0x80) { ++i; continue; }
    else if (b >= 0xC2 && b <= 0xDF) need = 1;
    else if (b == 0xE0) { need = 2; lo = 0xA0; }
    else if (b == 0xED) { need = 2; hi = 0x9F; }
    else if (b >= 0xE1 && b <= 0xEF) need = 2;
    else if (b == 0xF0) { need = 3; lo = 0x90; }
    else if (b == 0xF4) { need = 3; hi = 0x8F; }
    else if (b >= 0xF1 && b <= 0xF3) need = 3;
    else return false;
    if (i + need >= s.size()) return false;
    for (size_t k = 1; k <= need; ++k) {
      const unsigned char c = static_cast<unsigned char>(s[i + k]);
      if (c < (k == 1 ? lo : 0x80u) || c > (k == 1 ? hi : 0xBFu)) return false;
    }
    i += need + 1;
  }
  return true;
}

struct Dev {
  rectest::RamFile rf;
  std::unique_ptr<rectest::Store> store;
  std::vector<uint8_t> rec_buf, scratch, line_buf;
  std::vector<char> out_buf;
  std::vector<sig::EdgeEvent> ev;
  app_profile::State ps;
  bool running = false;
  linkp::Caps caps;
  linkp::Session sess;
  linkp::Host host;
  std::vector<std::string> emitted;                                // frames, each without its "\n"
  std::function<bool(const app::Command&, app::CallResult*)> call_override;
  int calls = 0;
  bool bad_emit = false;

  explicit Dev(const Opts& o = Opts(), const std::vector<uint8_t>* pack = nullptr)
      : rec_buf(1300), scratch(1300), line_buf(linkp::kMaxLine + 8), out_buf(linkp::kMaxLine + 8), ev(o.ev_cap) {
    if (pack) rf.f[0] = *pack;
    store.reset(new rectest::Store(&rf, o.records, o.max_bytes));
    app_profile::Config c;
    memset(&c, 0, sizeof c);
    c.store = &store->ps;
    c.player.ctx = this;
    c.player.play = [](void*, const sig::Profile&, const sig::EdgeEvent*, size_t, uint16_t) { return ProfErr::None; };
    c.player.running = [](void* x) { return static_cast<Dev*>(x)->running; };
    c.player.slots_per_360 = o.slots;
    c.rec = scratch.data();
    c.rec_cap = uint16_t(scratch.size());
    c.ev = ev.data();
    c.ev_cap = ev.size();
    c.events_max = o.events_max;
    app_profile::init(&ps, c);
    memset(&caps, 0, sizeof caps);
    caps.fw = o.fw;
    caps.board = o.board;
    caps.ui_class = o.ui;
    caps.proto_min = 1;
    caps.proto_max = o.proto1 ? 1 : 2;
    caps.store_records = o.records;
    caps.store_bytes = o.max_bytes;
    caps.list_page = 32;
    caps.compile_page = 256;
    caps.events_max = o.events_max;
    caps.dsl = false; caps.store = o.store; caps.play = o.play; caps.phase = o.phase; caps.wifi = o.wifi; caps.ws = o.ws;
    caps.player_table = o.slots != 0;
    caps.player_slots_360 = o.slots;
    caps.store_write_running = o.write_running;
    caps.verbs = "hello,list,rpm,start,stop,invert,selBuiltin,selNamed,sweep,capStart,capStop";
    linkp::Buffers b;
    b.rec = rec_buf.data(); b.rec_cap = rec_buf.size();
    b.out = out_buf.data(); b.out_cap = linkp::kMaxLine;
    b.ev = ev.data(); b.ev_cap = ev.size();
    b.line = reinterpret_cast<char*>(line_buf.data()); b.line_cap = linkp::kMaxLine + 1;
    linkp::sessionInit(&sess, caps, b);
    host.ctx = this;
    host.emit = [](void* x, const char* p, size_t n) {
      Dev* d = static_cast<Dev*>(x);
      if (n < 2 || n > linkp::kMaxLine + 1 || p[n - 1] != '\n' || memchr(p, '\n', n - 1) != nullptr) d->bad_emit = true;
      d->emitted.push_back(std::string(p, n ? n - 1 : 0));
    };
    host.call = [](void* x, const app::Command& cmd, app::CallResult* res) {
      Dev* d = static_cast<Dev*>(x);
      ++d->calls;
      res->status = app::CallStatus::Ok;
      res->text = nullptr;
      if (d->call_override) return d->call_override(cmd, res);
      app_profile::exec(&d->ps, cmd.type, cmd.u.prof);
      return true;
    };
    host.list = [](void* x, uint32_t from, rec::Row* rows, uint32_t max, uint32_t* total, uint32_t* gen) {
      Dev* d = static_cast<Dev*>(x);
      const rec::Stats st = rec::stats(&d->store->ps);
      *total = st.records;
      *gen = st.generation;
      return rec::list(&d->store->ps, from, rows, max);
    };
    host.name = [](void* x, const char* key, char name[64]) { return rec::name(&static_cast<Dev*>(x)->store->ps, key, name) == rec::Err::Ok; };
    host.status = [](void* x, app::ProfileStatus* st) { app_profile::status(&static_cast<Dev*>(x)->ps, st); };
    host.legacy = [](void* x, const char* line) { static_cast<Dev*>(x)->legacy(line); };
    host.hello2 = [](void* x) { Dev* d = static_cast<Dev*>(x); d->emitted.push_back(d->linkFrame()); d->emitted.push_back(d->telFrame()); };
  }

  static std::string linkFrame() { return "{\"t\":\"link\",\"mode\":\"STA\",\"ssid\":\"sim\",\"ip\":\"127.0.0.1\",\"rssi\":0,\"mdns\":\"siggen\"}"; }
  static std::string telFrame() {
    return "{\"t\":\"tel\",\"rpm\":0,\"baseRpm\":1000,\"run\":false,\"pat\":\"\",\"deg\":360,\"mask\":1,\"inv\":false,\"edge\":0,\"cycUs\":0,\"drop\":0,\"stall\":0}";
  }

  // The protocol-1 side of the simulator, as the reference Session.legacy() has it.
  std::vector<std::string> legacy_lines;
  void legacy(const char* line) {
    legacy_lines.push_back(line);
    if (strlen(line) > linkp::kMaxLine) bad_emit = true;
    bool ok = false;
    const J o = parse(line, &ok);
    const std::string t = o.str("t");
    const J* idv = o.get("id");
    std::string id;
    if (idv && idv->isInt()) {
      const long long v = strtoll(idv->s.c_str(), nullptr, 10);
      if (v >= 0 && v <= 2147483647 && idv->s.size() < 12) id = ",\"id\":" + std::to_string(v);
    }
    auto ack = [&](bool good, const char* text) {
      emitted.push_back("{\"t\":\"ack\"" + id + (good ? ",\"ok\":true}" : std::string(",\"ok\":false,\"err\":\"") + text + "\"}"));
    };
    if (t == "hello") { emitted.push_back(linkFrame()); emitted.push_back(telFrame()); catalog(); return; }
    if (t == "list") { catalog(); return; }
    if (t == "scan" || t == "provision" || t == "forgetWifi" || t == "loadDsl" || t == "save" || t == "comp") { ack(false, "unsupported"); return; }
    if (t == "rpm") { const J* v = o.get("v"); if (v && v->isInt()) ack(true, ""); else ack(false, "bad rpm"); return; }
    if (t == "start" || t == "stop") { running = (t == "start"); ack(true, ""); return; }
    if (t == "invert" || t == "sweep" || t == "capStart" || t == "capStop") { ack(true, ""); return; }
    if (t == "selBuiltin") { ack(false, "bad index"); return; }
    if (t == "selNamed") { const J* k = o.get("key"); ack(false, k && k->t == J::Str ? "unknown key" : "bad key"); return; }
  }
  void catalog() { emitted.push_back("{\"t\":\"catBegin\",\"n\":0}"); emitted.push_back("{\"t\":\"catEnd\"}"); }

  // ---- transports ----
  // Sends one request as the transport would deliver it. Returns false when the connection would be closed
  // (WebSocket): the close code is appended to `emitted` as {"$close":code}.
  void sendTcp(const std::string& text) {
    linkp::LineAsm la;
    std::vector<char> buf(linkp::kMaxLine + 1);
    linkp::lineInit(&la, buf.data(), buf.size());
    const std::string wire = text + "\n";
    size_t at = 0;
    while (at < wire.size()) {
      size_t used = 0;
      const char* ln = nullptr;
      size_t ll = 0;
      const linkp::LineEv e = linkp::lineFeed(&la, reinterpret_cast<const uint8_t*>(wire.data()) + at, wire.size() - at, &used, &ln, &ll);
      at += used;
      if (e == linkp::LineEv::Line) linkp::onLine(&sess, host, ln, ll);
      else if (e == linkp::LineEv::Overflow) linkp::onOverflow(&sess, host);
      else if (used == 0) break;
    }
  }
  void sendWs(const std::string& text) {
    std::vector<uint8_t> mb(linkp::kMaxLine);
    ws::Decoder d;
    ws::decoderInit(&d, mb.data(), mb.size());
    std::vector<uint8_t> f;
    f.push_back(0x81);
    const size_t n = text.size();
    if (n < 126) f.push_back(uint8_t(0x80 | n));
    else if (n < 65536) { f.push_back(0x80 | 126); f.push_back(uint8_t(n >> 8)); f.push_back(uint8_t(n)); }
    else { f.push_back(0x80 | 127); for (int k = 7; k >= 0; --k) f.push_back(uint8_t(uint64_t(n) >> (8 * k))); }
    const uint8_t key[4] = {0x12, 0x34, 0x56, 0x78};
    f.insert(f.end(), key, key + 4);
    for (size_t i = 0; i < n; ++i) f.push_back(uint8_t(text[i]) ^ key[i & 3]);
    size_t at = 0;
    while (at < f.size()) {
      size_t used = 0, tl = 0;
      const char* t = nullptr;
      const ws::Feed e = ws::feed(&d, f.data() + at, f.size() - at, &used, &t, &tl);
      at += used;
      if (e == ws::Feed::Text) linkp::onLine(&sess, host, t, tl);
      else if (e == ws::Feed::TooBig) { emitted.push_back("{\"$close\":1009}"); return; }
      else if (e == ws::Feed::Bad || e == ws::Feed::Close) { emitted.push_back("{\"$close\":" + std::to_string(d.close_code) + "}"); return; }
      else if (used == 0) break;
    }
  }
  void send(const std::string& text, bool wsock) { if (wsock) sendWs(text); else sendTcp(text); }
  // The frames the last send produced, parsed.
  std::vector<J> take() {
    std::vector<J> v;
    for (const auto& e : emitted) { bool ok = false; J j = parse(e, &ok); CHECK(ok); CHECK(strictUtf8(e)); v.push_back(j); }
    emitted.clear();
    return v;
  }
};

static std::string readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

static std::vector<std::string> splitLines(const std::string& s) {
  std::vector<std::string> v;
  size_t at = 0;
  while (at < s.size()) {
    size_t e = s.find('\n', at);
    if (e == std::string::npos) e = s.size();
    if (e > at) v.push_back(s.substr(at, e - at));
    at = e + 1;
  }
  return v;
}

// ---- fixture replay ---------------------------------------------------------------------------------------------

static Volatile loadVolatile() {
  Volatile v;
  bool ok = false;
  const J p = parse(readFile("contracts/protocol.json"), &ok);
  CHECK(ok);
  const J* frames = p.get("frames");
  CHECK(frames != nullptr);
  if (!frames) return v;
  for (const auto& f : frames->o) {
    const J* mem = f.second.get("members");
    if (!mem) continue;
    for (const auto& m : mem->o) {
      const J* vol = m.second.get("volatile");
      if (vol && vol->t == J::Bool && vol->b) v[f.first].push_back(m.first);
    }
  }
  return v;
}

static Opts optsFrom(const std::string& text) {
  Opts o;
  std::istringstream in(text);
  std::string a;
  while (in >> a) {
    if (a == "--records") { in >> o.records; }
    else if (a == "--max-bytes") { in >> o.max_bytes; }
    else if (a == "--events-max") { in >> o.events_max; }
    else if (a == "--ui-class") { std::string c; in >> c; o.ui = c == "compact" ? app::UiClass::Compact : c == "expanded" ? app::UiClass::Expanded : app::UiClass::Headless; }
    else if (a == "--proto1") { o.proto1 = true; }
    else { CHECK(false); }
  }
  return o;
}

struct Totals { int rows = 0, ran = 0, skipped_board = 0, steps = 0, fails = 0; std::map<std::string, int> per_section; };

static void replayRow(const J& row, const Volatile& vol, const std::string& file, Totals* t) {
  ++t->rows;
  const J* board = row.get("board");
  if (board && board->t == J::Bool && board->b) { ++t->skipped_board; return; }
  const std::string section = row.str("section"), name = row.str("name");
  std::vector<std::string> trs;
  const J* trj = row.get("transports");
  if (trj) for (const auto& x : trj->a) trs.push_back(x.s); else { trs.push_back("tcp"); trs.push_back("ws"); }
  std::vector<uint8_t> pack;
  const std::string store = row.str("store");
  if (!store.empty()) {
    const std::string raw = readFile("contracts/fixtures/profile_store/" + store);
    CHECK(!raw.empty());
    pack.assign(raw.begin(), raw.end());
  }
  for (const std::string& tr : trs) {
    ++t->ran;
    const int before = sigtest::failures();
    Dev dev(optsFrom(row.str("opts")), store.empty() ? nullptr : &pack);
    const bool wsock = tr == "ws";
    std::vector<J> pending;
    { bool ok = false; pending.push_back(parse(Dev::linkFrame(), &ok)); }                   // the greeting on accept
    const J* steps = row.get("steps");
    CHECK(steps != nullptr);
    if (!steps) continue;
    int si = 0;
    for (const J& st : steps->a) {
      ++t->steps;
      std::vector<J> got;
      const J* snd = st.get("send");
      if (snd) {
        const J* rawv = snd->get("$raw");
        const std::string text = rawv ? rawv->s : dumps(*snd);
        dev.send(text, wsock);
        got = dev.take();
      } else {
        got = pending;
        pending.clear();
      }
      const J* exp = st.get("expect");
      size_t gi = 0;
      std::string why;
      if (exp) {
        for (const J& w : exp->a) {
          if (w.get("$close")) {
            bool found = false;
            for (size_t k = gi; k < got.size(); ++k) if (equalJ(w, got[k])) found = true;
            if (!found) why = "close missing";
            gi = got.size();
            continue;
          }
          if (w.get("$catalog")) {
            if (gi < got.size() && got[gi].str("t") == "catBegin") {
              ++gi;
              while (gi < got.size() && got[gi].str("t") == "pat") ++gi;
              if (gi < got.size() && got[gi].str("t") == "catEnd") ++gi; else why = "catEnd missing";
            } else why = "catalog missing";
            if (!why.empty()) break;
            continue;
          }
          while (gi < got.size() && (got[gi].str("t") == "tel" || got[gi].str("t") == "link") && got[gi].str("t") != w.str("t")) ++gi;
          if (gi >= got.size()) { why = "expected " + dumps(w) + " got nothing"; break; }
          if (!frameMatches(w, got[gi], vol)) { why = "expected " + dumps(w).substr(0, 300) + " got " + dumps(got[gi]).substr(0, 300); break; }
          ++gi;
        }
      }
      if (why.empty()) {
        std::string rest;
        for (size_t k = gi; k < got.size(); ++k)
          if (got[k].str("t") != "tel" && got[k].str("t") != "link") rest += dumps(got[k]).substr(0, 200) + " ";
        if (!rest.empty()) why = "unexpected frames " + rest;
      }
      if (!why.empty()) {
        printf("FAIL fixture %s/%s [%s] step %d: %s\n", section.c_str(), name.c_str(), tr.c_str(), si, why.c_str());
        ++sigtest::failures();
        break;
      }
      ++si;
    }
    CHECK(!dev.bad_emit);
    if (sigtest::failures() != before) ++t->fails;
    ++t->per_section[section];
  }
  (void)file;
}

static void testFixtures() {
  const Volatile vol = loadVolatile();
  Totals t;
  const char* sections[] = {"greeting", "legacy_hello", "legacy_control", "legacy_unsupported", "hello_caps", "hello_version",
                            "unknown_verb", "frame_errors", "put_get", "put_replace", "list_paging", "list_escape", "delete",
                            "apply_scratch", "apply_stored", "status", "compile_paging", "compile_builtin_parity", "phase",
                            "too_many_events", "errors", "limits", "base64"};
  for (const char* s : sections) {
    const std::string path = std::string("contracts/fixtures/protocol/") + s + ".ndjson";
    const std::string text = readFile(path);
    CHECK(!text.empty());
    for (const std::string& line : splitLines(text)) {
      bool ok = false;
      const J row = parse(line, &ok);
      CHECK(ok);
      if (ok) replayRow(row, vol, path, &t);
    }
  }
  printf("fixture_rows=%d runs=%d steps=%d skipped_board=%d failing_runs=%d sections=%d\n", t.rows, t.ran, t.steps, t.skipped_board,
         t.fails, int(t.per_section.size()));
  CHECK(t.rows >= 100);
  CHECK(t.ran >= 150);
  CHECK_EQ(t.fails, 0);
  CHECK_EQ(int(t.per_section.size()), 23);          // every section ran at least once
}

// ---- the line assembler -------------------------------------------------------------------------------------------

struct LineRun { std::vector<std::string> lines; int overflows = 0; };

static LineRun feedLines(const std::string& wire, size_t chunk) {
  LineRun r;
  linkp::LineAsm la;
  std::vector<char> buf(linkp::kMaxLine + 1);
  linkp::lineInit(&la, buf.data(), buf.size());
  size_t at = 0;
  while (at < wire.size()) {
    const size_t take = chunk < wire.size() - at ? chunk : wire.size() - at;
    size_t pos = 0;
    while (pos < take) {
      size_t used = 0, ll = 0;
      const char* ln = nullptr;
      const linkp::LineEv e = linkp::lineFeed(&la, reinterpret_cast<const uint8_t*>(wire.data()) + at + pos, take - pos, &used, &ln, &ll);
      pos += used;
      if (e == linkp::LineEv::Line) { CHECK(ln[ll] == 0); r.lines.push_back(std::string(ln, ll)); }
      else if (e == linkp::LineEv::Overflow) ++r.overflows;
      else { CHECK_EQ(pos, take); break; }
    }
    at += take;
  }
  return r;
}

static void testLineAssembler() {
  for (size_t chunk : {size_t(1), size_t(5), size_t(1000000)}) {
    LineRun r = feedLines("abc\ndef\n", chunk);
    CHECK(r.lines.size() == 2 && r.lines[0] == "abc" && r.lines[1] == "def" && r.overflows == 0);
    r = feedLines("abc\r\ndef\r\n", chunk);                               // "\r" is ignored
    CHECK(r.lines.size() == 2 && r.lines[0] == "abc" && r.lines[1] == "def");
    r = feedLines("\n\r\n\nabc\n\n", chunk);                              // an empty line is nothing
    CHECK(r.lines.size() == 1 && r.lines[0] == "abc");
    r = feedLines("abc", chunk);                                          // no terminator yet: nothing
    CHECK(r.lines.empty() && r.overflows == 0);
    const std::string max(linkp::kMaxLine, 'x');
    r = feedLines(max + "\nnext\n", chunk);                               // exactly max_line is a line
    CHECK(r.lines.size() == 2 && r.lines[0].size() == linkp::kMaxLine && r.lines[1] == "next" && r.overflows == 0);
    r = feedLines(max + "y\nnext\n", chunk);                              // one more: dropped, reported once, the next line is read
    CHECK(r.lines.size() == 1 && r.lines[0] == "next" && r.overflows == 1);
    r = feedLines(std::string(10000, 'z') + "\nok\n", chunk);
    CHECK(r.lines.size() == 1 && r.lines[0] == "ok" && r.overflows == 1);
    r = feedLines(max + "\r\ny\n", chunk);                                // the "\r" does not count
    CHECK(r.lines.size() == 2 && r.overflows == 0);
    r = feedLines(max + "y", chunk);                                      // still being dropped: no report before its "\n"
    CHECK(r.lines.empty() && r.overflows == 0);
    r = feedLines("a\nb\nc\n", chunk);
    CHECK(r.lines.size() == 3);
  }
}

// ---- frame parsing, routing and answers, beyond the fixtures --------------------------------------------------------

static std::vector<J> ask(Dev* d, const std::string& text, bool wsock = false) {
  d->send(text, wsock);
  return d->take();
}

static void hello(Dev* d) {
  auto f = ask(d, "{\"t\":\"hello\",\"proto\":2,\"id\":1}");
  CHECK(f.size() == 3 && f[0].str("t") == "caps");
}

static bool isErr(const std::vector<J>& f, const char* code) {
  return f.size() == 1 && f[0].str("t") == "ack" && f[0].get("ok") && !flag(f[0], "ok") && f[0].str("code") == code;
}

static void testFrameParsing() {
  Dev d;
  hello(&d);
  auto f = ask(&d, "{\"t\":\"profile.status\",\"id\":1,\"id\":2}");                       // the last member wins
  CHECK(f.size() == 1 && f[0].get("id") && mem(f[0], "id") == "2");
  f = ask(&d, "{\"t\":\"profile.\\u0073tatus\",\"id\":3}");                             // escapes in the verb
  CHECK(f.size() == 1 && f[0].get("applied") != nullptr);
  f = ask(&d, "  { \"t\" : \"profile.status\" , \"id\" : 4 }  ");
  CHECK(f.size() == 1 && f[0].get("id") && mem(f[0], "id") == "4");
  const char* bad[] = {"{\"t\":\"profile.status\",\"id\":1} x", "{\"t\":\"profile.status\",\"id\":1,}", "{\"t\":\"profile.status\" \"id\":1}",
                       "{\"t\":\"profile.status\",\"id\":01}", "{\"t\":\"profile.status\",\"id\":1.}", "{\"t\":\"profile.status\",\"id\":+1}",
                       "{\"t\":\"profile.status\",\"id\":.5}", "{\"t\":\"profile.status\",\"id\":NaN}", "{'t':'x'}", "{\"t\":\"profile.status",
                       "{\"t\":\"a\tb\"}", "{\"t\":\"x\\q\"}", "{\"t\":\"x\\u12\"}", "{\"t\":tru}", "{\"t\":\"x\",\"a\":}", "{", "}", "   ",
                       "{\"t\":\"x\",\"a\":[1]}", "{\"t\":\"x\",\"a\":{}}", "{\"t\":\"x\",\"a\":-}", "{\"t\":\"x\",\"a\":1e}", "{\"t\":\"x\"}{\"t\":\"y\"}"};
  for (const char* b : bad) {
    f = ask(&d, b);
    if (!isErr(f, "BAD_FRAME")) { printf("not BAD_FRAME: %s\n", b); }
    CHECK(isErr(f, "BAD_FRAME"));
    CHECK(f.empty() || f[0].get("id") == nullptr);
  }
  linkp::onLine(&d.sess, d.host, "", 0);                                                   // an empty WebSocket message
  CHECK(isErr(d.take(), "BAD_FRAME"));
  // the same lines before a protocol-2 hello are ignored
  Dev e;
  for (const char* b : bad) { f = ask(&e, b); CHECK(f.empty()); }
  linkp::onLine(&e.sess, e.host, "", 0);
  CHECK(e.take().empty());
  // ids
  f = ask(&d, "{\"t\":\"profile.status\",\"id\":-0}");
  CHECK(f.size() == 1 && f[0].get("ok") && flag(f[0], "ok") && f[0].get("id") && mem(f[0], "id") == "0");
  f = ask(&d, "{\"t\":\"profile.status\",\"id\":99999999999999999999}");
  CHECK(isErr(f, "BAD_ARGS"));
  f = ask(&d, "{\"t\":\"profile.status\",\"id\":1e2}");
  CHECK(isErr(f, "BAD_ARGS"));
  // many members: the frame is still read
  std::string many = "{\"t\":\"profile.status\",\"id\":7";
  for (int i = 0; i < 40; ++i) many += ",\"m" + std::to_string(i) + "\":" + std::to_string(i);
  f = ask(&d, many + "}");
  CHECK(f.size() == 1 && f[0].get("applied") && mem(f[0], "id") == "7");
  // non-ASCII text in a member is fine
  f = ask(&d, "{\"t\":\"profile.status\",\"id\":8,\"note\":\"caf\xc3\xa9\"}");
  CHECK(f.size() == 1 && f[0].get("applied"));
}

static void testRouting() {
  Dev d;
  const char* legacy[] = {"hello", "list", "scan", "provision", "forgetWifi", "rpm", "start", "stop", "invert", "selBuiltin",
                          "selNamed", "loadDsl", "sweep", "comp", "capStart", "capStop", "save"};
  std::string pad(40, 'Q');                                  // after the frame: not part of it, and not NUL
  for (const char* v : legacy) {
    const std::string line = std::string("{\"t\":\"") + v + "\",\"id\":3,\"v\":1}";
    std::string buf = line + pad;
    d.legacy_lines.clear();
    linkp::onLine(&d.sess, d.host, buf.data(), line.size());
    CHECK(buf == line + pad);                                // the caller's buffer is not written
    CHECK(d.legacy_lines.size() == 1 && d.legacy_lines[0] == line);   // the whole frame, terminated
    d.take();
  }
  // legacy verbs are routed the same after a protocol-2 hello, and escapes are passed on untouched
  hello(&d);
  d.legacy_lines.clear();
  const std::string esc = "{\"t\":\"r\\u0070m\",\"v\":5,\"id\":2}";
  linkp::onLine(&d.sess, d.host, esc.data(), esc.size());
  CHECK(d.legacy_lines.size() == 1 && d.legacy_lines[0] == esc);
  d.take();
  // a protocol-2 verb before the hello is ignored, and so is every other unknown verb
  Dev e;
  const char* v2[] = {"profile.put", "profile.get", "profile.list", "profile.delete", "profile.apply", "profile.status", "profile.compile", "phase.set"};
  for (const char* v : v2) CHECK(ask(&e, std::string("{\"t\":\"") + v + "\",\"id\":9}").empty());
  CHECK(ask(&e, "{\"t\":\"nonsense\",\"id\":9}").empty());
  CHECK_EQ(e.calls, 0);
  CHECK(e.legacy_lines.empty());
  // after it: the same verb without an id is BAD_ARGS, an unknown verb with an id is UNKNOWN_VERB, without an id nothing
  hello(&e);
  for (const char* v : v2) CHECK(isErr(ask(&e, std::string("{\"t\":\"") + v + "\"}"), "BAD_ARGS"));
  CHECK(isErr(ask(&e, "{\"t\":\"nonsense\",\"id\":9}"), "UNKNOWN_VERB"));
  CHECK(ask(&e, "{\"t\":\"nonsense\"}").empty());
  CHECK(ask(&e, "{\"t\":\"hello\",\"proto\":1,\"id\":4}").size() == 4);            // protocol-1 hello after protocol-2: the old sequence, and the session stays protocol 2
  CHECK(isErr(ask(&e, "{\"t\":\"nonsense\",\"id\":9}"), "UNKNOWN_VERB"));
  // a protocol-1 device answers a protocol-2 hello with the protocol-1 sequence and ignores the verbs
  Opts o1; o1.proto1 = true;
  Dev p1(o1);
  auto f = ask(&p1, "{\"t\":\"hello\",\"proto\":2,\"id\":3}");
  CHECK(f.size() == 4 && f[0].str("t") == "link" && f[3].str("t") == "catEnd");
  CHECK(ask(&p1, "{\"t\":\"profile.status\",\"id\":4}").empty());
  // an over-long frame is BAD_FRAME on any session, before or after hello
  const std::string big = "{\"t\":\"profile.status\",\"id\":3,\"pad\":\"" + std::string(linkp::kMaxLine, 'x') + "\"}";
  Dev g;
  linkp::onLine(&g.sess, g.host, big.data(), big.size());
  f = g.take();
  CHECK(isErr(f, "BAD_FRAME"));
  linkp::onOverflow(&g.sess, g.host);
  CHECK(isErr(g.take(), "BAD_FRAME"));
}

static void testCapsFrame() {
  {   // a board: table player, no writes while running, WiFi, TCP only
    Opts o;
    o.slots = 360; o.write_running = false; o.wifi = true; o.ws = false;
    o.board = "jc4827w543"; o.ui = app::UiClass::Compact; o.events_max = 16384; o.ev_cap = 16384;
    o.records = 1000; o.max_bytes = 262144;
    Dev d(o);
    auto f = ask(&d, "{\"t\":\"hello\",\"proto\":2,\"id\":5}");
    CHECK(f.size() == 3);
    const J& c = f[0];
    CHECK(c.str("board") == "jc4827w543" && c.str("player") == "table" && c.str("ui_class") == "compact");
    const J* tr = c.get("transports");
    CHECK(tr && tr->a.size() == 1 && tr->a[0].s == "tcp");
    const J* lim = c.get("limits");
    CHECK(lim && lim->get("player_slots_360") && lim->get("player_slots_360")->s == "360");
    CHECK(lim && lim->get("events_max") && lim->get("events_max")->s == "16384");
    const J* ft = c.get("features");
    CHECK(ft && ft->get("store_write_running") && !flag(*ft, "store_write_running") && ft->get("wifi") && flag(*ft, "wifi"));
    CHECK(c.get("max_line") && mem(c, "max_line") == "2048");
  }
  {   // a text with a quote and a backslash is escaped
    Opts o;
    o.fw = "a\"b\\c";
    Dev d(o);
    auto f = ask(&d, "{\"t\":\"hello\",\"proto\":2,\"id\":5}");
    CHECK(f.size() == 3 && f[0].str("fw") == "a\"b\\c");
  }
  {   // features off: the verbs are not listed and answer UNSUPPORTED (C-FW2)
    Opts o;
    o.play = false;
    Dev d(o);
    auto f = ask(&d, "{\"t\":\"hello\",\"proto\":2,\"id\":5}");
    CHECK(f.size() == 3);
    std::string verbs;
    const J* vb = f[0].get("verbs");
    if (vb) for (const auto& v : vb->a) verbs += v.s + " ";
    CHECK(verbs.find("profile.apply") == std::string::npos && verbs.find("phase.set") == std::string::npos);
    CHECK(verbs.find("profile.put") != std::string::npos && verbs.find("profile.status") != std::string::npos && verbs.find("profile.compile") != std::string::npos);
    CHECK(isErr(ask(&d, "{\"t\":\"profile.apply\",\"key\":\"a\",\"id\":6}"), "UNSUPPORTED"));
    CHECK(isErr(ask(&d, "{\"t\":\"phase.set\",\"ch\":0,\"units\":1,\"id\":7}"), "UNSUPPORTED"));
    CHECK_EQ(d.calls, 0);
    Opts o2;
    o2.store = false;
    Dev e(o2);
    hello(&e);
    for (const char* v : {"profile.put", "profile.get", "profile.delete"})
      CHECK(isErr(ask(&e, std::string("{\"t\":\"") + v + "\",\"key\":\"a\",\"rec\":\"AA==\",\"id\":6}"), "UNSUPPORTED"));
    CHECK_EQ(e.calls, 0);
  }
  {   // the caps frame fits one output buffer with the longest strings
    Opts o;
    o.fw = "0123456789012345678901234567890123456789";
    Dev d(o);
    hello(&d);
    CHECK(!d.bad_emit);
  }
}

static std::vector<uint8_t> mkrec(const char* key, uint16_t teeth, bool cam = false) {
  sig::Profile p;
  memset(&p, 0, sizeof p);
  strncpy(p.key, key, 63);
  strncpy(p.name, key, 63);
  p.ch[0].enabled = true;
  p.ch[0].mode = sig::Mode::Symmetric;
  p.ch[0].teeth = teeth;
  p.ch[0].duty_num = 1;
  p.ch[0].duty_den = 2;
  if (cam) { p.ch[1] = p.ch[0]; p.ch[1].teeth = 2; }
  return rectest::encode(p);
}

static std::string b64(const std::vector<uint8_t>& v) {
  std::vector<char> o(linkp::b64EncodedLen(v.size()) + 1);
  const size_t n = linkp::b64Encode(v.data(), v.size(), o.data(), o.size());
  return std::string(o.data(), n);
}

static void testErrorMapping() {
  struct Row { ProfErr e; const char* code; const char* text; };
  const Row rows[] = {{ProfErr::BadRecord, "BAD_RECORD", "bad record"}, {ProfErr::TooLarge, "TOO_LARGE", "too large"},
                      {ProfErr::BadKey, "BAD_KEY", "bad key"}, {ProfErr::NotFound, "NOT_FOUND", "not found"},
                      {ProfErr::StoreFull, "STORE_FULL", "store full"}, {ProfErr::StoreIo, "STORE_IO", "store io"},
                      {ProfErr::StoreDamaged, "STORE_DAMAGED", "store damaged"}, {ProfErr::Compile, "COMPILE", "compile"},
                      {ProfErr::PeriodTooShort, "PERIOD_TOO_SHORT", "period too short"}, {ProfErr::NoProfile, "NO_PROFILE", "no profile"},
                      {ProfErr::BadArgs, "BAD_ARGS", "bad args"}, {ProfErr::Unsupported, "UNSUPPORTED", "unsupported"},
                      {ProfErr::TooManyEvents, "TOO_MANY_EVENTS", "too many events"}, {ProfErr::Busy, "BUSY", "stop the output to save"},
                      {ProfErr::PlayerLimit, "PLAYER_LIMIT", "player limit"}};
  const std::string r = b64(mkrec("alpha", 6));
  const std::vector<std::string> reqs = {"{\"t\":\"profile.put\",\"rec\":\"" + r + "\",\"id\":9}", "{\"t\":\"profile.get\",\"key\":\"alpha\",\"id\":9}",
                                         "{\"t\":\"profile.delete\",\"key\":\"alpha\",\"id\":9}", "{\"t\":\"profile.apply\",\"key\":\"alpha\",\"id\":9}",
                                         "{\"t\":\"phase.set\",\"ch\":0,\"units\":5,\"id\":9}"};
  for (const Row& row : rows) {
    for (const std::string& q : reqs) {
      Dev d;
      hello(&d);
      d.call_override = [&](const app::Command&, app::CallResult*) -> bool { return true; };
      d.call_override = [&](const app::Command& c, app::CallResult*) -> bool {
        memset(c.u.prof->out_key, 0, 64);
        c.u.prof->err = row.e;
        c.u.prof->sig_status = row.e == ProfErr::Compile || row.e == ProfErr::BadRecord ? uint8_t(sig::Status::BadTeeth) : uint8_t(0);
        return true;
      };
      auto f = ask(&d, q);
      CHECK(isErr(f, row.code));
      if (f.size() == 1) {
        CHECK(f[0].str("err") == row.text);
        CHECK(f[0].get("id") && mem(f[0], "id") == "9");
        if (row.e == ProfErr::Compile || row.e == ProfErr::BadRecord) CHECK(f[0].str("status") == "BadTeeth");
        else CHECK(f[0].get("status") == nullptr);
      }
    }
  }
  // the call itself fails
  Dev d;
  hello(&d);
  d.call_override = [&](const app::Command&, app::CallResult*) -> bool { return false; };
  CHECK(isErr(ask(&d, reqs[0]), "QUEUE_FULL"));
  d.call_override = [&](const app::Command&, app::CallResult* res) -> bool { res->status = app::CallStatus::Unsupported; return true; };
  CHECK(isErr(ask(&d, reqs[0]), "UNSUPPORTED"));
  d.call_override = [&](const app::Command&, app::CallResult* res) -> bool { res->status = app::CallStatus::Undelivered; return true; };
  CHECK(isErr(ask(&d, reqs[1]), "QUEUE_FULL"));
  d.call_override = [&](const app::Command&, app::CallResult* res) -> bool { res->status = app::CallStatus::NoMemory; return true; };
  CHECK(isErr(ask(&d, reqs[1]), "QUEUE_FULL"));
}

static std::vector<sig::EdgeEvent> compileRec(const std::vector<uint8_t>& r, uint16_t* deg) {
  static sig::Profile p;
  CHECK(sig::decodeProfile(r.data(), r.size(), &p) == sig::Status::Ok);
  std::vector<sig::EdgeEvent> ev(4000);
  sig::CompileInfo info;
  info.count = 0;
  info.cycle_deg = 0;
  CHECK(sig::compileProfile(p, sig::CompileOptions(), ev.data(), ev.size(), &info) == sig::Status::Ok);
  ev.resize(info.count);
  *deg = info.cycle_deg;
  return ev;
}

static void testCompile() {
  Dev d;
  hello(&d);
  const auto r = mkrec("alpha", 100);                                     // 200 events
  uint16_t deg = 0;
  const auto want = compileRec(r, &deg);
  CHECK_EQ(want.size(), 200);
  uint32_t crc = 0;
  for (const auto& e : want) { const uint8_t b[4] = {uint8_t(e.angle), uint8_t(e.angle >> 8), e.state, 0}; crc = sig::crc32(b, 4, crc); }
  // pages over a record in the request
  std::vector<uint8_t> got;
  int from = 0, pages = 0;
  for (;;) {
    auto f = ask(&d, "{\"t\":\"profile.compile\",\"rec\":\"" + b64(r) + "\",\"from\":" + std::to_string(from) + ",\"max\":64,\"id\":3}");
    CHECK(f.size() == 1 && f[0].get("ok") && flag(f[0], "ok"));
    if (f.size() != 1) break;
    CHECK(mem(f[0], "total") == "200");
    CHECK(f[0].get("ecrc") && strtoul(mem(f[0], "ecrc").c_str(), nullptr, 10) == crc);
    CHECK(mem(f[0], "cycle_deg") == "360");
    std::vector<uint8_t> chunk(4096);
    size_t n = 0;
    CHECK(linkp::b64Decode(f[0].str("ev").data(), f[0].str("ev").size(), chunk.data(), chunk.size(), &n));
    CHECK_EQ(n, 4 * strtol(mem(f[0], "n").c_str(), nullptr, 10));
    got.insert(got.end(), chunk.begin(), chunk.begin() + n);
    ++pages;
    const long nx = strtol(mem(f[0], "next").c_str(), nullptr, 10);
    if (nx < 0) break;
    CHECK_EQ(nx, from + 64 > 200 ? 200 : from + 64);
    from = int(nx);
  }
  CHECK_EQ(pages, 4);                                                    // 64 + 64 + 64 + 8
  CHECK_EQ(got.size(), 800);
  for (size_t i = 0; i < want.size() && 4 * i + 3 < got.size(); ++i) {
    CHECK(got[4 * i] == (want[i].angle & 0xFF) && got[4 * i + 1] == (want[i].angle >> 8) && got[4 * i + 2] == want[i].state && got[4 * i + 3] == 0);
  }
  // the page size is clamped to compile_page, and a start past the end is an empty page
  auto f = ask(&d, "{\"t\":\"profile.compile\",\"rec\":\"" + b64(r) + "\",\"max\":100000,\"id\":3}");
  CHECK(f.size() == 1 && mem(f[0], "n") == "200" && mem(f[0], "next") == "-1");
  f = ask(&d, "{\"t\":\"profile.compile\",\"rec\":\"" + b64(r) + "\",\"from\":200,\"id\":3}");
  CHECK(f.size() == 1 && mem(f[0], "n") == "0" && mem(f[0], "next") == "-1" && f[0].str("ev").empty());
  const auto big = mkrec("big", 400);                                      // 800 events: the default page is 256
  f = ask(&d, "{\"t\":\"profile.compile\",\"rec\":\"" + b64(big) + "\",\"id\":3}");
  CHECK(f.size() == 1 && mem(f[0], "n") == "256" && mem(f[0], "next") == "256" && mem(f[0], "total") == "800");
  // by key; the stored record is fetched through the call
  CHECK(ask(&d, "{\"t\":\"profile.put\",\"rec\":\"" + b64(r) + "\",\"id\":4}").size() == 1);
  f = ask(&d, "{\"t\":\"profile.compile\",\"key\":\"alpha\",\"id\":5}");
  CHECK(f.size() == 1 && mem(f[0], "total") == "200");
  CHECK(isErr(ask(&d, "{\"t\":\"profile.compile\",\"key\":\"nothing\",\"id\":5}"), "NOT_FOUND"));
  CHECK(isErr(ask(&d, "{\"t\":\"profile.compile\",\"key\":\"bad key\",\"id\":5}"), "BAD_KEY"));
  CHECK(isErr(ask(&d, "{\"t\":\"profile.compile\",\"id\":5}"), "BAD_ARGS"));
  CHECK(isErr(ask(&d, "{\"t\":\"profile.compile\",\"key\":\"alpha\",\"rec\":\"" + b64(r) + "\",\"id\":5}"), "BAD_ARGS"));
  CHECK(isErr(ask(&d, "{\"t\":\"profile.compile\",\"key\":\"alpha\",\"from\":-1,\"id\":5}"), "BAD_ARGS"));
  CHECK(isErr(ask(&d, "{\"t\":\"profile.compile\",\"key\":\"alpha\",\"max\":0,\"id\":5}"), "BAD_ARGS"));
  CHECK(isErr(ask(&d, "{\"t\":\"profile.compile\",\"key\":\"alpha\",\"from\":\"1\",\"id\":5}"), "BAD_ARGS"));
  CHECK(isErr(ask(&d, "{\"t\":\"profile.compile\",\"rec\":\"@@@@\",\"id\":5}"), "BAD_BASE64"));
  auto bad = r;
  bad.back() ^= 1;
  f = ask(&d, "{\"t\":\"profile.compile\",\"rec\":\"" + b64(bad) + "\",\"id\":5}");
  CHECK(isErr(f, "BAD_RECORD") && f[0].str("status") == "RecBadCrc");
  CHECK(isErr(ask(&d, "{\"t\":\"profile.compile\",\"rec\":\"" + b64(std::vector<uint8_t>(1248, 0)) + "\",\"id\":5}"), "TOO_LARGE"));
  // a compile does not touch what plays
  CHECK(flag(first(ask(&d, "{\"t\":\"profile.status\",\"id\":6}")), "applied") == false);
  {   // too many events for this device
    Opts o;
    o.events_max = 150;
    Dev e(o);
    hello(&e);
    CHECK(isErr(ask(&e, "{\"t\":\"profile.compile\",\"rec\":\"" + b64(r) + "\",\"id\":3}"), "TOO_MANY_EVENTS"));
    CHECK(isErr(ask(&e, "{\"t\":\"profile.apply\",\"rec\":\"" + b64(r) + "\",\"id\":3}"), "TOO_MANY_EVENTS"));
    Opts o2;
    o2.events_max = 200;
    Dev e2(o2);
    hello(&e2);
    CHECK(mem(first(ask(&e2, "{\"t\":\"profile.compile\",\"rec\":\"" + b64(r) + "\",\"id\":3}")), "total") == "200");
  }
  {   // the board's table player: two edges closer than one slot
    Opts o;
    o.slots = 360;
    Dev e(o);
    hello(&e);
    CHECK(isErr(ask(&e, "{\"t\":\"profile.compile\",\"rec\":\"" + b64(big) + "\",\"id\":3}"), "PLAYER_LIMIT"));
    CHECK(mem(first(ask(&e, "{\"t\":\"profile.compile\",\"rec\":\"" + b64(mkrec("ok", 6)) + "\",\"id\":3}")), "total") == "12");
    auto a = ask(&e, "{\"t\":\"profile.apply\",\"rec\":\"" + b64(mkrec("ok", 6)) + "\",\"id\":3}");
    CHECK(a.size() == 1 && a[0].str("player") == "table" && mem(a[0], "slots") == "360" && mem(a[0], "q_units") == "182");
  }
}

static void testPutAndStatusFrames() {
  Dev d;
  hello(&d);
  const auto r = mkrec("alpha", 6, true);
  auto f = ask(&d, "{\"t\":\"profile.put\",\"rec\":\"" + b64(r) + "\",\"id\":2}");
  CHECK(f.size() == 1 && f[0].str("key") == "alpha" && mem(f[0], "len") == std::to_string(r.size()) && mem(f[0], "gen") == "1");
  f = ask(&d, "{\"t\":\"profile.apply\",\"key\":\"alpha\",\"id\":3}");
  CHECK(f.size() == 1 && flag(f[0], "ok") && mem(f[0], "cycle_deg") == "720" && f[0].str("player") == "events"
        && mem(f[0], "slots") == "0" && mem(f[0], "q_units") == "1");
  const std::string ecrc = mem(f[0], "ecrc");
  f = ask(&d, "{\"t\":\"phase.set\",\"ch\":0,\"units\":4096,\"id\":4}");
  CHECK(f.size() == 1 && mem(f[0], "units") == "4096" && mem(f[0], "p0") == "4096" && mem(f[0], "ecrc") != ecrc);
  f = ask(&d, "{\"t\":\"profile.status\",\"id\":5}");
  CHECK(f.size() == 1 && mem(f[0], "p0") == "4096" && flag(f[0], "scratch") == false && f[0].str("key") == "alpha");
  CHECK(isErr(ask(&d, "{\"t\":\"phase.set\",\"ch\":3,\"units\":1,\"id\":5}"), "BAD_ARGS"));
  CHECK(isErr(ask(&d, "{\"t\":\"phase.set\",\"ch\":0,\"units\":65536,\"id\":5}"), "BAD_ARGS"));
  CHECK(isErr(ask(&d, "{\"t\":\"phase.set\",\"ch\":0,\"units\":-1,\"id\":5}"), "BAD_ARGS"));
  CHECK(isErr(ask(&d, "{\"t\":\"phase.set\",\"ch\":0,\"id\":5}"), "BAD_ARGS"));
  CHECK(isErr(ask(&d, "{\"t\":\"phase.set\",\"ch\":\"0\",\"units\":1,\"id\":5}"), "BAD_ARGS"));
  // paging of the list
  for (int i = 0; i < 40; ++i) {
    char k[16];
    snprintf(k, sizeof k, "k%03d", i);
    CHECK(ask(&d, "{\"t\":\"profile.put\",\"rec\":\"" + b64(mkrec(k, 4)) + "\",\"id\":6}").size() == 1);
  }
  d.emitted.clear();
  d.send("{\"t\":\"profile.list\",\"from\":30,\"max\":5,\"id\":7}", false);
  auto rows = d.take();
  CHECK_EQ(rows.size(), 6);
  CHECK(rows.size() == 6 && rows[0].str("t") == "prof" && mem(rows[0], "i") == "30" && mem(rows[4], "i") == "34");
  CHECK(rows.size() == 6 && mem(rows[5], "n") == "5" && mem(rows[5], "total") == "41" && mem(rows[5], "next") == "35");
  d.send("{\"t\":\"profile.list\",\"id\":7}", false);
  rows = d.take();
  CHECK_EQ(rows.size(), 33);                                             // a default page of 32, then the ack
  d.send("{\"t\":\"profile.list\",\"max\":1000,\"id\":7}", false);
  CHECK_EQ(d.take().size(), 33);
  d.send("{\"t\":\"profile.list\",\"from\":100,\"id\":7}", false);
  rows = d.take();
  CHECK(rows.size() == 1 && mem(rows[0], "n") == "0" && mem(rows[0], "next") == "-1" && mem(rows[0], "total") == "41");
  CHECK(isErr(ask(&d, "{\"t\":\"profile.list\",\"from\":-1,\"id\":7}"), "BAD_ARGS"));
  CHECK(isErr(ask(&d, "{\"t\":\"profile.list\",\"max\":0,\"id\":7}"), "BAD_ARGS"));
  CHECK(isErr(ask(&d, "{\"t\":\"profile.list\",\"max\":2.5,\"id\":7}"), "BAD_ARGS"));
}

// R-L1 (ruling on L3-d): the device never sends invalid UTF-8; a browser closes the link on such a frame.
static void testNeverSendsInvalidUtf8() {
  CHECK(strictUtf8("plain") && strictUtf8("\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80"));   // the checker itself
  CHECK(!strictUtf8("\xFF") && !strictUtf8("a\xC3") && !strictUtf8("\xE2\x82") && !strictUtf8("\xC0\x80") &&
        !strictUtf8("\xED\xA0\x80") && !strictUtf8("\xF4\x90\x80\x80") && !strictUtf8("\x80"));
  // 1. A stored record cannot carry such a name: decodeProfile (and so put) refuses it, with a valid CRC.
  {
    Dev d;
    hello(&d);
    auto r = mkrec("alpha", 6);
    CHECK_EQ(r[3], 5);                                      // key length; the name (also 5 bytes) follows the key
    r[6 + 5] = 0xFF;                                        // first byte of the name
    const uint32_t crc = sig::crc32(r.data(), r.size() - 4);
    for (int k = 0; k < 4; ++k) r[r.size() - 4 + k] = uint8_t(crc >> (8 * k));
    sig::Profile probe;
    CHECK(sig::decodeProfile(r.data(), r.size(), &probe) == sig::Status::BadText);
    auto f = ask(&d, "{\"t\":\"profile.put\",\"rec\":\"" + b64(r) + "\",\"id\":2}");
    CHECK(f.size() == 1 && !flag(f[0], "ok"));
    CHECK_EQ(rec::stats(&d.store->ps).records, 0);
    CHECK(ask(&d, "{\"t\":\"profile.put\",\"rec\":\"" + b64(mkrec("beta", 6)) + "\",\"id\":3}").size() == 1);
    d.send("{\"t\":\"profile.list\",\"id\":4}", false);
    for (const auto& e : d.emitted) CHECK(strictUtf8(e));   // raw frames
    CHECK_EQ(d.take().size(), 2);
  }
  // 2. A host that hands over bad bytes (a damaged store, another host) still produces valid frames: every
  //    invalid byte becomes U+FFFD, valid multi-byte text is untouched.
  {
    Dev d;
    hello(&d);
    CHECK(ask(&d, "{\"t\":\"profile.put\",\"rec\":\"" + b64(mkrec("beta", 6)) + "\",\"id\":3}").size() == 1);
    static const char* names[] = {"a\xFF" "b", "tail\xE2\x82", "\xC0\x80x", "\xED\xA0\x80", "\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80",
                                  "\x80\x80", "q\xF4\x90\x80\x80"};
    static const char* want[] = {"a\\ufffdb", "tail\\ufffd\\ufffd", "\\ufffd\\ufffdx", "\\ufffd\\ufffd\\ufffd",
                                 "\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80", "\\ufffd\\ufffd", "q\\ufffd\\ufffd\\ufffd\\ufffd"};
    static int which = 0;
    d.host.name = [](void*, const char*, char out[64]) { memset(out, 0, 64); strcpy(out, names[which]); return true; };
    for (which = 0; which < 7; ++which) {
      d.send("{\"t\":\"profile.list\",\"id\":4}", false);
      CHECK(d.emitted.size() == 2);
      for (const auto& e : d.emitted) CHECK(strictUtf8(e));
      const std::string row = d.emitted.empty() ? std::string() : d.emitted[0];
      CHECK(row.find(std::string("\"name\":\"") + want[which] + "\"") != std::string::npos);
      d.emitted.clear();
    }
    // a name cut in the middle of a sequence at byte 63 (the host's 63-byte limit)
    d.host.name = [](void*, const char*, char out[64]) { memset(out, 'x', 62); out[62] = char(0xE2); out[63] = 0; return true; };
    d.send("{\"t\":\"profile.list\",\"id\":4}", false);
    CHECK(d.emitted.size() == 2);
    for (const auto& e : d.emitted) CHECK(strictUtf8(e));
    CHECK(d.emitted[0].find("x\\ufffd\"") != std::string::npos);
    d.emitted.clear();
  }
}

// R-L3 (ruling on L3-g): the member limit of a client frame is part of the contract.
static void testMemberLimitIsTheContract() {
  bool ok = false;
  const J proto = parse(readFile("contracts/protocol.json"), &ok);
  CHECK(ok);
  const J* fr = proto.get("framing");
  CHECK(fr != nullptr);
  const J* mm = fr ? fr->get("max_members") : nullptr;
  CHECK(mm != nullptr && mm->isInt());
  const long long max = mm ? strtoll(mm->s.c_str(), nullptr, 10) : -1;
  CHECK_EQ(max, 16);
  CHECK_EQ(max, (long long)linkp::kMembers);                                // the code and the contract agree
  Dev d;
  hello(&d);
  // a frame of exactly `max` members: the last one is read
  std::string a = "{\"t\":\"profile.status\"";
  for (long long i = 0; i < max - 2; ++i) a += ",\"m" + std::to_string(i) + "\":1";
  auto f = ask(&d, a + ",\"id\":5}");
  CHECK(f.size() == 1 && mem(f[0], "id") == "5");
  // one more member before it: `id` is the member max + 1 and is not read
  f = ask(&d, a + ",\"x\":1,\"id\":5}");
  CHECK(f.size() == 1 && mem(f[0], "id") == "<none>");
  // the members beyond the limit are still checked: a nested value is BAD_FRAME
  CHECK(isErr(ask(&d, a + ",\"x\":1,\"y\":[1]}"), "BAD_FRAME"));
}

int main() {
  testLineAssembler();
  testFrameParsing();
  testRouting();
  testCapsFrame();
  testErrorMapping();
  testCompile();
  testPutAndStatusFrames();
  testFixtures();
  testNeverSendsInvalidUtf8();
  testMemberLimitIsTheContract();
  return sigtest::finish("test_link_session");
}
