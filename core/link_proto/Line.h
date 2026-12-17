// core/link_proto/Line.h - a byte stream into protocol lines, with the max_line rule (cycle 20, plan 20 section 6.5).
// TCP: a line is the bytes up to "\n"; "\r" is ignored; an empty line is nothing. A line longer than
// kMaxLine bytes is dropped up to its "\n" and reported once as Overflow (the session answers BAD_FRAME
// without id); the next line is read normally. No allocation: the caller lends the buffer.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace linkp {

constexpr size_t kMaxLine = 2048;    // bytes of a line without its "\n" (protocol 2, advertised in caps)

enum class LineEv : uint8_t { None, Line, Overflow };

struct LineAsm {
  char* buf;        // lent, at least kMaxLine + 1 bytes
  uint32_t cap;
  uint32_t len;
  uint8_t dropping;
  uint8_t done;     // the last call returned Line: the buffer is reused at the next call
};

void lineInit(LineAsm* a, char* buf, size_t cap);

// Consumes input up to the first event. *used is the number of bytes taken. Line: *line and *line_len
// describe the NUL-terminated text, valid until the next call. Call again with the rest of the input.
LineEv lineFeed(LineAsm* a, const uint8_t* in, size_t n, size_t* used, const char** line, size_t* line_len);

}  // namespace linkp
