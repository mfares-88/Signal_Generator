// core/app_core/Text.h — ASCII text helpers for the dispatcher (cycle 15, plan 15 §6.3).
// Replaces ctype.h, sscanf, strtol and snprintf, none of which core may include.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace app {

bool   isAlpha(uint8_t c);   // 'A'..'Z', 'a'..'z'
bool   isDigit(uint8_t c);   // '0'..'9'
bool   isSpace(uint8_t c);   // ' ', '\t', '\n', '\v', '\f', '\r'
char   toUpper(char c);      // 'a'..'z' only

// One "%u" field of sscanf on the 32-bit target (newlib strtoul, base 10; plan 15 F7).
// Skips isSpace. Optional '+' or '-'. One or more digits, else false.
// Value above 0xFFFFFFFF: the result is 0xFFFFFFFF, with either sign (no negation).
// Otherwise a '-' negates the value modulo 2^32. *end = first character not consumed.
bool   scanU32(const char* s, uint32_t* out, const char** end);
// "%7s"-style word: skips isSpace, copies up to cap-1 non-space characters, terminates.
// Returns the number of characters copied (0 = no word).
size_t scanWord(const char* s, char* dst, size_t cap);
// strtol(s, &end, 10) with a 32-bit long. Skips isSpace, optional sign, one or more digits,
// else false. Saturates at INT32_MAX / INT32_MIN.
bool   parseLong32(const char* s, int32_t* out);

// Bounded writer. Text that does not fit is cut; the buffer is always terminated.
struct Writer { char* buf; size_t cap; size_t len; };
void   wInit(Writer* w, char* buf, size_t cap);
void   wStr(Writer* w, const char* s);
void   wChar(Writer* w, char c);
void   wU32(Writer* w, uint32_t v);   // decimal, no padding
void   wI32(Writer* w, int32_t v);    // decimal, '-' for negatives, INT32_MIN correct

}  // namespace app
