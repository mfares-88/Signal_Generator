// lib/app_exec/ExecLog.h - LogId + LogArgs to bytes to ports::ILog (cycle 16, plan 16 §20.2, D14).
#pragma once
#include <stddef.h>

#include "ILog.h"
#include "app_core/Executor.h"

namespace app_exec {

constexpr size_t kLogLineCap = 256;   // D14; the longest line is STAT with a 63-character key
                                      // and every number at full width: 253 bytes
// Formats one event with the manager's format string. Stores at most cap - 1 bytes and a NUL;
// returns the bytes stored. 0: id is not an enumerator, or a line that needs a.health got
// nullptr (nothing is dereferenced). A nullptr text is formatted as "".
size_t execLogFormat(app::LogId id, const app::LogArgs& a, char* dst, size_t cap);
// LogOps::line. ctx = ports::ILog* (nullptr: the line is dropped). One kLogLineCap stack buffer,
// one sink->write(bytes, n) per line, no write when n == 0.
void execLogLine(void* ctx, app::LogId id, const app::LogArgs& a);
app::LogOps execLogOps(ports::ILog* sink);   // {sink, execLogLine}

}  // namespace app_exec
