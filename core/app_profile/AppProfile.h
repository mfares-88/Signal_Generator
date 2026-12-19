// core/app_profile/AppProfile.h - the profile library behind app::ProfileOps (cycle 20, plan 20 sections 6.3, 6.6, 20.3.6).
// put, get, delete over a rec::PackStore; apply and phase.set compile the profile and hand the edge list
// to a Player; status says what is applied now. Plain data, no allocation, no static state: the owner
// of a State calls these functions from one task (the executor's owner; the link task only waits).
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "app_core/Executor.h"
#include "app_core/ProfileCmd.h"
#include "rec_store/PackStore.h"
#include "sig_model/EdgeEvent.h"
#include "sig_model/Profile.h"

namespace app_profile {

struct Player {
  void* ctx;
  // Plays the profile. `ev` is valid only during the call: a player copies what it keeps. A refusal is
  // returned (PeriodTooShort, PlayerLimit, ...) and leaves the previous profile playing.
  app::ProfErr (*play)(void* ctx, const sig::Profile& p, const sig::EdgeEvent* ev, size_t n, uint16_t cycle_deg);
  // True while the output runs. Null means never. While true, put and delete answer Busy (D-L22).
  bool (*running)(void* ctx);
  // 0: the player takes events (the simulator). 360: the board's table player, one slot per degree
  // (720 slots with a camshaft channel): replies carry slots and q_units, and two edges closer than one
  // slot answer PlayerLimit. The raster itself is the player's (gate G1b, FW3).
  uint16_t slots_per_360;
  // The board's table player (gate G1b). Used when slots_per_360 != 0 and this is not null; then `play` is
  // not called. The profile is rastered by sig::eventsToTable into the idle one of Config::tables and handed
  // over; the table stays valid until the next successful call. A refusal leaves the previous table playing
  // and is returned (PeriodTooShort, ...). A null `playTable` with slots_per_360 != 0 uses `play` (events).
  app::ProfErr (*playTable)(void* ctx, const app::PlayTable& t);
  // True while the last PlayTable is still the active pattern; another pattern selected makes it false and
  // nothing is applied (status, phase.set). Null means true.
  bool (*active)(void* ctx);
};

struct Config {
  rec::PackStore* store;
  Player player;
  uint8_t* rec;        uint16_t rec_cap;     // scratch, at least 1,247 bytes: a stored record is read here to be applied
  sig::EdgeEvent* ev;  size_t ev_cap;        // the device's one compile buffer (shared with the link's profile.compile)
  uint32_t events_max;                       // the largest edge list; more answers TooManyEvents
  uint8_t* tables[2];                        // two 720-byte tables lent by the composition root, for playTable; null: Unsupported
};

struct State {
  Config cfg;
  sig::Profile work;         // the profile being checked; becomes `applied` only after the player took it
  sig::Profile applied;
  uint8_t has_applied;
  uint8_t scratch;           // the applied profile came from a record sent with apply, not from the store
  uint32_t crc, ecrc, events;
  uint16_t cycle_deg;
  char key[64];
  uint8_t idle;              // index into cfg.tables of the table that is not playing
  char lent_key[2][64];      // the key lent to the table player: slot `idle` is written, the other one is live
};

void init(State* st, const Config& cfg);
// The commands ProfilePut, ProfileGet, ProfileDelete, ProfileApply and PhaseSet; any other type is BadArgs.
void exec(State* st, app::CmdType type, app::ProfileCall* call);
void status(const State* st, app::ProfileStatus* out);
// For the executor's ExecPorts::profile.
app::ProfileOps makeOps(State* st);

}  // namespace app_profile
