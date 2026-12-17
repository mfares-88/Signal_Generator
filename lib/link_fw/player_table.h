// lib/link_fw/player_table.h - the board's profile player: the table engine at a 1-degree raster
// (cycle 20, plan 20 §20.3.6, D-L21, gate FW3).
//
// app_profile rasters a profile into the idle one of two 720-byte tables (sig::eventsToTable, one slot per
// degree: 360 slots, 720 with a camshaft channel) and hands it to playTable(), which makes it the active
// pattern through the executor's one engine apply (app::execPlayTable). The engine copies the table into
// its own internal playback buffer with the timer stopped, so the lent tables are read only during that
// call; the bus readers that show the active table read them afterwards, which is why app_profile writes
// only the idle one. The pattern key is shown and reported but never saved as the boot pattern (the
// executor's PlayTable path calls neither storeKey nor SettingsOps::setPatternKey).
//
// Tasks: playerTableBind from setup() only, before the manager task starts. The Player's playTable and
// running run in the manager task only (app_profile is called by the bus owner). The Player's `active` is
// also reached from the link task (profile.status -> app_profile::status), so it never reads the executor:
// it reads the flag the owner publishes with playerTablePublish (G-R2 races F-R1). playerTableBound may be
// read by any task after setup() (the link task's caps): it is written once, before the tasks that read it
// are created.
#pragma once
#include <stdint.h>

#include "app_core/Engine.h"
#include "app_core/Executor.h"
#include "app_core/ProfileCmd.h"
#include "app_profile/AppProfile.h"

namespace link_fw {

constexpr uint16_t kPlayerSlots360 = 360;     // D-L21: one slot per degree
constexpr uint16_t kPlayerTableBytes = 720;   // the largest table: a 720-degree cycle

// Binds the player to the executor and its port table (both static in the composition root, valid for the
// life of the image). Returns the app_profile::Player to put in link_fw::StoreFwConfig: play = null,
// running bound (D-L22), and with `engine_ok` slots_per_360 = 360, playTable and active bound. Without
// `engine_ok` (the generator did not start) there is no player: apply and phase.set answer Unsupported and
// caps advertise neither (the state of cut C-FW2). Once, from setup(); a later call returns the same player.
app_profile::Player playerTableBind(app::Exec* exec, const app::ExecPorts* ports, bool engine_ok);

// The owner publishes whether the last PlayTable is still the active pattern (app::execProfileActive), read
// by the Player's `active` on any task. Called by the bus owner after every command it runs and after
// every tick, and by setup() after the executor's boot block: whatever changed the executor's active
// pattern is published before the next command is taken and before the caller of that command is
// released. One aligned byte, release store / acquire load. Without a player: nothing to publish.
void playerTablePublish();

// True once playerTableBind has run with engine_ok: the source of WifiLinkTelemetry::profilePlay (caps.features
// profile_play and phase; the link also requires the store to be on).
bool playerTableBound();

// The engine's refusal as a profile error. PeriodTooShort is passed on (plan 20.3.6); a table the engine
// cannot take (BadSlotCount, BufferOverflow, NoTable) is PlayerLimit; an RPM the engine refuses is BadArgs;
// an engine that cannot play at all (NotInitialized, TimerFail, GpioFail, WrongCore) is Unsupported.
app::ProfErr profErrOfEngine(app::EngErr e);

}  // namespace link_fw
