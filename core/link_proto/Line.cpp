// core/link_proto/Line.cpp - see Line.h.
#include "link_proto/Line.h"

namespace linkp {

void lineInit(LineAsm* a, char* buf, size_t cap) {
  a->buf = buf;
  a->cap = uint32_t(cap);
  a->len = 0;
  a->dropping = 0;
  a->done = 0;
}

LineEv lineFeed(LineAsm* a, const uint8_t* in, size_t n, size_t* used, const char** line, size_t* line_len) {
  *line = nullptr;
  *line_len = 0;
  if (a->done) {
    a->done = 0;
    a->len = 0;
  }
  size_t i = 0;
  while (i < n) {
    const uint8_t c = in[i++];
    if (c == '\r') continue;
    if (c == '\n') {
      if (a->dropping) {
        a->dropping = 0;
        a->len = 0;
        *used = i;
        return LineEv::Overflow;
      }
      if (a->len == 0) continue;
      a->buf[a->len] = 0;
      *line = a->buf;
      *line_len = a->len;
      a->done = 1;
      *used = i;
      return LineEv::Line;
    }
    if (a->dropping) continue;
    if (a->len >= kMaxLine || a->len + 1 >= a->cap) {
      a->dropping = 1;
      a->len = 0;
      continue;
    }
    a->buf[a->len++] = char(c);
  }
  *used = i;
  return LineEv::None;
}

}  // namespace linkp
