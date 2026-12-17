// core/app_core/Dispatch.cpp - the one dispatcher (cycle 15, plan 15 s4 D1/D5/D6, s6.4).
// A statement-for-statement port of lib/ui_lvgl/serial_cli.cpp (text verbs, legacy opcodes,
// pump) and lib/wifi_link/cmd_dispatch.cpp (NDJSON control frames) at 1659031. Every Serial,
// millis, delay, queue, heap, pattern-library and storage call goes through app::Host or
// app::SerialIo. Reply lines are composed and written with one Host::emit (plan 15 D17).
#include "app_core/Dispatch.h"

#include <string.h>

#include "app_core/Json.h"
#include "app_core/Text.h"

namespace app {

namespace {

constexpr size_t kReplyBuf = 274;      // 20-byte prefix + 250-byte argument + line end
constexpr size_t kDslMax = 2048;       // cap of a DSL source decoded from a JSON frame
constexpr uint32_t kPayloadWaitMs = 2000;

// ---- output ---------------------------------------------------------------------------------

void emitStr(const Host& h, const char* s) { h.emit(h.ctx, s, strlen(s)); }

// prefix + arg + tail, one emit. arg may be nullptr.
void emitCat(const Host& h, const char* prefix, const char* arg, const char* tail) {
  char buf[kReplyBuf];
  Writer w;
  wInit(&w, buf, sizeof buf);
  wStr(&w, prefix);
  if (arg) wStr(&w, arg);
  wStr(&w, tail);
  h.emit(h.ctx, buf, w.len);
}

void emitU32Line(const Host& h, uint32_t v) {
  char buf[16];
  Writer w;
  wInit(&w, buf, sizeof buf);
  wU32(&w, v);
  wStr(&w, "\r\n");
  h.emit(h.ctx, buf, w.len);
}

void emitI32Line(const Host& h, int32_t v) {
  char buf[16];
  Writer w;
  wInit(&w, buf, sizeof buf);
  wI32(&w, v);
  wStr(&w, "\r\n");
  h.emit(h.ctx, buf, w.len);
}

void emitOk(const Host& h) { h.emit(h.ctx, "OK\r\n", 4); }
void emitErr(const Host& h, const char* line) { emitCat(h, line, nullptr, "\r\n"); }

// ---- commands -------------------------------------------------------------------------------

Command makeCmd(CmdType t) {
  Command c;
  memset(&c, 0, sizeof c);
  c.type = t;
  return c;
}

bool submitVal(const Host& h, CmdType t, int32_t v, bool count_drop) {
  Command c = makeCmd(t);
  c.u.val = v;
  return h.submit(h.ctx, c, count_drop);
}

bool submitSweep(const Host& h, uint16_t lo, uint16_t hi, uint8_t mode, uint32_t iv,
                 bool count_drop) {
  Command c = makeCmd(CmdType::SetSweep);
  c.u.sweep.low_rpm = lo;
  c.u.sweep.high_rpm = hi;
  c.u.sweep.mode = mode;
  c.u.sweep.interval_us = iv;
  return h.submit(h.ctx, c, count_drop);
}

bool submitText(const Host& h, CmdType t, const char* text, bool count_drop) {
  Command c = makeCmd(t);
  c.u.text = text;
  return h.submit(h.ctx, c, count_drop);
}

bool submitKey(const Host& h, const char* key, bool count_drop) {
  Command c = makeCmd(CmdType::SelectNamed);
  c.u.key = key;
  return h.submit(h.ctx, c, count_drop);
}

bool submitSave(const Host& h, const char* name, const char* src, bool count_drop) {
  Command c = makeCmd(CmdType::SaveUser);
  c.u.save.name = name;
  c.u.save.src = src;
  return h.submit(h.ctx, c, count_drop);
}

CallStatus callCmd(const Host& h, const Command& c, const char** text_out) {
  CallResult r;
  r.status = CallStatus::Undelivered;
  r.text = nullptr;
  const bool delivered = h.call(h.ctx, c, &r);
  if (text_out) *text_out = r.text;
  return delivered ? r.status : CallStatus::Undelivered;
}

// ---- serial text verbs ----------------------------------------------------------------------

void emitPatternList(const Host& h) {
  const size_t n = h.builtinCount(h.ctx);
  for (size_t i = 0; i < n; ++i) {
    PatternInfo p;
    if (!h.legacyPattern(h.ctx, i, &p)) { emitStr(h, "\r\n"); continue; }
    emitCat(h, "", p.label, "\r\n");
  }
}

const char* stripUser(const char* name) {
  if (strncmp(name, "user/", 5) == 0) name += 5;
  return name;
}

// Copies `s` into a text allocation. nullptr: out of memory.
char* dupText(const Host& h, const char* s) {
  const size_t n = strlen(s);
  char* p = h.textAlloc(h.ctx, n + 1);
  if (p) memcpy(p, s, n + 1);
  return p;
}

void textSelect(const Host& h, const char* args) {
  const char* key = h.resolveKey(h.ctx, args);
  if (!key) { emitCat(h, "ERR unknown key ", args, "\n"); return; }
  if (!submitKey(h, key, false)) emitErr(h, "ERR queue full");
  else emitOk(h);
}

void textCompile(const Host& h, const char* args) {
  char* src = dupText(h, args);
  if (!src) { emitErr(h, "ERR oom"); return; }
  if (!submitText(h, CmdType::LoadDsl, src, false)) {
    h.textFree(h.ctx, src);
    emitErr(h, "ERR queue full");
  } else {
    emitOk(h);
  }
}

void textSave(const Host& h, const char* args) {
  char* heap = dupText(h, stripUser(args));
  if (!heap) { emitErr(h, "ERR oom"); return; }
  if (!submitSave(h, heap, nullptr, false)) {
    h.textFree(h.ctx, heap);
    emitErr(h, "ERR queue full");
  } else {
    emitOk(h);
  }
}

void textLoad(const Host& h, const char* args) {
  const char* name = stripUser(args);
  Command c = makeCmd(CmdType::ReadUserDsl);
  c.u.read.name = name;
  const char* text = nullptr;
  const CallStatus st = callCmd(h, c, &text);
  if (st == CallStatus::NotFound) { emitCat(h, "ERR no such pattern ", name, "\n"); return; }
  if (st == CallStatus::NoMemory) { emitErr(h, "ERR oom"); return; }
  if (st != CallStatus::Ok || text == nullptr) { emitErr(h, "ERR queue full"); return; }
  if (!submitText(h, CmdType::LoadDsl, text, false)) {
    h.textFree(h.ctx, text);
    emitErr(h, "ERR queue full");
  } else {
    emitOk(h);
  }
}

void textDelete(const Host& h, const char* args) {
  Command c = makeCmd(CmdType::DeleteUser);
  c.u.name = stripUser(args);
  const CallStatus st = callCmd(h, c, nullptr);
  if (st == CallStatus::Ok) emitOk(h);
  else if (st == CallStatus::Undelivered) emitErr(h, "ERR queue full");
  else emitErr(h, "ERR not found");
}

void textCapture(const Host& h, const char* args) {
  char sub[8];
  scanWord(args, sub, sizeof sub);
  for (char* q = sub; *q; ++q) *q = toUpper(*q);
  if (strcmp(sub, "START") == 0) {
    submitVal(h, CmdType::CaptureStart, 2, false);
    emitOk(h);
  } else if (strcmp(sub, "STOP") == 0) {
    submitVal(h, CmdType::CaptureStop, 0, false);
    emitOk(h);
  } else {
    emitErr(h, "ERR usage: CAPTURE START|STOP");
  }
}

void textSweep(const Host& h, const char* args) {
  uint32_t v[4];
  const char* p = args;
  for (int i = 0; i < 4; ++i) {
    if (!scanU32(p, &v[i], &p)) {
      emitErr(h, "ERR usage: SWEEP <low> <high> <mode> <interval_us>");
      return;
    }
  }
  submitSweep(h, (uint16_t)v[0], (uint16_t)v[1], (uint8_t)v[2], v[3], false);
  emitOk(h);
}

void textRpm(const Host& h, const char* args) {
  uint32_t r = 0;
  const char* end = nullptr;
  if (!scanU32(args, &r, &end)) { emitErr(h, "ERR usage: RPM <value>"); return; }
  submitVal(h, CmdType::SetRpm, (int32_t)r, false);
  emitOk(h);
}

// START STOP STALLTEST STAT ISRCOST. Returns false when cmd is none of them.
bool textSimple(const Host& h, const char* cmd) {
  CmdType t;
  bool reply_ok;
  if (strcmp(cmd, "START") == 0)          { t = CmdType::Start;        reply_ok = true; }
  else if (strcmp(cmd, "STOP") == 0)      { t = CmdType::Stop;         reply_ok = true; }
  else if (strcmp(cmd, "STALLTEST") == 0) { t = CmdType::DebugStall;   reply_ok = true; }
  else if (strcmp(cmd, "STAT") == 0)      { t = CmdType::Status;       reply_ok = false; }
  else if (strcmp(cmd, "ISRCOST") == 0)   { t = CmdType::DebugIsrCost; reply_ok = false; }
  else return false;
  if (!submitVal(h, t, 0, false)) emitErr(h, "ERR queue full");
  else if (reply_ok) emitOk(h);
  return true;
}

// ---- legacy opcodes -------------------------------------------------------------------------

// Waits until `n` bytes are available; false after 2 s.
bool waitBytes(const SerialIo& io, int n) {
  const uint32_t start = io.nowMs(io.ctx);
  while (io.available(io.ctx) < n) {
    if (io.nowMs(io.ctx) - start > kPayloadWaitMs) return false;
    io.sleepMs(io.ctx, 1);
  }
  return true;
}

void legacyPrintPattern(const Host& h, const SerialSession* s) {
  PatternInfo p;
  if (!h.legacyPattern(h.ctx, (size_t)s->legacy_idx, &p)) {
    emitStr(h, "\r\n");
    emitU32Line(h, 0);
    return;
  }
  for (uint16_t x = 0; x < p.slot_count; ++x) {
    if (x) h.emit(h.ctx, ",", 1);
    char b[8];
    Writer w;
    wInit(&w, b, sizeof b);
    wU32(&w, p.table[x]);
    h.emit(h.ctx, b, w.len);
  }
  emitStr(h, "\r\n");
  emitU32Line(h, p.degrees);
}

void legacySweep(const SerialIo& io, const Host& h) {
  if (!waitBytes(io, 6)) return;
  uint8_t b[6];
  for (int i = 0; i < 6; ++i) b[i] = (uint8_t)io.read(io.ctx);
  const uint16_t lo = (uint16_t)((b[0] << 8) | b[1]);
  const uint16_t hi = (uint16_t)((b[2] << 8) | b[3]);
  const uint16_t iv = (uint16_t)((b[4] << 8) | b[5]);
  submitSweep(h, lo, hi, 1, (uint32_t)iv, false);
}

void legacySelectWheel(SerialSession* s, const SerialIo& io, const Host& h) {
  if (!waitBytes(io, 1)) return;
  const uint8_t wheel = (uint8_t)io.read(io.ctx);
  if (wheel < h.builtinCount(h.ctx)) {
    s->legacy_idx = wheel;
    PatternInfo p;
    if (h.legacyPattern(h.ctx, wheel, &p)) submitKey(h, p.key, false);
  }
}

void legacyNextWheel(SerialSession* s, const Host& h) {
  const size_t count = h.builtinCount(h.ctx);
  if (count == 0) return;
  s->legacy_idx = (int)(((size_t)s->legacy_idx + 1) % count);
  PatternInfo p;
  if (h.legacyPattern(h.ctx, (size_t)s->legacy_idx, &p)) {
    submitKey(h, p.key, false);
    emitCat(h, "", p.label, "\r\n");
  }
}

void legacyOpcode(SerialSession* s, const SerialIo& io, const Host& h, uint8_t op) {
  switch (op) {
    case 'a':
      break;
    case 'L':
      emitPatternList(h);
      break;
    case 'n':
      emitU32Line(h, (uint32_t)h.builtinCount(h.ctx));
      break;
    case 'N':
      emitI32Line(h, s->legacy_idx);
      break;
    case 'p': {
      PatternInfo p;
      emitU32Line(h, h.legacyPattern(h.ctx, (size_t)s->legacy_idx, &p) ? p.slot_count : 0u);
      break;
    }
    case 'P':
      legacyPrintPattern(h, s);
      break;
    case 'R': {
      AppState st;
      h.readState(h.ctx, &st);
      emitU32Line(h, st.base_rpm);
      break;
    }
    case 'r':
      legacySweep(io, h);
      break;
    case 's': {
      Command c = makeCmd(CmdType::SaveSettings);
      callCmd(h, c, nullptr);
      break;
    }
    case 'S':
      legacySelectWheel(s, io, h);
      break;
    case 'X':
      legacyNextWheel(s, h);
      break;
    case 'c':
      if (!waitBytes(io, 21)) return;
      for (int i = 0; i < 21; ++i) (void)io.read(io.ctx);
      break;
    case 'C':
      for (int i = 0; i < 22; ++i) h.emit(h.ctx, "\0", 1);
      break;
    default:
      break;
  }
}

// ---- pump -----------------------------------------------------------------------------------

void resetLine(SerialSession* s) {
  s->line_len = 0;
  s->line[0] = '\0';
  s->in_text_mode = false;
  s->text_mode_decided = false;
  s->json_mode = false;
}

bool equalsNoCase(const char* a, size_t alen, const char* upper_word) {
  if (strlen(upper_word) != alen) return false;
  for (size_t i = 0; i < alen; ++i) {
    if (toUpper(a[i]) != upper_word[i]) return false;
  }
  return true;
}

bool isKnownTextWord(const char* line, size_t len) {
  return equalsNoCase(line, len, "LIST") || equalsNoCase(line, len, "SELECT") ||
         equalsNoCase(line, len, "COMPILE") || equalsNoCase(line, len, "SAVE") ||
         equalsNoCase(line, len, "LOAD") || equalsNoCase(line, len, "DELETE") ||
         equalsNoCase(line, len, "CAPTURE") || equalsNoCase(line, len, "SWEEP") ||
         equalsNoCase(line, len, "COMP") || equalsNoCase(line, len, "START") ||
         equalsNoCase(line, len, "STOP") || equalsNoCase(line, len, "STAT") ||
         equalsNoCase(line, len, "STALLTEST") || equalsNoCase(line, len, "ISRCOST") ||
         equalsNoCase(line, len, "RPM");
}

}  // namespace

void serialBegin(SerialSession* s) {
  s->legacy_idx = 0;
  s->legacy_runs = false;
  s->word_runs = 0;
  resetLine(s);
}

void dispatchText(SerialSession* s, const char* line, const Host& host) {
  (void)s;
  while (*line == ' ' || *line == '\t') ++line;
  if (*line == '\0') return;

  char cmd[16];
  memset(cmd, 0, sizeof cmd);
  size_t i = 0;
  while (line[i] && line[i] != ' ' && i < sizeof(cmd) - 1) {
    cmd[i] = toUpper(line[i]);
    ++i;
  }
  cmd[i] = '\0';
  const char* args = line + i;
  while (*args == ' ' || *args == '\t') ++args;

  if (strcmp(cmd, "LIST") == 0) { emitPatternList(host); return; }
  if (strcmp(cmd, "SELECT") == 0) { textSelect(host, args); return; }
  if (strcmp(cmd, "COMPILE") == 0) { textCompile(host, args); return; }
  if (strcmp(cmd, "SAVE") == 0) { textSave(host, args); return; }
  if (strcmp(cmd, "LOAD") == 0) { textLoad(host, args); return; }
  if (strcmp(cmd, "DELETE") == 0) { textDelete(host, args); return; }
  if (strcmp(cmd, "CAPTURE") == 0) { textCapture(host, args); return; }
  if (strcmp(cmd, "SWEEP") == 0) { textSweep(host, args); return; }
  if (strcmp(cmd, "COMP") == 0) { emitErr(host, "ERR COMP removed"); return; }
  if (textSimple(host, cmd)) return;
  if (strcmp(cmd, "RPM") == 0) { textRpm(host, args); return; }
  emitCat(host, "ERR unknown command ", cmd, "\n");
}

// The buffered run of letters, digits, '_' and '-' that is not a known word. U5 (plan 17 §5.5): with
// legacy_runs false a run of two or more characters is one text line - an unknown word is answered,
// a known verb cut off by a stray byte runs; only a single character is a legacy opcode. With
// legacy_runs true every buffered byte runs as an opcode (cycle 16). Returns the lines handled.
int flushRun(SerialSession* s, const SerialIo& io, const Host& host) {
  int handled = 0;
  if (!s->legacy_runs && s->line_len >= 2) {
    s->line[s->line_len] = '\0';
    dispatchText(s, s->line, host);
    if (s->word_runs < 65535) ++s->word_runs;
    ++handled;
  } else {
    for (size_t i = 0; i < s->line_len; ++i) {
      legacyOpcode(s, io, host, (uint8_t)s->line[i]);
      ++handled;
    }
  }
  resetLine(s);
  return handled;
}

int serialPoll(SerialSession* s, const SerialIo& io, const Host& host) {
  if (!io.ready(io.ctx)) return 0;

  int handled = 0;
  while (io.available(io.ctx) > 0) {
    if (s->json_mode) {
      const int ci = io.read(io.ctx);
      if (ci < 0) break;
      const char c = (char)ci;
      if (c == '\r') continue;
      if (c == '\n') {
        s->line[s->line_len] = '\0';
        if (s->line_len > 0) {
          dispatchJson(s->line, host);
          ++handled;
        }
        resetLine(s);
        continue;
      }
      if (s->line_len < sizeof(s->line) - 1) s->line[s->line_len++] = c;
      else s->line_len = 0;
      continue;
    }

    if (!s->text_mode_decided && s->line_len == 0) {
      const int p = io.peek(io.ctx);
      if (p < 0) break;
      const uint8_t c = (uint8_t)p;
      if (c == '{') {
        (void)io.read(io.ctx);
        s->json_mode = true;
        s->line[s->line_len++] = (char)c;
        continue;
      }
      if (!isAlpha(c)) {
        (void)io.read(io.ctx);
        legacyOpcode(s, io, host, c);
        ++handled;
        continue;
      }
      (void)io.read(io.ctx);
      s->line[s->line_len++] = (char)c;
      continue;
    }

    if (!s->text_mode_decided) {
      const int p = io.peek(io.ctx);
      if (p < 0) break;
      const uint8_t c = (uint8_t)p;
      if (isAlpha(c) || isDigit(c) || c == '_' || c == '-') {
        (void)io.read(io.ctx);
        if (s->line_len < sizeof(s->line) - 1) s->line[s->line_len++] = (char)c;
        continue;
      }
      if (c == ' ' || c == '\t') {
        (void)io.read(io.ctx);
        s->text_mode_decided = true;
        s->in_text_mode = true;
        if (s->line_len < sizeof(s->line) - 1) s->line[s->line_len++] = (char)c;
        continue;
      }
      if (c == '\r' || c == '\n') {
        s->line[s->line_len] = '\0';
        if (isKnownTextWord(s->line, s->line_len)) {
          (void)io.read(io.ctx);
          dispatchText(s, s->line, host);
          ++handled;
          resetLine(s);
        } else {
          // The CR/LF stays in the stream. A run of two or more is a line (U5); otherwise each
          // buffered byte runs as a legacy opcode.
          handled += flushRun(s, io, host);
        }
        continue;
      }
      // Any other byte: the buffered run is flushed, `c` stays in the stream.
      handled += flushRun(s, io, host);
      continue;
    }

    // Text mode: accumulate until LF.
    const int ci = io.read(io.ctx);
    if (ci < 0) break;
    const uint8_t c = (uint8_t)ci;
    if (c == '\r') continue;
    if (c == '\n') {
      s->line[s->line_len] = '\0';
      dispatchText(s, s->line, host);
      ++handled;
      resetLine(s);
      continue;
    }
    if (s->line_len < sizeof(s->line) - 1) s->line[s->line_len++] = (char)c;
  }
  return handled;
}

// ---- NDJSON ---------------------------------------------------------------------------------

namespace {

void ack(const Host& h, int32_t id, bool ok, const char* err) {
  char buf[160];
  Writer w;
  wInit(&w, buf, sizeof buf);
  wStr(&w, "{\"t\":\"ack\"");
  if (id >= 0) { wStr(&w, ",\"id\":"); wI32(&w, id); }
  if (ok) {
    wStr(&w, ",\"ok\":true}\n");
  } else {
    wStr(&w, ",\"ok\":false,\"err\":\"");
    wStr(&w, err ? err : "error");
    wStr(&w, "\"}\n");
  }
  h.emit(h.ctx, buf, w.len);
}

bool jsonVal(const Host& h, CmdType t, int32_t v) { return submitVal(h, t, v, true); }

void jsonSelNamed(const Host& h, const char* json, int32_t id) {
  char key[kKeyBufLen];
  if (!jsonGetStr(json, "key", key, sizeof key, nullptr)) { ack(h, id, false, "bad key"); return; }
  const char* resolved = h.resolveKey(h.ctx, key);
  if (!resolved) { ack(h, id, false, "unknown key"); return; }
  ack(h, id, submitKey(h, resolved, true), "queue full");
}

void jsonLoadDsl(const Host& h, const char* json, int32_t id) {
  size_t n = 0;
  if (!jsonStrLen(json, "src", kDslMax, &n)) { ack(h, id, false, "bad src"); return; }
  char* src = h.textAlloc(h.ctx, n + 1);
  if (!src) { ack(h, id, false, "oom"); return; }
  jsonGetStr(json, "src", src, n + 1, nullptr);
  if (!submitText(h, CmdType::LoadDsl, src, true)) {
    h.textFree(h.ctx, src);
    ack(h, id, false, "queue full");
  } else {
    ack(h, id, true, nullptr);
  }
}

void jsonSweep(const Host& h, const char* json, int32_t id) {
  int32_t lo = 0, hi = 0, mode = 0, iv = 0;
  jsonGetLong(json, "lo", &lo);
  jsonGetLong(json, "hi", &hi);
  jsonGetLong(json, "mode", &mode);
  jsonGetLong(json, "iv", &iv);
  ack(h, id, submitSweep(h, (uint16_t)lo, (uint16_t)hi, (uint8_t)mode, (uint32_t)iv, true),
      "queue full");
}

void jsonSave(const Host& h, const char* json, int32_t id) {
  size_t keyLen = 0;
  if (!jsonStrLen(json, "key", kKeyBufLen, &keyLen) || keyLen == 0) {
    ack(h, id, false, "bad key");
    return;
  }
  size_t srcLen = 0;
  const bool haveSrc = jsonStrLen(json, "src", kDslMax, &srcLen);

  char* keyHeap = h.textAlloc(h.ctx, keyLen + 1);
  if (!keyHeap) { ack(h, id, false, "oom"); return; }
  jsonGetStr(json, "key", keyHeap, keyLen + 1, nullptr);

  char* srcHeap = nullptr;
  if (haveSrc) {
    srcHeap = h.textAlloc(h.ctx, srcLen + 1);
    if (!srcHeap) { h.textFree(h.ctx, keyHeap); ack(h, id, false, "oom"); return; }
    jsonGetStr(json, "src", srcHeap, srcLen + 1, nullptr);
  }
  if (!submitSave(h, keyHeap, srcHeap, true)) {
    h.textFree(h.ctx, keyHeap);
    if (srcHeap) h.textFree(h.ctx, srcHeap);
    ack(h, id, false, "queue full");
  } else {
    ack(h, id, true, nullptr);
  }
}

}  // namespace

void dispatchJson(const char* json_line, const Host& host) {
  const Host& h = host;
  const int32_t id = jsonGetId(json_line);

  if (jsonTypeIs(json_line, "rpm")) {
    int32_t v = 0;
    if (!jsonGetLong(json_line, "v", &v)) { ack(h, id, false, "bad rpm"); return; }
    ack(h, id, jsonVal(h, CmdType::SetRpm, v), "queue full");
    return;
  }
  if (jsonTypeIs(json_line, "start")) { ack(h, id, jsonVal(h, CmdType::Start, 0), "queue full"); return; }
  if (jsonTypeIs(json_line, "stop")) { ack(h, id, jsonVal(h, CmdType::Stop, 0), "queue full"); return; }
  if (jsonTypeIs(json_line, "invert")) {
    int32_t v = 0;
    jsonGetLong(json_line, "v", &v);
    ack(h, id, jsonVal(h, CmdType::SetInvert, v ? 1 : 0), "queue full");
    return;
  }
  if (jsonTypeIs(json_line, "selBuiltin")) {
    int32_t i = -1;
    if (!jsonGetLong(json_line, "i", &i) || i < 0) { ack(h, id, false, "bad index"); return; }
    ack(h, id, jsonVal(h, CmdType::SelectBuiltin, i), "queue full");
    return;
  }
  if (jsonTypeIs(json_line, "selNamed")) { jsonSelNamed(h, json_line, id); return; }
  if (jsonTypeIs(json_line, "loadDsl")) { jsonLoadDsl(h, json_line, id); return; }
  if (jsonTypeIs(json_line, "sweep")) { jsonSweep(h, json_line, id); return; }
  if (jsonTypeIs(json_line, "comp")) { ack(h, id, false, "unsupported"); return; }
  if (jsonTypeIs(json_line, "capStart")) {
    int32_t revs = 0;
    jsonGetLong(json_line, "revs", &revs);
    if (revs < 0) revs = 0;
    ack(h, id, jsonVal(h, CmdType::CaptureStart, revs), "queue full");
    return;
  }
  if (jsonTypeIs(json_line, "capStop")) { ack(h, id, jsonVal(h, CmdType::CaptureStop, 0), "queue full"); return; }
  if (jsonTypeIs(json_line, "save")) { jsonSave(h, json_line, id); return; }
  // Not a control frame: nothing is sent.
}

}  // namespace app
