// ports/ILog.h — text log sink (cycle 15, plan 15 §6.5). Task context only: never call
// write() from an ISR. The bytes are written as given; no prefix, no line end is added.
#pragma once
#include <stddef.h>

namespace ports {

struct ILog {
  virtual void write(const char* bytes, size_t n) = 0;

 protected:
  ~ILog() = default;
};

}  // namespace ports
