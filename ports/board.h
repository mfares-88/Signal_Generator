// ports/board.h — the board contract (cycle 15, plan 15 §6.5). Exactly one board file is
// compiled into an image and defines these functions. No macro selects a board.
#pragma once
#include <stddef.h>   // size_t
#include <stdint.h>

namespace board {

struct BoardCaps {
  const char* name;            // "jc4827w543"
  uint8_t     signal_outputs;  // Hall outputs in one bundle: 3 (crank, cam1, cam2)
  uint8_t     capture_inputs;  // 1
  uint16_t    display_width;   // 480; 0 = no display
  uint16_t    display_height;  // 272
  uint16_t    display_diag_mm; // physical diagonal of the active area; 0 = no display
};

enum class PixelMem : uint8_t { Internal = 0, Any = 1, External = 2 };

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

// ---- UI runtime group (cycle 16, plan 16 §6.1). Called from the UI task only. ----
// Starts the graphics library on this board: library init, tick source, one display with its
// draw buffers, rotation and flush path, one pointer input device. On success the library's
// default display has the resolution the UI runs in (rotation already applied; it equals
// caps().display_width x display_height) and pointer coordinates are reported in that same
// orientation. False: no display; the graphics library must not be used.
// On a board whose display port runs its own graphics task, a true return leaves that task
// excluded (as if uiRuntimeLock were held by the caller); the first uiRuntimePump() ends the
// exclusion. The caller builds its screens in between. Start, that screen build and every later
// uiRuntimePump() are called from one task.
bool  uiRuntimeStart();
// Runs the graphics library's timers once when this board pumps them from the caller's task.
// Returns at once on a board whose display port runs its own graphics task.
void  uiRuntimePump();
// Exclusion against the board's graphics task, for graphics calls made by the UI task.
// Always true, and free, on a board without such a task. False: not obtained in timeout_ms.
// timeout_ms 0: one attempt; a board may wait up to one scheduler tick for it (1 ms on the P4).
bool  uiRuntimeLock(uint32_t timeout_ms);
void  uiRuntimeUnlock();
// Pointer filter hint. true: report every move (drag-to-pan). false: the board may hold
// sub-threshold moves (steadier arcs). A board without a move filter ignores it.
void  touchFineMoves(bool on);
// Pixel memory. nullptr: not available in that region. pixelFree(nullptr) is allowed.
void* pixelAlloc(size_t bytes, PixelMem where);
void  pixelFree(void* p);

}  // namespace board
