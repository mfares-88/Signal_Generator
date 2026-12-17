// idf/main/bench.h - the bench image's lines from the main task (plan 21 §6.5, D18, R21-3).
// Compiled only with CONFIG_SG_BENCH (idf/main/CMakeLists.txt); app_main calls it only then.
// Main task only. Pin numbers come from board::signalPins(); this file holds none.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "IPulseEngine.h"
#include "ILog.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace bench {

// `[bench] reset reason=<n> name=<text>` once (R21-3: the ROM's own line is unreadable at 921,600).
void resetReason(ports::ILog* log);
// `[bench] pin ...` lines, once, before the generator begins (it reconfigures the outputs).
void pinTest(ports::ILog* log);

struct BeginMark {
  size_t free_internal;
  size_t free_psram;
};
BeginMark beforeBegin();
// `[bench] isr_data gen_internal=<0|1> psram_delta_begin=<bytes> free_internal_before_begin=<n>`.
void afterBegin(ports::ILog* log, const BeginMark& m, const void* generator);

// Starts the periodic lines (live 1 s, mem 10 s, interrupt map 5 s after this call).
void start(ports::ILog* log, ports::IPulseEngine* engine, TaskHandle_t manager);
// Once per main-loop pass, with that pass's duration; prints what is due.
void loopTick(uint32_t pass_ms);

}  // namespace bench
