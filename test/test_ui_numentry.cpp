// test_ui_numentry.cpp - lib/ui_model/NumEntry.cpp (cycle 17, plan 17 §5.8, addendum 17.a §4.3).
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "NumEntry.h"
#include "sig_test_util.h"

using ui::NumEntry;
using ui::NumState;

static void keys(NumEntry* e, const char* s) {   // 0-9 digits, '.', '-' sign, '<' backspace, 'C' clear
  for (; *s; ++s) {
    if (*s >= '0' && *s <= '9') ui::numDigit(e, (uint8_t)(*s - '0'));
    else if (*s == '.') ui::numPoint(e);
    else if (*s == '-') ui::numSign(e);
    else if (*s == '<') ui::numBackspace(e);
    else if (*s == 'C') ui::numClear(e);
  }
}
static bool is(const NumEntry* e, const char* text) { return strcmp(ui::numText(e), text) == 0; }

static void testFreshShowsTheOldValueAndCommitsIt() {
  NumEntry e;
  ui::numBegin(&e, 100, 8000, 1500, 0);
  CHECK(ui::numState(&e) == NumState::Fresh);
  CHECK(is(&e, "1500"));
  int32_t v = -1;
  CHECK(ui::numCommit(&e, &v) && v == 1500);
}

static void testFirstKeyReplacesTheOldValue() {
  NumEntry e;
  ui::numBegin(&e, 100, 8000, 1500, 0);
  keys(&e, "7");
  CHECK(is(&e, "7"));
  CHECK(ui::numState(&e) == NumState::TooLow);
  keys(&e, "50");
  CHECK(is(&e, "750"));
  CHECK(ui::numState(&e) == NumState::Valid);
  int32_t v = 0;
  CHECK(ui::numCommit(&e, &v) && v == 750);
}

static void testBackspaceOnFreshEmptiesIt() {
  NumEntry e;
  ui::numBegin(&e, 100, 8000, 1500, 0);
  keys(&e, "<");
  CHECK(is(&e, ""));
  CHECK(ui::numState(&e) == NumState::Empty);
  int32_t v = 77;
  CHECK(!ui::numCommit(&e, &v) && v == 77);
  keys(&e, "9");
  CHECK(is(&e, "9"));
  keys(&e, "<");
  CHECK(is(&e, ""));
  keys(&e, "<");
  CHECK(is(&e, ""));
}

static void testClearEmpties() {
  NumEntry e;
  ui::numBegin(&e, 0, 99, 5, 0);
  keys(&e, "42C");
  CHECK(is(&e, "") && ui::numState(&e) == NumState::Empty);
  keys(&e, "8");
  CHECK(is(&e, "8"));
}

static void testNoLeadingZero() {
  NumEntry e;
  ui::numBegin(&e, 0, 9999, 5, 0);
  keys(&e, "0");
  CHECK(is(&e, "0") && ui::numState(&e) == NumState::Valid);
  keys(&e, "0");
  CHECK(is(&e, "0"));
  keys(&e, "7");
  CHECK(is(&e, "7"));
  keys(&e, "0");
  CHECK(is(&e, "70"));
}

static void testLengthLimitFollowsTheLargestMagnitude() {
  NumEntry e;
  ui::numBegin(&e, 100, 8000, 1500, 0);
  keys(&e, "98765");
  CHECK(is(&e, "9876"));                    // max has 4 digits: the fifth key is ignored
  CHECK(ui::numState(&e) == NumState::TooHigh);
  int32_t v = 0;
  CHECK(!ui::numCommit(&e, &v));
  NumEntry n;
  ui::numBegin(&n, -1000, 100, 5, 0);
  keys(&n, "-1000");
  CHECK(is(&n, "-1000") && ui::numState(&n) == NumState::Valid);   // min's magnitude counts too
}

static void testStatesAtTheEdges() {
  NumEntry e;
  ui::numBegin(&e, 100, 8000, 1500, 0);
  keys(&e, "99");
  CHECK(ui::numState(&e) == NumState::TooLow);
  keys(&e, "<1");                           // "99" -> "9" -> "91"
  CHECK(is(&e, "91"));
  keys(&e, "C100");
  CHECK(ui::numState(&e) == NumState::Valid);
  keys(&e, "C8000");
  CHECK(ui::numState(&e) == NumState::Valid);
  keys(&e, "C8001");
  CHECK(ui::numState(&e) == NumState::TooHigh);
  int32_t v = 5;
  CHECK(!ui::numCommit(&e, &v) && v == 5);
  keys(&e, "C99");
  CHECK(!ui::numCommit(&e, &v) && v == 5);
}

static void testDecimalsScaleTheValue() {
  NumEntry e;
  ui::numBegin(&e, 0, 3600, 125, 1);        // 0.0 .. 360.0, shown 12.5
  CHECK(is(&e, "12.5"));
  keys(&e, ".");
  CHECK(is(&e, "0."));
  keys(&e, "5");
  CHECK(is(&e, "0.5"));
  int32_t v = 0;
  CHECK(ui::numCommit(&e, &v) && v == 5);
  keys(&e, "C45.25");
  CHECK(is(&e, "45.2"));                    // one decimal only
  CHECK(ui::numCommit(&e, &v) && v == 452);
  keys(&e, "C45.");
  CHECK(ui::numCommit(&e, &v) && v == 450);
  keys(&e, "..");
  CHECK(is(&e, "45."));                     // a second point is ignored
  keys(&e, "C361");
  CHECK(ui::numState(&e) == NumState::TooHigh);   // 361.0 > 360.0
  keys(&e, "C3600");
  CHECK(is(&e, "360"));                     // the fourth integer digit is over max's integer digits
}

static void testPointIgnoredWithoutDecimals() {
  NumEntry e;
  ui::numBegin(&e, 0, 99, 5, 0);
  keys(&e, "1.2");
  CHECK(is(&e, "12"));
}

static void testSignOnlyWhenMinIsNegative() {
  NumEntry p;
  ui::numBegin(&p, 0, 99, 5, 0);
  keys(&p, "-3");
  CHECK(is(&p, "3"));
  NumEntry e;
  ui::numBegin(&e, -90, 90, 10, 0);
  keys(&e, "-");
  CHECK(is(&e, "-") && ui::numState(&e) == NumState::Empty);
  keys(&e, "45");
  CHECK(is(&e, "-45"));
  int32_t v = 0;
  CHECK(ui::numCommit(&e, &v) && v == -45);
  keys(&e, "-");
  CHECK(is(&e, "45"));                      // the sign toggles
  keys(&e, "-9");
  CHECK(is(&e, "-45"));                     // sign back on; a third digit is over max's two
  keys(&e, "C-91");
  CHECK(ui::numState(&e) == NumState::TooLow);
  keys(&e, "C-0");
  CHECK(is(&e, "-0") && ui::numState(&e) == NumState::Valid);
  keys(&e, "5");
  CHECK(is(&e, "-5"));
}

static void testRandomKeysNeverOverrunTheBuffer() {
  uint32_t s = 12345;
  for (int run = 0; run < 3000; ++run) {
    NumEntry e;
    const int32_t mins[] = {0, -90, -2147483647 - 1, 100};
    const int32_t maxs[] = {99, 90, 2147483647, 2000000000};
    const int k = run & 3;
    const uint8_t dec = (uint8_t)((run >> 2) % 5);
    ui::numBegin(&e, mins[k], maxs[k], 0, dec);
    for (int i = 0; i < 40; ++i) {
      s = s * 1664525u + 1013904223u;
      const uint32_t r = (s >> 16) % 16;
      if (r < 10) ui::numDigit(&e, (uint8_t)r);
      else if (r == 10) ui::numPoint(&e);
      else if (r == 11) ui::numSign(&e);
      else if (r < 14) ui::numBackspace(&e);
      else if (r == 14) ui::numClear(&e);
      else ui::numDigit(&e, 9);
      CHECK(strlen(ui::numText(&e)) < sizeof(e.buf));
      CHECK(e.len == strlen(ui::numText(&e)));
      int32_t v;
      const NumState st = ui::numState(&e);
      CHECK(ui::numCommit(&e, &v) == (st == NumState::Fresh || st == NumState::Valid));
    }
  }
}

int main() {
  static void (*const tests[])() = {   // called through a table: each test keeps its own small frame
    testFreshShowsTheOldValueAndCommitsIt, testFirstKeyReplacesTheOldValue, testBackspaceOnFreshEmptiesIt,
    testClearEmpties, testNoLeadingZero, testLengthLimitFollowsTheLargestMagnitude, testStatesAtTheEdges,
    testDecimalsScaleTheValue, testPointIgnoredWithoutDecimals, testSignOnlyWhenMinIsNegative,
    testRandomKeysNeverOverrunTheBuffer};
  for (auto t : tests) t();
  return sigtest::finish("test_ui_numentry");
}
