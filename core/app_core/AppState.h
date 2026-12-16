// core/app_core/AppState.h — what tasks other than the owner may read (cycle 15, plan 15 §6.2).
// Both structs are plain data, copied whole. Only the owner (the manager task) changes them.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace app {

constexpr size_t kKeyBufLen        = 64;    // = NvsStore::PATTERN_KEY_BUFLEN = PatternStorage::KEY_BUFLEN
constexpr size_t kDslErrorLen      = 128;
constexpr size_t kLoopbackErrorLen = 96;

struct AppState {
  uint32_t generation;         // +1 at every commit by the owner
  uint32_t base_rpm;           // operator RPM after clamping
  uint32_t sweep_interval_us;
  uint32_t stall_count;
  uint32_t drop_count;         // filled in when the snapshot is read
  uint32_t notes_generation;   // AppNotes.generation at the time of the snapshot
  uint16_t sweep_low_rpm;
  uint16_t sweep_high_rpm;
  uint16_t pattern_degrees;    // 0 when has_pattern == 0
  uint8_t  sweep_mode;
  uint8_t  running;            // 0 or 1
  uint8_t  inverted;           // 0 or 1 (bit 0 of invert_mask as the engine reports it)
  uint8_t  invert_mask;
  uint8_t  channel_mask;       // 0x01 when has_pattern == 0
  uint8_t  has_pattern;        // 0 or 1
  char     pattern_key[kKeyBufLen];   // "" when has_pattern == 0 or the pattern has no key
};

struct AppNotes {
  uint32_t generation;         // +1 at every change of either text
  char     dsl_error[kDslErrorLen];            // "" = no error
  char     loopback_error[kLoopbackErrorLen];  // "" = no error
};

// Values read from the engine and the sweep without the state mutex (each is one aligned word).
struct Live { uint32_t rpm_now; uint32_t cycle_us; uint16_t edge; };
// The table the engine plays. seq changes whenever the owner publishes a table and is never 0.
struct TableInfo { uint32_t seq; uint16_t slot_count; uint16_t degrees; uint8_t channel_mask;
                   uint8_t valid; };   // valid == 0: no table published yet (seq == 0)
// seq + 1, skipping 0.
uint32_t tableSeqNext(uint32_t seq);

// All fields zero, channel_mask = 0x01.
void stateInit(AppState* s);
// key == nullptr is stored as "". A key of kKeyBufLen or more characters is cut to kKeyBufLen-1.
void stateSetPattern(AppState* s, const char* key, uint16_t degrees, uint8_t channel_mask);
// has_pattern = 0, pattern_key = "", pattern_degrees = 0, channel_mask = 0x01.
void stateClearPattern(AppState* s);
// invert_mask = mask, inverted = mask & 1.
void stateSetInvert(AppState* s, uint8_t mask);
// generation = generation + 1 (wraps).
void stateCommit(AppState* s);

void notesInit(AppNotes* n);
// msg nullptr or "" clears the text. Longer texts are cut to cap-1. generation + 1 on every call.
void notesSetDslError(AppNotes* n, const char* msg);
// Stores msg cut to cap-1; a nullptr or "" msg leaves the text unchanged (today's sticky rule).
// generation + 1 only when the stored text changed.
void notesSetLoopbackError(AppNotes* n, const char* msg);

}  // namespace app
