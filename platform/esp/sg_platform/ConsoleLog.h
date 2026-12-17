// platform/esp/sg_platform/ConsoleLog.h - ports::ILog over the console UART (plan 21 §6.4, D4;
// the IDF twin of lib/log_serial/SerialLog.h). One write() is one consoleWrite(): the bytes as
// given, no prefix, no line end. Task context only; never from an ISR.
#pragma once

#include <stddef.h>

#include "ILog.h"
#include "console_uart.h"

class ConsoleLog final : public ports::ILog {
 public:
  void write(const char* bytes, size_t n) override { consoleWrite(bytes, n); }
};
