// test/reference/ref_world.h - drives the frozen serial_cli.cpp and cmd_dispatch.cpp (1659031)
// against a scripted Serial, a virtual clock, a fake queue and an in-memory store.
#pragma once
#include "run_types.h"

namespace refw {

// Runs the byte schedule through serialCliPoll() until the input is used up, the next byte is
// later than sc.stop_ms, or the next byte is readable but was not read.
rt::Result runSerial(const rt::Scenario& sc);
// Runs one NDJSON line through cmd_dispatch().
rt::Result runJson(const rt::Scenario& sc, const char* line);

}  // namespace refw
