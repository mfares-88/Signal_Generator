// test_board_waveshare_p4_10in.cpp - boards/waveshare_p4_10in/board_waveshare_p4_10in.cpp
// (cycle 21, plan 21 §8.4, gate T1). Every pin argument is a GPIO number.
#include <stdint.h>
#include <string.h>

#include "app_core/UiPolicy.h"
#include "board.h"
#include "sig_test_util.h"

static void testCapsAndUiClass() {
  const board::BoardCaps& c = board::caps();
  CHECK(strcmp(c.name, "waveshare_p4_10in") == 0);
  CHECK_EQ(c.signal_outputs, 3);
  CHECK_EQ(c.capture_inputs, 1);
  CHECK_EQ(c.display_width, 1280);
  CHECK_EQ(c.display_height, 800);
  CHECK_EQ(c.display_diag_mm, 257);
  CHECK(app::uiClassFor(1280, 800, 257) == app::UiClass::Expanded);
  CHECK(app::uiClassFor(c.display_width, c.display_height, c.display_diag_mm) ==
        app::UiClass::Expanded);
}

static void testSignalPins() {
  const board::SignalPins& p = board::signalPins();
  CHECK_EQ(p.ckp_out, 28);
  CHECK_EQ(p.cam1_out, 29);
  CHECK_EQ(p.cam2_out, 30);
  CHECK_EQ(p.capture_in, 31);
}

static void testRefusals() {
  for (int pin = -2; pin <= 60; ++pin) {
    const char* why = board::outputPinRefusal(pin);
    const bool signal = pin == 28 || pin == 29 || pin == 30;
    CHECK_EQ(why == nullptr, signal);
    if (!signal && why != nullptr) CHECK(why[0] != '\0');
    // a refusal text is a stable pointer
    CHECK(board::outputPinRefusal(pin) == why);
  }
  const board::SignalPins& p = board::signalPins();
  CHECK(board::outputPinRefusal(p.ckp_out) == nullptr);
  CHECK(board::outputPinRefusal(p.cam1_out) == nullptr);
  CHECK(board::outputPinRefusal(p.cam2_out) == nullptr);
  CHECK(board::outputPinRefusal(p.capture_in) != nullptr);
}

int main() {
  testCapsAndUiClass();
  testSignalPins();
  testRefusals();
  return sigtest::finish("test_board_waveshare_p4_10in");
}
