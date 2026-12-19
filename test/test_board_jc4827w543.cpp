// test_board_jc4827w543.cpp - boards/jc4827w543/board_jc4827w543.cpp (cycle 15, plan 15 D12, §6.5,
// §6.10; mutant M27). Written in G1; red until G3a lands the board file.
//
// The OLD function is executed: the frozen text of TableCkpGenerator.cpp:35-93 at 1659031 is
// compiled below against a Serial stand-in, and compared with board::outputPinRefusal for every
// pin from -2 to 50: same accept/refuse, and the old printed line equals
// "[gen] pin <n> " + refusal + "\n".
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <set>
#include <string>
#include <vector>

#include "board.h"
#include "ILog.h"
#include "sig_test_util.h"

namespace {

struct SerialStandIn {
  std::string captured;
  int printf(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    captured.append(b, (size_t)n);
    return n;
  }
};
SerialStandIn Serial;

#include "reference/frozen/pin_rules_1659031.inc"

struct FakeLog final : ports::ILog {
  std::vector<std::string> writes;
  void write(const char* bytes, size_t n) override { writes.emplace_back(bytes, n); }
};

}  // namespace

static void testPinRulesAgainstTheOldFunction() {
  std::set<std::string> texts;
  for (int pin = -2; pin <= 50; ++pin) {
    Serial.captured.clear();
    const bool old_ok = isValidEsp32S3OutputPin(pin);
    const char* why = board::outputPinRefusal(pin);
    CHECK_EQ(why == nullptr, old_ok);
    if (!old_ok && why != nullptr) {
      char want[200];
      snprintf(want, sizeof want, "[gen] pin %d %s\n", pin, why);
      CHECK(Serial.captured == want);
      if (Serial.captured != want)
        printf("  pin %d: old [%s] new [%s]\n", pin, Serial.captured.c_str(), why);
      texts.insert(why);
    } else if (old_ok) {
      CHECK(Serial.captured.empty());
    }
  }
  // the nine texts of plan 15 §6.5, nothing else
  const std::set<std::string> want = {
      "out of range (0..48)",         "not present on ESP32-S3",  "reserved for flash/PSRAM on N4R8",
      "is a strapping pin (reject)",  "reserved for LCD QSPI",    "reserved for LCD backlight",
      "reserved for GT911 touch",     "reserved for SD card",     "reserved for I2S audio"};
  CHECK(texts == want);
  // a refusal text is a stable pointer: asking twice returns the same text
  CHECK(board::outputPinRefusal(3) == board::outputPinRefusal(3));
}

// FU-13: a refusal mismatch (nullptr) fails an assertion instead of crashing in strcmp.
static void checkRefusal(int pin, const char* text) {
  const char* why = board::outputPinRefusal(pin);
  CHECK(why != nullptr);
  if (why != nullptr) {
    CHECK(strcmp(why, text) == 0);
    if (strcmp(why, text) != 0) printf("  pin %d: got [%s] want [%s]\n", pin, why, text);
  } else {
    printf("  pin %d: accepted, want refusal [%s]\n", pin, text);
  }
}

static void testSpotPins() {
  // M27: pin 3 is the strapping pin (the strapping test comes before the touch group) ...
  checkRefusal(3, "is a strapping pin (reject)");
  checkRefusal(46, "is a strapping pin (reject)");   // ... and 46 is refused
  checkRefusal(48 + 1, "out of range (0..48)");      // pin > 48
  checkRefusal(48, "reserved for LCD QSPI");         // 48 is NOT out of range
  checkRefusal(38, "reserved for GT911 touch");      // 38 is touch, not SD
  checkRefusal(10, "reserved for SD card");
  checkRefusal(1, "reserved for LCD backlight");
  checkRefusal(42, "reserved for I2S audio");
  checkRefusal(-1, "out of range (0..48)");
  checkRefusal(22, "not present on ESP32-S3");
  checkRefusal(26, "reserved for flash/PSRAM on N4R8");
}

static void testSignalPinsAndCaps() {
  const board::SignalPins& p = board::signalPins();
  CHECK_EQ(p.ckp_out, 17);
  CHECK_EQ(p.cam1_out, 9);
  CHECK_EQ(p.cam2_out, 14);
  CHECK_EQ(p.capture_in, 18);
  CHECK(board::outputPinRefusal(p.ckp_out) == nullptr);
  CHECK(board::outputPinRefusal(p.cam1_out) == nullptr);
  CHECK(board::outputPinRefusal(p.cam2_out) == nullptr);
  const board::BoardCaps& c = board::caps();
  CHECK(c.name != nullptr && strcmp(c.name, "jc4827w543") == 0);
  CHECK_EQ(c.signal_outputs, 3);
  CHECK_EQ(c.capture_inputs, 1);
  CHECK_EQ(c.display_width, 480);
  CHECK_EQ(c.display_height, 272);
  CHECK_EQ(c.display_diag_mm, 109);   // plan 16 A1: 4.3 inch panel
  CHECK(&board::caps() == &board::caps());
  CHECK(&board::signalPins() == &board::signalPins());
}

static void testLogPortCompiles() {
  FakeLog log;
  ports::ILog& port = log;
  port.write("abc", 3);
  port.write("", 0);
  CHECK_EQ(log.writes.size(), 2);
  CHECK(log.writes[0] == "abc");
}

int main() {
  testPinRulesAgainstTheOldFunction();
  testSpotPins();
  testSignalPinsAndCaps();
  testLogPortCompiles();
  return sigtest::finish("test_board_jc4827w543");
}
