// test/app_golden.h - the golden request/reply tables of cycle 15 (plan 15 §6.10, §6.4).
// T = text verbs, L = legacy opcodes, Q = detector quirks (F4), J = NDJSON and serial `{` lines,
// F = faults. Every row states its expected bytes independently of the code under test; the rows
// that the frozen 1659031 code can run (old_ok) are also run against it (test_app_dispatch_diff
// and test/ref_golden_check.cpp), which proves the tables, not the port.
//
// Expected text that depends on the built-in pattern table is computed from the real
// lib/patterns/PatternLibrary.cpp (data, not code under test).
#pragma once
#include <stdint.h>
#include <stdio.h>

#include <map>
#include <string>
#include <vector>

#include "PatternLibrary.h"
#include "reference/run_types.h"

namespace golden {

struct Row {
  std::string  name;
  rt::Scenario sc;
  bool         json = false;       // a dispatchJson row: `line` is the frame
  std::string  line;
  std::string  out;
  std::vector<std::string> cmds;
  bool         check_calls = false;
  std::vector<std::string> calls;
  int          emits = -1;         // -1: not checked
  std::string  left;
  int64_t      time = -1;          // -1: not checked
  int          legacy_idx = -1;    // -1: not checked
  int          word_runs = -1;     // -1: not checked (new core only)
  int          drops = 0;
  int          saves = 0;
  bool         check_store = false;
  std::map<std::string, std::string> store_after;
  bool         old_ok = true;      // the frozen code can run this row
};

inline std::string label(size_t i) {
  const PatternRef* p = PatternLibrary::findByLegacyIndex(i);
  if (!p) return "";
  const char* f = PatternLibrary::friendlyName(p->name_key);
  return f ? f : p->name_key;
}
inline std::string keyOf(size_t i) { return PatternLibrary::findByLegacyIndex(i)->name_key; }

inline std::string ack(const char* extra_id, bool ok, const char* err) {
  std::string s = "{\"t\":\"ack\"";
  if (extra_id) s += std::string(",\"id\":") + extra_id;
  if (ok) s += ",\"ok\":true}\n";
  else s += std::string(",\"ok\":false,\"err\":\"") + err + "\"}\n";
  return s;
}

inline std::vector<Row> rows() {
  std::vector<Row> v;
  const std::string CRLF = "\r\n";
  const std::string OK = "OK\r\n";
  const std::string QF = "ERR queue full\r\n";
  const std::string OOM = "ERR oom\r\n";
  const std::string N64 = "64\r\n";
  auto add = [&](const std::string& name, const std::string& in, const std::string& out) -> Row& {
    v.emplace_back();
    Row& r = v.back();
    r.name = name;
    r.sc = rt::bytes(in);
    r.out = out;
    return r;
  };
  auto addj = [&](const std::string& name, const std::string& line, const std::string& out) -> Row& {
    v.emplace_back();
    Row& r = v.back();
    r.name = name;
    r.json = true;
    r.line = line;
    r.out = out;
    return r;
  };
  auto fail1 = [](Row& r) { r.sc.submit_fail = {1}; };
  auto oom1 = [](Row& r) { r.sc.alloc_fail = {1}; };

  std::string all_labels;
  for (size_t i = 0; i < PatternLibrary::builtinCount(); ++i) all_labels += label(i) + CRLF;
  std::string csv;
  {
    const PatternRef* p = PatternLibrary::findByLegacyIndex(0);
    for (uint16_t x = 0; x < p->slot_count; ++x) csv += (x ? "," : "") + std::to_string((int)p->table[x]);
  }
  const std::string p0_out = csv + CRLF + "360" + CRLF;

  // ---------------- T: text verbs (every verb, every reply of plan 15 §6.4) ------------------
  add("T LIST", "LIST\n", all_labels).emits = 64;
  add("T LIST CRLF (the LF stays and is a no-op)", "LIST\r\n", all_labels);
  add("T list lower case", "list\n", all_labels);
  add("T SELECT known", "SELECT sixty_minus_two\n", OK).cmds = {"seln sixty_minus_two"};
  add("T SELECT unknown ends in LF only", "SELECT nope\n", "ERR unknown key nope\n").emits = 1;
  add("T SELECT trailing blanks are part of the key", "SELECT   sixty_minus_two  \n",
      "ERR unknown key sixty_minus_two  \n");
  { Row& r = add("T SELECT queue full", "SELECT sixty_minus_two\n", QF); fail1(r); }
  add("T COMPILE", "COMPILE a b  c\n", OK).cmds = {"load a b  c"};
  { Row& r = add("T COMPILE oom", "COMPILE x\n", OOM); oom1(r); }
  { Row& r = add("T COMPILE queue full frees the text", "COMPILE x\n", QF); fail1(r); }
  add("T SAVE user/ prefix cut", "SAVE user/foo\n", OK).cmds = {"save name=foo src=null"};
  add("T SAVE bare name", "SAVE bar\n", OK).cmds = {"save name=bar src=null"};
  add("T SAVE empty name allowed", "SAVE \n", OK).cmds = {"save name= src=null"};
  { Row& r = add("T SAVE oom", "SAVE foo\n", OOM); oom1(r); }
  { Row& r = add("T SAVE queue full", "SAVE foo\n", QF); fail1(r); }
  {
    Row& r = add("T LOAD found", "LOAD user/foo\n", OK);
    r.sc.store["foo"] = "DSL TEXT";
    r.cmds = {"load DSL TEXT"};
    r.check_calls = true; r.calls = {"readdsl foo"};
    r.old_ok = true;
  }
  add("T LOAD missing", "LOAD nope\n", "ERR no such pattern nope\n");
  { Row& r = add("T LOAD found, oom", "LOAD foo\n", OOM); r.sc.store["foo"] = "x"; oom1(r); }
  { Row& r = add("T LOAD missing and oom: still no such pattern (M33)", "LOAD zz\n",
                 "ERR no such pattern zz\n"); oom1(r); }
  { Row& r = add("T LOAD queue full frees the copy", "LOAD foo\n", QF); r.sc.store["foo"] = "x"; fail1(r); }
  {
    Row& r = add("T DELETE found", "DELETE user/foo\n", OK);
    r.sc.store["foo"] = "x";
    r.check_store = true;
    r.check_calls = true; r.calls = {"delete foo"};
  }
  add("T DELETE missing", "DELETE foo\n", "ERR not found\r\n");
  add("T CAPTURE START", "CAPTURE START\n", OK).cmds = {"capstart 2"};
  add("T CAPTURE stop lower case", "CAPTURE stop\n", OK).cmds = {"capstop"};
  add("T CAPTURE other", "CAPTURE X\n", "ERR usage: CAPTURE START|STOP\r\n");
  add("T CAPTURE alone", "CAPTURE\n", "ERR usage: CAPTURE START|STOP\r\n");
  { Row& r = add("T CAPTURE START queue full still OK", "CAPTURE START\n", OK); fail1(r); }
  add("T SWEEP", "SWEEP 1000 3000 1 500\n", OK).cmds = {"sweep 1000 3000 1 500"};
  add("T SWEEP casts to 16/16/8/32 bits", "SWEEP 70000 3000 257 4294967296\n", OK).cmds =
      {"sweep 4464 3000 1 4294967295"};
  add("T SWEEP three fields", "SWEEP 1 2 3\n", "ERR usage: SWEEP <low> <high> <mode> <interval_us>\r\n");
  add("T SWEEP alone", "SWEEP\n", "ERR usage: SWEEP <low> <high> <mode> <interval_us>\r\n");
  { Row& r = add("T SWEEP queue full still OK", "SWEEP 1 2 3 4\n", OK); fail1(r); }
  add("T COMP", "COMP x\n", "ERR COMP removed\r\n");
  add("T COMP alone", "COMP\n", "ERR COMP removed\r\n");
  add("T START", "START\n", OK).cmds = {"start"};
  add("T STOP", "STOP\n", OK).cmds = {"stop"};
  add("T STALLTEST", "STALLTEST\n", OK).cmds = {"stall"};
  add("T STAT prints nothing itself", "STAT\n", "").cmds = {"status"};
  add("T ISRCOST prints nothing itself", "ISRCOST\n", "").cmds = {"isrcost"};
  for (const char* verb : {"START", "STOP", "STALLTEST", "STAT", "ISRCOST"}) {
    Row& r = add(std::string("T ") + verb + " queue full", std::string(verb) + "\n", QF);
    fail1(r);
  }
  add("T RPM", "RPM 3000\n", OK).cmds = {"rpm 3000"};
  add("T RPM missing value", "RPM\n", "ERR usage: RPM <value>\r\n");
  add("T RPM not a number", "RPM abc\n", "ERR usage: RPM <value>\r\n");
  add("T RPM lone sign", "RPM -\n", "ERR usage: RPM <value>\r\n");
  add("T RPM trailing junk ignored", "RPM 12abc\n", OK).cmds = {"rpm 12"};
  add("T RPM plus sign and blanks", "RPM   +7\n", OK).cmds = {"rpm 7"};
  add("T RPM -5 wraps (F7)", "RPM -5\n", OK).cmds = {"rpm -5"};
  add("T RPM 4294967295", "RPM 4294967295\n", OK).cmds = {"rpm -1"};
  add("T RPM 4294967296 saturates", "RPM 4294967296\n", OK).cmds = {"rpm -1"};
  add("T RPM -4294967295 -> 1", "RPM -4294967295\n", OK).cmds = {"rpm 1"};
  add("T RPM -4294967296 saturates, sign not applied", "RPM -4294967296\n", OK).cmds = {"rpm -1"};
  add("T RPM -99999999999 saturates, sign not applied", "RPM -99999999999\n", OK).cmds = {"rpm -1"};
  add("T RPM +99999999999 saturates", "RPM +99999999999\n", OK).cmds = {"rpm -1"};
  { Row& r = add("T RPM queue full still OK (M9)", "RPM 5\n", OK); fail1(r); }
  add("T unknown word", "FOO bar\n", "ERR unknown command FOO\n");
  add("T unknown word lower case is upper-cased", "foo bar\n", "ERR unknown command FOO\n");
  add("T word longer than 15 is cut (F3)", "ABCDEFGHIJKLMNOPQ x\n",
      "ERR unknown command ABCDEFGHIJKLMNO\n");
  add("T tab is not a word separator", "RPM\t5\n", "ERR unknown command RPM\t5\n");
  add("T leading blank is a no-op opcode, then the verb", " RPM 5\n", OK).cmds = {"rpm 5"};
  add("T single word verb ended by CR runs", "LIST\r", all_labels);
  add("T text mode waits for LF: CR alone does not run the line", "RPM 5\r", "");
  add("T text line cut at 255 characters", std::string("COMPILE ") + std::string(300, 'x') + "\n", OK)
      .cmds = {"load " + std::string(247, 'x')};

  // ---------------- L: legacy opcodes ---------------------------------------------------------
  add("L n", "n\n", N64);
  add("L N", "N\n", "0" + CRLF);
  add("L p", "p\n", "4" + CRLF);
  add("L P", "P\n", p0_out).emits = (int)(4 + 3 + 1 + 1);
  { Row& r = add("L R", "R\n", "3500" + CRLF); r.sc.rpm = 3500; }
  add("L L", "L\n", all_labels).emits = 64;
  add("L a no-op", "a\n", "");
  add("L X selects the next wheel", "X\n", label(1) + CRLF).cmds = {"seln " + keyOf(1)};
  {
    Row& r = add("L X x64 wraps to wheel 0 (M8)", std::string(64, 'X') + "\n", "");
    r.sc.legacy_runs = true;   // U5: a run of two or more is a line in shipped mode
    for (int i = 1; i < 64; ++i) r.out += label(i) + CRLF;
    r.out += label(0) + CRLF;
    for (int i = 1; i < 64; ++i) r.cmds.push_back("seln " + keyOf(i));
    r.cmds.push_back("seln " + keyOf(0));
    r.legacy_idx = 0;
  }
  add("L S selects wheel 3", std::string("S\x03", 2) + "N\n", "3" + CRLF).cmds = {"seln " + keyOf(3)};
  add("L S 63 is the last wheel", "S?N\n", "63" + CRLF).cmds = {"seln " + keyOf(63)};
  add("L S 64 is out of range, index unchanged (M7)", "S@N\n", "0" + CRLF);
  add("L S 255 is out of range", std::string("S\xFF", 2) + "N\n", "0" + CRLF);
  add("L r byte order is high byte first (M4)", std::string("r\x01\xF4\x13\x88\x03\xE8", 7),
      "").cmds = {"sweep 500 5000 1 1000"};
  add("L r with ASCII payload", "r{abcde", "").cmds = {"sweep 31585 25187 1 25701"};
  {
    Row& r = add("L r partial payload times out, the bytes run as input (M5)",
                 std::string("r\x01n\n", 4), N64);
    r.time = 2001;
  }
  {
    Row& r = add("L r sixth byte at 2001 ms arrives in time (M6)", "", "");
    r.sc.sched = {{0, 'r'}, {0, 1}, {0, 0xF4}, {0, 0x13}, {0, 0x88}, {0, 0x03}, {2001, 0xE8}};
    r.cmds = {"sweep 500 5000 1 1000"};
    r.time = 2001;
  }
  {
    Row& r = add("L r sixth byte at 2002 ms is too late", "", "");
    r.sc.sched = {{0, 'r'}, {0, 1}, {0, 0xF4}, {0, 0x13}, {0, 0x88}, {0, 0x03}, {2002, 0xE8}};
    r.time = 2002;
  }
  {
    Row& r = add("L r late payload byte `{` after the timeout is a JSON line (J10)", "", "");
    std::string tail = "{\"t\":\"start\"}\n";
    r.sc.sched = {{0, 'r'}, {0, 1}};
    for (unsigned char ch : tail) r.sc.sched.push_back({3000, ch});
    r.out = ack(nullptr, true, "");
    r.cmds = {"start"};
    r.time = 3000;
    r.old_ok = false;
  }
  add("L s saves", "s\n", "").saves = 1;
  { Row& r = add("L s keeps working under a full queue", "s\n", ""); r.sc.queue_full = true; r.saves = 1;
    r.old_ok = false; r.check_calls = true; r.calls = {"savesettings"}; }
  add("L c reads 21 payload bytes", std::string("c") + std::string(21, '\x01') + "n\n", N64);
  { Row& r = add("L c partial payload times out", std::string("c") + std::string(5, '\x01'), "");
    r.time = 2001; }
  add("L C sends 22 zero bytes", "C\n", std::string(22, '\0')).emits = 22;
  { Row& r = add("L S second S times out", "SS\n", ""); r.cmds = {"seln " + keyOf(10)}; r.time = 2001; r.sc.legacy_runs = true; }
  add("L unknown byte is ignored", "\x01\x02", "");
  add("L two opcodes in one word", "nn\n", N64 + N64).sc.legacy_runs = true;

  // ---------------- Q: detector quirks (F4) ---------------------------------------------------
  { Row& r = add("Q STA LF runs S with the LF as wheel 10", "STA\n", ""); r.cmds = {"seln " + keyOf(10)}; r.sc.legacy_runs = true; }
  {
    Row& r = add("Q S0 CR selects wheel 13", "S0\rN\n", "13" + CRLF);
    r.cmds = {"seln " + keyOf(13)};
    r.sc.legacy_runs = true;
  }
  add("Q STALLTEST is a text verb", "STALLTEST\n", OK).cmds = {"stall"};
  add("Q START", "START\n", OK).cmds = {"start"};
  add("Q STAT", "STAT\n", "").cmds = {"status"};
  add("Q STOP", "STOP\n", OK).cmds = {"stop"};
  add("Q lower case start", "start\n", OK).cmds = {"start"};
  add("Q mixed case Stat", "Stat\n", "").cmds = {"status"};
  {
    // S reads the LF as wheel 10, T and A do nothing, R prints the RPM, T does nothing, X moves
    // to wheel 11 and prints it.
    Row& r = add("Q STARTX is not a verb: every letter runs as an opcode", "STARTX\n",
                 "0" + CRLF + label(11) + CRLF);
    r.cmds = {"seln " + keyOf(10), "seln " + keyOf(11)};
    r.sc.legacy_runs = true;
  }
  add("Q word with digit and dash then a space is text", "RPM-1 5\n", "ERR unknown command RPM-1\n");
  add("Q LIST then LF with leading CR", "\rLIST\n", all_labels);
  add("Q two commands back to back", "START\nSTOP\n", OK + OK).cmds = {"start", "stop"};
  add("Q a binary byte after letters flushes them as opcodes", std::string("n\x01", 2), N64);

  // ---------------- J: NDJSON (cmd_dispatch semantics) ----------------------------------------
  addj("J rpm", "{\"t\":\"rpm\",\"v\":3000}", ack(nullptr, true, "")).cmds = {"rpm 3000"};
  addj("J rpm with id", "{\"t\":\"rpm\",\"v\":3000,\"id\":7}", ack("7", true, "")).cmds = {"rpm 3000"};
  addj("J rpm id 0 is printed", "{\"t\":\"rpm\",\"v\":1,\"id\":0}", ack("0", true, "")).cmds = {"rpm 1"};
  addj("J rpm id -1 is omitted", "{\"t\":\"rpm\",\"v\":1,\"id\":-1}", ack(nullptr, true, "")).cmds = {"rpm 1"};
  addj("J rpm id not a number", "{\"t\":\"rpm\",\"v\":1,\"id\":\"x\"}", ack(nullptr, true, "")).cmds = {"rpm 1"};
  addj("J rpm missing v", "{\"t\":\"rpm\"}", ack(nullptr, false, "bad rpm"));
  addj("J rpm v not a number", "{\"t\":\"rpm\",\"v\":\"abc\"}", ack(nullptr, false, "bad rpm"));
  addj("J rpm missing v keeps the id", "{\"t\":\"rpm\",\"id\":9}", ack("9", false, "bad rpm"));
  addj("J rpm true is 1", "{\"t\":\"rpm\",\"v\":true}", ack(nullptr, true, "")).cmds = {"rpm 1"};
  addj("J rpm false is 0", "{\"t\":\"rpm\",\"v\":false}", ack(nullptr, true, "")).cmds = {"rpm 0"};
  addj("J rpm negative", "{\"t\":\"rpm\",\"v\":-5}", ack(nullptr, true, "")).cmds = {"rpm -5"};
  addj("J rpm above 2^31 saturates", "{\"t\":\"rpm\",\"v\":99999999999}", ack(nullptr, true, "")).cmds =
      {"rpm 2147483647"};
  addj("J rpm below -2^31 saturates", "{\"t\":\"rpm\",\"v\":-99999999999}", ack(nullptr, true, "")).cmds =
      {"rpm -2147483648"};
  addj("J rpm fractional is cut", "{\"t\":\"rpm\",\"v\":12.9}", ack(nullptr, true, "")).cmds = {"rpm 12"};
  addj("J rpm spaces around the colon", "{ \"t\" : \"rpm\" , \"v\" : 44 }", ack(nullptr, true, "")).cmds =
      {"rpm 44"};
  addj("J key inside a string value is not a key", "{\"t\":\"rpm\",\"x\":\"v\",\"v\":5}",
       ack(nullptr, true, "")).cmds = {"rpm 5"};
  addj("J key found only as a value is not a key", "{\"t\":\"rpm\",\"x\":\"v\"}", ack(nullptr, false, "bad rpm"));
  { Row& r = addj("J rpm queue full counts the drop", "{\"t\":\"rpm\",\"v\":5}", ack(nullptr, false, "queue full"));
    fail1(r); r.drops = 1; }
  addj("J start", "{\"t\":\"start\"}", ack(nullptr, true, "")).cmds = {"start"};
  addj("J stop", "{\"t\":\"stop\"}", ack(nullptr, true, "")).cmds = {"stop"};
  { Row& r = addj("J start queue full", "{\"t\":\"start\"}", ack(nullptr, false, "queue full")); fail1(r); r.drops = 1; }
  { Row& r = addj("J stop queue full", "{\"t\":\"stop\"}", ack(nullptr, false, "queue full")); fail1(r); r.drops = 1; }
  addj("J invert missing v is 0", "{\"t\":\"invert\"}", ack(nullptr, true, "")).cmds = {"invert 0"};
  addj("J invert 5 is 1", "{\"t\":\"invert\",\"v\":5}", ack(nullptr, true, "")).cmds = {"invert 1"};
  addj("J invert true", "{\"t\":\"invert\",\"v\":true}", ack(nullptr, true, "")).cmds = {"invert 1"};
  { Row& r = addj("J invert queue full", "{\"t\":\"invert\",\"v\":1}", ack(nullptr, false, "queue full")); fail1(r); r.drops = 1; }
  addj("J selBuiltin", "{\"t\":\"selBuiltin\",\"i\":3}", ack(nullptr, true, "")).cmds = {"selb 3"};
  addj("J selBuiltin 0 is allowed (M17)", "{\"t\":\"selBuiltin\",\"i\":0}", ack(nullptr, true, "")).cmds = {"selb 0"};
  addj("J selBuiltin no upper check", "{\"t\":\"selBuiltin\",\"i\":1000}", ack(nullptr, true, "")).cmds = {"selb 1000"};
  addj("J selBuiltin missing i", "{\"t\":\"selBuiltin\"}", ack(nullptr, false, "bad index"));
  addj("J selBuiltin negative i (M17)", "{\"t\":\"selBuiltin\",\"i\":-1}", ack(nullptr, false, "bad index"));
  { Row& r = addj("J selBuiltin queue full", "{\"t\":\"selBuiltin\",\"i\":1}", ack(nullptr, false, "queue full")); fail1(r); r.drops = 1; }
  addj("J selNamed", "{\"t\":\"selNamed\",\"key\":\"sixty_minus_two\"}", ack(nullptr, true, "")).cmds =
      {"seln sixty_minus_two"};
  addj("J selNamed missing key", "{\"t\":\"selNamed\"}", ack(nullptr, false, "bad key"));
  addj("J selNamed unknown key", "{\"t\":\"selNamed\",\"key\":\"nope\"}", ack(nullptr, false, "unknown key"));
  addj("J selNamed key cut at 63 characters", "{\"t\":\"selNamed\",\"key\":\"" + std::string(70, 'k') + "\"}",
       ack(nullptr, false, "unknown key"));
  { Row& r = addj("J selNamed queue full", "{\"t\":\"selNamed\",\"key\":\"sixty_minus_two\"}",
                  ack(nullptr, false, "queue full")); fail1(r); r.drops = 1; }
  addj("J loadDsl", "{\"t\":\"loadDsl\",\"src\":\"a b\"}", ack(nullptr, true, "")).cmds = {"load a b"};
  addj("J loadDsl escapes", "{\"t\":\"loadDsl\",\"src\":\"a\\nb\\\"c\\\\d\\/e\\tf\\rg\\xh\"}",
       ack(nullptr, true, "")).cmds = {"load a\nb\"c\\d/e\tf\rgxh"};
  addj("J loadDsl unterminated string is accepted", "{\"t\":\"loadDsl\",\"src\":\"abc", ack(nullptr, true, "")).cmds =
      {"load abc"};
  addj("J loadDsl missing src", "{\"t\":\"loadDsl\"}", ack(nullptr, false, "bad src"));
  addj("J loadDsl src not a string", "{\"t\":\"loadDsl\",\"src\":5}", ack(nullptr, false, "bad src"));
  addj("J loadDsl src cut at 2047", "{\"t\":\"loadDsl\",\"src\":\"" + std::string(2100, 's') + "\"}",
       ack(nullptr, true, "")).cmds = {"load " + std::string(2047, 's')};
  { Row& r = addj("J loadDsl oom", "{\"t\":\"loadDsl\",\"src\":\"x\"}", ack(nullptr, false, "oom")); oom1(r); }
  { Row& r = addj("J loadDsl queue full frees the text", "{\"t\":\"loadDsl\",\"src\":\"x\"}",
                  ack(nullptr, false, "queue full")); fail1(r); r.drops = 1; }
  { Row& r = addj("J loadDsl bad src comes before oom", "{\"t\":\"loadDsl\"}", ack(nullptr, false, "bad src")); oom1(r); }
  addj("J sweep", "{\"t\":\"sweep\",\"lo\":1000,\"hi\":3000,\"mode\":1,\"iv\":500}", ack(nullptr, true, "")).cmds =
      {"sweep 1000 3000 1 500"};
  addj("J sweep missing fields are 0", "{\"t\":\"sweep\"}", ack(nullptr, true, "")).cmds = {"sweep 0 0 0 0"};
  addj("J sweep casts", "{\"t\":\"sweep\",\"lo\":70000,\"hi\":-1,\"mode\":257,\"iv\":-1}", ack(nullptr, true, "")).cmds =
      {"sweep 4464 65535 1 4294967295"};
  { Row& r = addj("J sweep queue full counts the drop (M32)", "{\"t\":\"sweep\",\"lo\":1}",
                  ack(nullptr, false, "queue full")); fail1(r); r.drops = 1; }
  addj("J comp is unsupported", "{\"t\":\"comp\"}", ack(nullptr, false, "unsupported"));
  addj("J capStart default", "{\"t\":\"capStart\"}", ack(nullptr, true, "")).cmds = {"capstart 0"};
  addj("J capStart revs 3", "{\"t\":\"capStart\",\"revs\":3}", ack(nullptr, true, "")).cmds = {"capstart 3"};
  addj("J capStart negative revs is 0 (M18)", "{\"t\":\"capStart\",\"revs\":-5}", ack(nullptr, true, "")).cmds =
      {"capstart 0"};
  addj("J capStop", "{\"t\":\"capStop\"}", ack(nullptr, true, "")).cmds = {"capstop"};
  { Row& r = addj("J capStop queue full", "{\"t\":\"capStop\"}", ack(nullptr, false, "queue full")); fail1(r); r.drops = 1; }
  addj("J save key only", "{\"t\":\"save\",\"key\":\"foo\"}", ack(nullptr, true, "")).cmds =
      {"save name=foo src=null"};
  addj("J save key and src", "{\"t\":\"save\",\"key\":\"foo\",\"src\":\"d\"}", ack(nullptr, true, "")).cmds =
      {"save name=foo src=d"};
  addj("J save empty src is a source", "{\"t\":\"save\",\"key\":\"foo\",\"src\":\"\"}", ack(nullptr, true, "")).cmds =
      {"save name=foo src="};
  addj("J save missing key", "{\"t\":\"save\"}", ack(nullptr, false, "bad key"));
  addj("J save empty key (M19)", "{\"t\":\"save\",\"key\":\"\"}", ack(nullptr, false, "bad key"));
  addj("J save key cut at 63", "{\"t\":\"save\",\"key\":\"" + std::string(70, 'k') + "\"}", ack(nullptr, true, "")).cmds =
      {"save name=" + std::string(63, 'k') + " src=null"};
  { Row& r = addj("J save oom on the key", "{\"t\":\"save\",\"key\":\"foo\",\"src\":\"d\"}", ack(nullptr, false, "oom"));
    oom1(r); }
  { Row& r = addj("J save oom on the source frees the key", "{\"t\":\"save\",\"key\":\"foo\",\"src\":\"d\"}",
                  ack(nullptr, false, "oom")); r.sc.alloc_fail = {0, 1}; }
  { Row& r = addj("J save queue full frees both", "{\"t\":\"save\",\"key\":\"foo\",\"src\":\"d\"}",
                  ack(nullptr, false, "queue full")); fail1(r); r.drops = 1; }
  addj("J unknown verb emits nothing", "{\"t\":\"hello\"}", "");
  addj("J no type emits nothing", "{\"v\":5}", "");
  addj("J escaped type is decoded (M31)", "{\"t\":\"\\start\"}", ack(nullptr, true, "")).cmds = {"start"};
  addj("J escaped type inside a word", "{\"t\":\"st\\art\"}", ack(nullptr, true, "")).cmds = {"start"};
  addj("J 30-character type is cut at 23 and matches nothing",
       "{\"t\":\"startxxxxxxxxxxxxxxxxxxxxxxxxxx\"}", "");
  addj("J type must be a string", "{\"t\":5}", "");

  // ---------------- J: serial `{` lines (new behaviour, plan 15 D6) ---------------------------
  const std::string ackr = ack(nullptr, true, "");
  const std::string frame = "{\"t\":\"rpm\",\"v\":900,\"id\":3}";
  { Row& r = add("J1 serial JSON line", frame + "\n", ack("3", true, "")); r.cmds = {"rpm 900"}; r.old_ok = false; }
  { Row& r = add("J2 serial JSON line ending CR LF", frame + "\r\n", ack("3", true, "")); r.cmds = {"rpm 900"}; r.old_ok = false; }
  { Row& r = add("J3 text mode continues after a JSON line", frame + "\nR\n", ack("3", true, "") + "0" + CRLF);
    r.cmds = {"rpm 900"}; r.old_ok = false; }
  { Row& r = add("J4 unknown frame on serial is ignored", "{\"t\":\"hello\"}\n", ""); r.old_ok = false; }
  { Row& r = add("J5 a lone brace line is ignored", "{\n", ""); r.old_ok = false; }
  { Row& r = add("J6 JSON drops are counted", "{\"t\":\"start\"}\n", ack(nullptr, false, "queue full"));
    fail1(r); r.drops = 1; r.old_ok = false; }
  { Row& r = add("J7 S takes the brace as its wheel byte", "S{n\n", N64); r.old_ok = true; }
  { Row& r = add("J8 r takes the brace as payload", "r{abcdeN\n", "0" + CRLF);
    r.cmds = {"sweep 31585 25187 1 25701"}; r.old_ok = true; }
  { Row& r = add("J9 a brace inside a text line is text", "COMPILE {\"t\":\"start\"}\n", OK);
    r.cmds = {"load {\"t\":\"start\"}"}; r.old_ok = true; }
  { Row& r = add("J9b c takes the brace as payload", std::string("c{") + std::string(20, '\x01') + "n\n", N64);
    r.old_ok = true; }
  {
    Row& r = add("J11 overflow: the tail after a reset is the frame, the junk is not run (M22)",
                 "{" + std::string(255, 'x') + "{\"t\":\"start\"}\nn\n", ackr + N64);
    r.cmds = {"start"}; r.old_ok = false;
  }
  { Row& r = add("J12 overflow with letters only: nothing runs as an opcode", "{" + std::string(299, 'n') + "\nn\n", N64);
    r.old_ok = false; }
  { Row& r = add("J13 brace after a buffered letter is not JSON: n runs, then JSON", "n" + frame + "\n",
                 N64 + ack("3", true, "")); r.cmds = {"rpm 900"}; r.old_ok = false; }
  { Row& r = add("J14 two JSON lines", "{\"t\":\"start\"}\n{\"t\":\"stop\"}\n", ackr + ackr);
    r.cmds = {"start", "stop"}; r.old_ok = false; }

  // ---------------- F: faults (new core state model; old_ok = false where the old code differs) ---
  for (const char* verb : {"SELECT sixty_minus_two", "COMPILE x", "SAVE foo", "START", "STOP",
                           "STALLTEST", "STAT", "ISRCOST"}) {
    Row& r = add(std::string("F ") + verb + " with a full queue", std::string(verb) + "\n", QF);
    r.sc.queue_full = true; r.old_ok = false;
  }
  for (const char* verb : {"RPM 5", "CAPTURE START", "CAPTURE STOP", "SWEEP 1 2 3 4"}) {
    Row& r = add(std::string("F ") + verb + " with a full queue is still OK", std::string(verb) + "\n", OK);
    r.sc.queue_full = true; r.old_ok = false;
  }
  { Row& r = add("F X with a full queue still prints", "X\n", label(1) + CRLF); r.sc.queue_full = true; r.old_ok = false; }
  {
    Row& r = add("F LOAD under a full queue waits for the owner and succeeds (E1)", "LOAD foo\n", OK);
    r.sc.store["foo"] = "T"; r.sc.queue_full = true; r.cmds = {"load T"};
    r.check_calls = true; r.calls = {"readdsl foo"}; r.old_ok = false;
  }
  {
    Row& r = add("F DELETE under a full queue still works (E1)", "DELETE foo\n", OK);
    r.sc.store["foo"] = "T"; r.sc.queue_full = true; r.check_store = true;
    r.check_calls = true; r.calls = {"delete foo"}; r.old_ok = false;
  }
  { Row& r = add("F s under a full queue still saves (E1)", "s\n", ""); r.sc.queue_full = true; r.saves = 1; r.old_ok = false; }
  {
    Row& r = add("F LOAD with an undelivered call", "LOAD foo\n", QF);
    r.sc.store["foo"] = "T"; r.sc.call_undelivered = true; r.old_ok = false;
  }
  {
    Row& r = add("F LOAD before the owner has started (M34)", "LOAD foo\n", QF);
    r.sc.store["foo"] = "T"; r.sc.owner_started = false; r.old_ok = false;
  }
  { Row& r = add("F DELETE with an undelivered call", "DELETE foo\n", QF); r.sc.call_undelivered = true; r.old_ok = false; }
  { Row& r = add("F DELETE before the owner has started", "DELETE foo\n", QF); r.sc.owner_started = false; r.old_ok = false; }
  { Row& r = add("F s before the owner has started saves nothing", "s\n", ""); r.sc.owner_started = false; r.saves = 0; r.old_ok = false; }

  // ---------------- U5: runs of two or more characters are lines (plan 17 §5.5, D8, D9) ----------
  // Shipped mode (legacy_runs false). The frozen code cannot run these except the three that
  // state unchanged behaviour (still run on it, old_ok left true).
  const std::string UNK = "ERR unknown command ";
  { Row& r = add("U5 two letters and LF are refused", "nn\n", UNK + "NN\n"); r.old_ok = false; r.word_runs = 1; r.left = ""; }
  { Row& r = add("U5 STA is a refused word, not S T A", "STA\n", UNK + "STA\n"); r.old_ok = false; r.word_runs = 1; }
  { Row& r = add("U5 S0 CR N: the word is refused, then N runs", std::string("S0\rN\n"), UNK + "S0\n0\r\n");
    r.old_ok = false; r.word_runs = 1; }
  { Row& r = add("U5 S0 LF: a digit after S is not a wheel payload (D9)", "S0\n", UNK + "S0\n"); r.old_ok = false; r.word_runs = 1; r.legacy_idx = 0; }
  { Row& r = add("U5 STARTX is refused, START does not run", "STARTX\n", UNK + "STARTX\n"); r.old_ok = false; r.word_runs = 1; }
  { Row& r = add("U5 nNRpLIST is one refused word", "nNRpLIST\n", UNK + "NNRPLIST\n"); r.old_ok = false; r.word_runs = 1; }
  { Row& r = add("U5 64 letters: the name is cut at 15 characters, no opcode ran", std::string(64, 'x') + "\n",
                 UNK + "XXXXXXXXXXXXXXX\n"); r.old_ok = false; r.word_runs = 1; r.legacy_idx = 0; }
  { Row& r = add("U5 SS LF: no 2 s wait for a payload byte", "SS\n", UNK + "SS\n"); r.old_ok = false; r.word_runs = 1; r.time = 0; }
  { Row& r = add("U5 nn then a binary byte: refused at the second flush place", std::string("nn\x01"), UNK + "NN\n");
    r.old_ok = false; r.word_runs = 1; }
  { Row& r = add("U5 ss saves nothing", "ss\n", UNK + "SS\n"); r.old_ok = false; r.word_runs = 1; r.saves = 0; }
  { Row& r = add("U5 nn then a JSON frame: the word is refused, the frame runs", "nn{\"t\":\"start\",\"id\":1}\n",
                 UNK + "NN\n" + ack("1", true, "")); r.cmds = {"start"}; r.old_ok = false; r.word_runs = 1; }
  { Row& r = add("U5 STOP then a NUL byte: a known verb at the second flush place runs", std::string("STOP\0", 5), OK);
    r.cmds = {"stop"}; r.old_ok = false; r.word_runs = 1; }
  { Row& r = add("U5 single n is still a legacy opcode", "n\n", N64); r.word_runs = 0; }
  { Row& r = add("U5 S plus a binary byte is still a legacy opcode", std::string("S\x03"), ""); r.cmds = {"seln " + keyOf(3)}; r.word_runs = 0; }
  { Row& r = add("U5 LIST is still a known word", "LIST\n", all_labels); r.word_runs = 0; }

  // ---------------- E: emit counts (M29) -----------------------------------------------------
  { Row& r = add("E OK reply is one emit", "START\n", OK); r.emits = 1; r.cmds = {"start"}; }
  add("E error reply is one emit", "RPM x\n", "ERR usage: RPM <value>\r\n").emits = 1;
  add("E n is one emit", "n\n", N64).emits = 1;
  { Row& r = addj("E ack is one emit", "{\"t\":\"start\"}", ack(nullptr, true, "")); r.emits = 1; r.cmds = {"start"}; }
  return v;
}

// Returns the differences between the expected row and the result; empty when they agree.
// `strict_new` also checks what only the new core models (emit count, calls).
inline std::vector<std::string> diff(const Row& r, const rt::Result& got, bool strict_new) {
  std::vector<std::string> d;
  auto esc = [](const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
      char b[8];
      if (c == '\r') o += "\\r";
      else if (c == '\n') o += "\\n";
      else if (c < 32 || c > 126) { snprintf(b, sizeof b, "\\x%02x", c); o += b; }
      else o.push_back((char)c);
    }
    return o.size() > 300 ? o.substr(0, 300) + "..." : o;
  };
  if (got.out != r.out) d.push_back("out: want [" + esc(r.out) + "] got [" + esc(got.out) + "]");
  if (got.cmds != r.cmds) {
    std::string a, b;
    for (auto& s : r.cmds) a += "{" + esc(s) + "}";
    for (auto& s : got.cmds) b += "{" + esc(s) + "}";
    d.push_back("cmds: want " + a.substr(0, 300) + " got " + b.substr(0, 300));
  }
  if (got.left != r.left) d.push_back("left: want [" + esc(r.left) + "] got [" + esc(got.left) + "]");
  if (r.time >= 0 && (int64_t)got.time_ms != r.time)
    d.push_back("time: want " + std::to_string(r.time) + " got " + std::to_string(got.time_ms));
  if (r.legacy_idx >= 0 && got.legacy_idx != r.legacy_idx)
    d.push_back("legacy_idx: want " + std::to_string(r.legacy_idx) + " got " + std::to_string(got.legacy_idx));
  if (strict_new && r.word_runs >= 0 && (int)got.word_runs != r.word_runs)
    d.push_back("word_runs: want " + std::to_string(r.word_runs) + " got " + std::to_string(got.word_runs));
  if ((int)got.drops != r.drops) d.push_back("drops: want " + std::to_string(r.drops) + " got " + std::to_string(got.drops));
  if ((int)got.saves != r.saves) d.push_back("saves: want " + std::to_string(r.saves) + " got " + std::to_string(got.saves));
  if (got.allocs != got.frees)
    d.push_back("text balance: allocs " + std::to_string(got.allocs) + " frees " + std::to_string(got.frees));
  if (r.check_store && got.store != r.store_after) d.push_back("store differs");
  if (strict_new) {
    if (r.emits >= 0 && (int)got.emits != r.emits)
      d.push_back("emits: want " + std::to_string(r.emits) + " got " + std::to_string(got.emits));
    if (r.check_calls && got.calls != r.calls) d.push_back("calls differ");
  }
  return d;
}

}  // namespace golden
