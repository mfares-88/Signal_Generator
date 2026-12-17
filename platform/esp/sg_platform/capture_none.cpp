// platform/esp/sg_platform/capture_none.cpp - lib/ckp_capture/CaptureRecorder.h without a capture
// input (plan 21 §6.4, D15). Was in the P4 build from gate B3 until gate B4; since B4 the build
// compiles lib/ckp_capture/CaptureRecorder.cpp instead. Kept for cut C-CAP (listed in sg_platform's
// CMakeLists.txt only when that cut is applied). Every function reports "nothing": no
// capture starts, no pattern is fetched, the loop-back validator is off and has no error.
#include "CaptureRecorder.h"

bool captureStart(uint8_t pin, uint16_t revolutions) {
  (void)pin;
  (void)revolutions;
  return false;
}

bool captureFetchPattern(PatternRef& out) {
  (void)out;
  return false;
}

void captureStop() {}

bool loopbackEnable(const PatternRef& expected, uint32_t tolerance_us) {
  (void)expected;
  (void)tolerance_us;
  return false;
}

void loopbackDisable() {}

bool captureLoopbackHasError() { return false; }

void captureLoopbackTick(uint32_t current_rpm) { (void)current_rpm; }

const char* captureLoopbackErrorMsg() { return ""; }
