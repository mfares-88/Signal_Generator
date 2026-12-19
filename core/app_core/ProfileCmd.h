// core/app_core/ProfileCmd.h - the profile library as the executor sees it (cycle 20, plan 20 §6.3).
// ProfilePut, ProfileGet, ProfileDelete, ProfileApply and PhaseSet are call-only commands: u.prof
// points at a ProfileCall that the caller owns and lends for the call. A build without ProfileOps
// answers every one of them with CallStatus::Unsupported and ProfErr::Unsupported (§6.1 rule 5).
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "app_core/Command.h"

namespace app {

enum class ProfErr : uint8_t { None = 0, BadRecord, TooLarge, BadKey, NotFound, StoreFull, StoreIo,
                               StoreDamaged, Compile, PeriodTooShort, NoProfile, BadArgs, Unsupported,
                               TooManyEvents, Busy, PlayerLimit };   // rev 3: Busy, PlayerLimit appended

struct ProfileCall {
  // in
  const uint8_t* rec;      uint16_t rec_len;   // Put, Apply (scratch); nullptr / 0 otherwise
  const char*    key;                          // Get, Delete, Apply (stored); nullptr otherwise
  uint8_t*       dst;      uint16_t dst_cap;   // Get: where the record goes
  uint8_t        channel;  uint16_t units;     // PhaseSet: channel 0..2; the phase, absolute, 0..65535
  // out
  ProfErr  err;
  uint8_t  sig_status;                         // sig::Status of the failing step, 0 when none
  uint16_t out_len;                            // Get: record bytes
  uint32_t crc;                                // record CRC (Put, Get, Apply)
  uint32_t ecrc;                               // CRC of what is played now (Apply, PhaseSet)
  uint32_t events;         uint16_t cycle_deg; // Apply, PhaseSet
  uint16_t phase[3];                           // Apply, PhaseSet: the three channel phases now
  uint16_t slots, q_units;                     // rev 3, Apply, PhaseSet: table player raster (0 / 1: events player)
  uint32_t store_gen;                          // store generation after the call
  char     out_key[64];                        // the record's key (Put, Apply)
};

// What is applied now; read without a Command (like the lists).
struct ProfileStatus { uint8_t applied; uint8_t scratch; char key[64]; uint32_t crc, ecrc, events;
                       uint16_t cycle_deg; uint16_t phase[3];
                       uint8_t player; uint16_t slots, q_units; };   // rev 3: player 0 events, 1 table

// The profile side of the executor. Null pointers: this build has no profile library.
struct ProfileOps { void* ctx; void (*exec)(void* ctx, CmdType type, ProfileCall* call); };

}  // namespace app
