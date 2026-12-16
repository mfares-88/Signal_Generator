// test_gen_log.cpp - lib/ckp_gen/GenLog.{h,cpp} (cycle 15, plan 15 D13, §6.10). Written in G1;
// red until G3a lands GenLog.
//
// PLAN GAP (reported at B1): the plan names lib/ckp_gen/GenLog.h but gives no signature. This test
// pins the smallest API that D13 needs, and the architect must confirm it before G3a:
//
//   size_t genLog(ports::ILog* sink, const char* fmt, ...);
//     Formats like snprintf into a 128-byte stack buffer (output cut at 127 characters) and hands
//     the text to sink->write() in ONE call. A null sink drops the text. Returns the number of
//     bytes handed over (0 when dropped).
//
// The sink pointer itself is a file-scope variable of TableCkpGenerator.cpp (D13), not of GenLog.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "GenLog.h"
#include "ILog.h"
#include "sig_test_util.h"

namespace {
struct FakeLog final : ports::ILog {
  std::vector<std::string> writes;
  void write(const char* bytes, size_t n) override { writes.emplace_back(bytes, n); }
};
}  // namespace

static void testFormatsLikeSnprintf() {
  FakeLog log;
  const size_t n = genLog(&log, "[gen] pin %d %s\n", 3, "is a strapping pin (reject)");
  CHECK_EQ(log.writes.size(), 1);
  char want[200];
  snprintf(want, sizeof want, "[gen] pin %d %s\n", 3, "is a strapping pin (reject)");
  CHECK(log.writes.size() == 1 && log.writes[0] == want);
  CHECK_EQ(n, strlen(want));
  // no prefix, no line end added: the bytes are exactly the formatted text
  log.writes.clear();
  genLog(&log, "x");
  CHECK_EQ(log.writes.size(), 1);
  CHECK(log.writes[0] == "x");
  log.writes.clear();
  genLog(&log, "%u|%s|%c", 4294967295u, "", 'z');
  CHECK(log.writes.size() == 1 && log.writes[0] == "4294967295||z");
}

static void testOneWritePerCall() {
  FakeLog log;
  genLog(&log, "a%db", 1);
  genLog(&log, "c");
  CHECK_EQ(log.writes.size(), 2);
  log.writes.clear();
  genLog(&log, "%s", "");                       // an empty line: one call or none, never several
  CHECK(log.writes.size() <= 1);
}

static void testNullSink() {
  CHECK_EQ(genLog(nullptr, "[gen] dropped %d\n", 1), 0);   // no crash
}

static void testCutAt127() {
  for (size_t len : {126u, 127u, 128u, 200u, 1000u}) {
    FakeLog log;
    const std::string line(len, 'q');
    const size_t n = genLog(&log, "%s", line.c_str());
    const size_t keep = len < 127 ? len : 127;
    CHECK_EQ(log.writes.size(), 1);
    if (log.writes.size() == 1) {
      CHECK_EQ(log.writes[0].size(), keep);
      CHECK(log.writes[0] == line.substr(0, keep));
    }
    CHECK_EQ(n, keep);
  }
  // a cut line is cut at the 127th byte of the formatted text, line end included or not
  FakeLog log;
  const std::string head(120, 'h');
  genLog(&log, "%s%s", head.c_str(), "0123456789\n");
  CHECK(log.writes.size() == 1 && log.writes[0] == (head + "0123456").substr(0, 127));
}

int main() {
  testFormatsLikeSnprintf();
  testOneWritePerCall();
  testNullSink();
  testCutAt127();
  return sigtest::finish("test_gen_log");
}
