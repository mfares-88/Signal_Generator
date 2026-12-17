// boards/waveshare_p4_10in/board_waveshare_p4_10in.cpp - the board file of the Waveshare
// ESP32-P4-WIFI6-Touch-LCD-10.1 (ESP32-P4 chip rev v1.3, 32 MB flash, 32 MB PSRAM) (cycle 21,
// plan 21 §6.3, contract ports/board.h).
//
// This file holds this board's capabilities, signal pins and reserved-pin rules. The display,
// backlight, touch and rotation code (the ports/board.h UI runtime group) is in
// display_waveshare_p4_10in.cpp. Exactly one board component is built into an image
// (idf/CMakeLists.txt, -D SG_BOARD); no macro selects a board.
//
// Every number below is a GPIO number (the chip's), never a header pin number. The 40-pin header
// position of each signal pin is given beside it (_1.Plans/ref/waveshare-p4-10.1-header.md, the
// user's header drawing, confirmed 2026-12-17). The reserved groups are those of master plan
// §4.4 (official schematic, PCB Rev1.3).
//
// display_diag_mm: 257 mm is assumption A7 of plan 21 (10.1", 16:10). It only selects the UI
// class (>= 170 = Expanded).
//
// Until the user has passed rows U21.1-U21.3 this file is owned by platform-esp; afterwards it is
// a locked area (AGENTS.md §4).
//
// Plain C++: no framework include, so the native test (test/test_board_waveshare_p4_10in.cpp)
// compiles this file unchanged.

#include "board.h"

namespace board {

namespace {

const BoardCaps kCaps = {
    "waveshare_p4_10in",  // name
    3,                    // signal_outputs: crank, cam1, cam2 in one bundle
    1,                    // capture_inputs
    1280,                 // display_width (landscape, rotation 90 or 270 of the 800x1280 panel)
    800,                  // display_height
    257,                  // display_diag_mm: 10.1" 16:10 panel (assumption A7)
};

const SignalPins kSignalPins = {
    28,  // ckp_out:    GPIO28 (header pin 26)
    29,  // cam1_out:   GPIO29 (header pin 22)
    30,  // cam2_out:   GPIO30 (header pin 20)
    31,  // capture_in: GPIO31 (header pin 18)
};

}  // namespace

const BoardCaps& caps() { return kCaps; }

const SignalPins& signalPins() { return kSignalPins; }

// Plan 21 §6.3: nullptr only for the three signal outputs; every other GPIO 0..54 has a reason.
const char* outputPinRefusal(int pin) {
  if (pin < 0 || pin > 54) {
    return "out of range (0..54)";
  }
  switch (pin) {
  case 28:  // GPIO28 (header pin 26) Hall CKP
  case 29:  // GPIO29 (header pin 22) Hall CMP1
  case 30:  // GPIO30 (header pin 20) Hall CMP2
    return nullptr;
  case 31:  // GPIO31 (header pin 18)
    return "reserved for capture input";
  case 32:  // GPIO32 (header pin 9)
    return "reserved for ISR debug";
  case 49:  // GPIO49 (header pin 10) VR CKP +
  case 50:  // GPIO50 (header pin 8)  VR CKP -
  case 51:  // GPIO51 (header pin 6)  VR CMP +
  case 52:  // GPIO52 (header pin 4)  VR CMP -
    return "reserved for VR outputs";
  case 26:  // backlight PWM
  case 27:  // LCD reset
  case 23:
  case 33:
    return "reserved for the display";
  case 7:   // I2C SDA
  case 8:   // I2C SCL
    return "reserved for touch I2C";
  case 14:
  case 15:
  case 16:
  case 17:
  case 18:
  case 19:
  case 54:
  case 6:
    return "reserved for the ESP32-C6 link";
  case 9:
  case 10:
  case 11:
  case 12:
  case 13:
  case 53:
    return "reserved for audio";
  case 39:
  case 40:
  case 41:
  case 42:
  case 43:
  case 44:
  case 45:
    return "reserved for the SD card";
  case 0:
  case 1:
    return "reserved for the 32 kHz crystal";
  case 20:
    return "reserved for battery sense";
  case 24:
  case 25:
    return "reserved for USB";
  case 34:
  case 35:
  case 36:
  case 37:  // UART0 TX (header pin 33)
  case 38:  // UART0 RX (header pin 31)
    return "is a strapping or console pin (reject)";
  case 2:
  case 3:
  case 4:
  case 5:
  case 21:
  case 22:
  case 46:
  case 47:
  case 48:
    return "spare header pin, not a signal output";
  default:
    break;
  }
  return "out of range (0..54)";  // not reached: every pin 0..54 has a case above
}

}  // namespace board
