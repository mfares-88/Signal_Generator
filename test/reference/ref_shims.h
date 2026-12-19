// test/reference/ref_shims.h - functions that the wrappers map over the C library for the frozen
// reference text only (plan 15 §6.10 "Numbers beyond 32 bits"). The host `long` is 64 bits; the
// target's is 32. These give the reference the target's arithmetic (plan 15 F7):
//   strtoul family (sscanf "%u"): above 0xFFFFFFFF -> 0xFFFFFFFF with either sign, no negation;
//                                 otherwise a '-' negates modulo 2^32.
//   strtol: saturates at INT32_MAX / INT32_MIN.
#pragma once
#include <stddef.h>

extern "C" {
void* ref_malloc(size_t n);
void  ref_free(void* p);
int   ref_sscanf(const char* s, const char* fmt, ...);
long  ref_strtol(const char* s, char** end, int base);
}
