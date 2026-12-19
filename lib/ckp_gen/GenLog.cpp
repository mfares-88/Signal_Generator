// GenLog.cpp - see GenLog.h (cycle 15, plan 15 D13).
#include "GenLog.h"

#include <stdarg.h>
#include <stdio.h>

namespace {
constexpr size_t kGenLogBufBytes = 128;  // longest generator line is under 80 characters
}  // namespace

size_t genLog(ports::ILog* sink, const char* fmt, ...) {
  if (sink == nullptr) {
    return 0;
  }
  char buf[kGenLogBufBytes];
  va_list ap;
  va_start(ap, fmt);
  const int n = vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  if (n <= 0) {
    return 0;
  }
  const size_t len = ((size_t)n < sizeof buf) ? (size_t)n : sizeof buf - 1;
  sink->write(buf, len);
  return len;
}
