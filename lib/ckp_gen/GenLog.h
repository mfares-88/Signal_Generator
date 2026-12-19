// GenLog.h - formatted text for the generator's log port (cycle 15, plan 15 D13).
//
// genLog() formats like snprintf into a 128-byte stack buffer (the text is cut at 127
// characters) and hands it to sink->write() in ONE call, so the bytes on the wire equal those
// of the single formatted print the generator used before. A null sink drops the text.
// Returns the number of bytes handed to the sink (0 when dropped or empty).
//
// Task context only, never from an ISR (ports/ILog.h). Not IRAM: the ISR never logs.
// Plain C++: no framework include, so the native test builds it unchanged.
#pragma once
#include <stddef.h>

#include "ILog.h"

size_t genLog(ports::ILog* sink, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
