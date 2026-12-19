// core/link_ws/Ws.h - the WebSocket server side of the link (cycle 20, plan 20 sections 6.5, 6.6, D-L3, D-L4).
// RFC 6455 as far as one NDJSON object per text message needs it. No allocation: the caller lends the
// message buffer. Text frames only; the client must mask; control frames are answered by the caller.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace ws {

// ---- opening handshake ----------------------------------------------------------------------------
// `request` is the whole HTTP head including the closing blank line (at most 1,024 bytes). Writes the
// complete HTTP response and returns its length (0 when cap is too small). http_status: 101 (accepted),
// 400 (malformed upgrade, head over 1,024 bytes), 403 (Origin refused), 404 (another path).
// Origin: absent, http://127.0.0.1[:port] and http://localhost[:port] are accepted; "null", an empty
// value and everything else are refused, and a second Origin header cannot hide a refused one.
size_t handshakeReply(const char* request, size_t n, char* out, size_t cap, int* http_status);

// ---- frames from the client -----------------------------------------------------------------------
enum class Feed : uint8_t {
  NeedMore,   // all input consumed, nothing to report
  Text,       // one message in (*text, *text_len), without a trailing "\n" or "\r\n"; valid until the next feed()
  Close,      // the client closed; d->close_code is its code (1005 when none): echo it and close
  Ping,       // answer with framePong(*text, *text_len); the payload is valid until the next feed()
  Bad,        // protocol error: send frameClose(d->close_code) (1002 or 1003) and close
  TooBig      // message over the buffer: send frameClose(1009) and close
};

struct Decoder {
  uint8_t* buf;         // lent message buffer
  uint32_t cap;         // its size: the largest message (max_line)
  uint32_t len;         // bytes of the message in buf
  uint32_t remaining;   // payload bytes of the current frame still to come
  uint16_t close_code;
  uint8_t state;        // private from here on
  uint8_t hlen;
  uint8_t hdr[14];
  uint8_t opcode;
  uint8_t fin;
  uint8_t mask[4];
  uint8_t mask_pos;
  uint8_t msg_open;     // a fragmented text message is in progress
  uint8_t reset_pending;
  uint8_t ctl_n;
  uint8_t ctl[125];
};

void decoderInit(Decoder* d, uint8_t* buf, size_t cap);

// Consumes input until an event. *used is the number of bytes taken (it is less than n after an event:
// call again with the rest). After Bad or TooBig the decoder stays failed.
Feed feed(Decoder* d, const uint8_t* in, size_t n, size_t* used, const char** text, size_t* text_len);

// ---- frames to the client (unmasked, FIN set). Each returns the bytes written, 0 if cap is too small ----
size_t frameText(const char* text, size_t n, uint8_t* out, size_t cap);
size_t frameClose(uint16_t code, uint8_t* out, size_t cap);
size_t framePong(const char* payload, size_t n, uint8_t* out, size_t cap);   // n <= 125

}  // namespace ws
