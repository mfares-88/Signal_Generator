// ports/board.h — the board contract (cycle 15, plan 15 §6.5). Exactly one board file is
// compiled into an image and defines these functions. No macro selects a board.
#pragma once
#include <stdint.h>

namespace board {

struct BoardCaps {
  const char* name;            // "jc4827w543"
  uint8_t     signal_outputs;  // Hall outputs in one bundle: 3 (crank, cam1, cam2)
  uint8_t     capture_inputs;  // 1
  uint16_t    display_width;   // 480; 0 = no display
  uint16_t    display_height;  // 272
};

struct SignalPins {
  int8_t ckp_out;
  int8_t cam1_out;
  int8_t cam2_out;
  int8_t capture_in;
};

const BoardCaps&  caps();
const SignalPins& signalPins();
// May `pin` be driven as a signal output on this board? nullptr: yes. Otherwise a static text,
// owned by the board file, that says why not (it follows "pin <n> " in a log line).
const char*       outputPinRefusal(int pin);

}  // namespace board
