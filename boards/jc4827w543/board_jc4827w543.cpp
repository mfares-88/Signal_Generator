// boards/jc4827w543/board_jc4827w543.cpp - the board file of the Guition JC4827W543
// (ESP32-S3-WROOM-1 N4R8) (cycle 15, plan 15 D12, contract ports/board.h).
//
// This file holds this board's capabilities, signal pins and reserved-pin rules. The display,
// backlight and touch code of this board (the ports/board.h UI runtime group) is in the board's
// display adapter, display_jc4827w543.cpp, which takes those pins from the vendor header
// PINS_JC4827W543.h (cycle 16, plan 16 §6.9). Exactly one board is compiled into an image
// (platformio.ini build_src_filter); no macro selects a board.
//
// display_diag_mm (cycle 16, plan 16 §6.1, G1b): 109 mm is assumption A1, not a measurement. No
// vendor file states the panel size; it follows from the 4.3" product name and the usual
// 95.04 x 53.86 mm active area (109.2 mm). It only selects the UI class (below 170 = Compact).
// Correct it after the ruler check of user gate P12 if the active area differs.
//
// LOCKED (AGENTS.md section 4): the signal pins and the pin rules below are the values verified
// on the bench in cycle 14. They were moved here verbatim from
// lib/ckp_gen/TableCkpGenerator.cpp:35-93 at 1659031 (isValidEsp32S3OutputPin): same tests,
// same order, same literals; each Serial.printf of a reason became a return of that reason,
// and return true became return nullptr. The generator prints "[gen] pin <n> <reason>".
// Proof: acceptance.sh A3a.4 / A3a.8 and test/test_board_jc4827w543.cpp, which executes the
// frozen old function for pins -2..50 against outputPinRefusal().
//
// Plain C++: no framework include, so the native tests compile this file unchanged.

#include "board.h"

namespace board {

namespace {

const BoardCaps kCaps = {
    "jc4827w543",  // name
    3,             // signal_outputs: crank, cam1, cam2 in one bundle
    1,             // capture_inputs
    480,           // display_width
    272,           // display_height
    109,           // display_diag_mm: 4.3" panel, 95.04 x 53.86 mm active area (assumption A1)
};

// Signal outputs and the capture input. Previously the PIN_* macros of src/main.cpp:70-73.
const SignalPins kSignalPins = {
    17,  // ckp_out
    9,   // cam1_out
    14,  // cam2_out
    18,  // capture_in
};

}  // namespace

const BoardCaps& caps() { return kCaps; }

const SignalPins& signalPins() { return kSignalPins; }

// BEGIN pin rules (verbatim move, see the file header; no other string literal in this block)
const char* outputPinRefusal(int pin) {
  if (pin < 0 || pin > 48) {
    return "out of range (0..48)";
  }
  // GPIO 22..25 do not exist on ESP32-S3.
  if (pin >= 22 && pin <= 25) {
    return "not present on ESP32-S3";
  }
  // GPIO 26..32 are reserved for SPI flash / PSRAM on N4R8 modules.
  if (pin >= 26 && pin <= 32) {
    return "reserved for flash/PSRAM on N4R8";
  }
  // Strapping pins — reject to avoid boot mode / JTAG conflicts.
  if (pin == 0 || pin == 3 || pin == 45 || pin == 46) {
    return "is a strapping pin (reject)";
  }
  // Board-reserved set for JC4827W543:
  //   LCD QSPI: 45, 47, 21, 48, 40, 39
  //   Backlight: 1
  //   Touch (GT911): 8, 4, 3, 38
  //   SD card: 10, 11, 12, 13
  //   I2S audio: 42, 2, 41
  switch (pin) {
  case 45:
  case 47:
  case 21:
  case 48:
  case 40:
  case 39:
    return "reserved for LCD QSPI";
  case 1:
    return "reserved for LCD backlight";
  case 8:
  case 4:
  case 38:
    return "reserved for GT911 touch";
  case 10:
  case 11:
  case 12:
  case 13:
    return "reserved for SD card";
  case 42:
  case 2:
  case 41:
    return "reserved for I2S audio";
  default:
    break;
  }
  return nullptr;
}
// END pin rules

}  // namespace board
