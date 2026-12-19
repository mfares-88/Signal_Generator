// core/app_core/NetExec.h - the owner's rules for the network commands (cycle 20, plan 20 §6.2).
// Executor.cpp only forwards the seven Track W types and the tick here. No log call and no UI
// error text in NetExec.cpp (D-W14): results reach the user through LinkState only.
#pragma once
#include "app_core/Command.h"
#include "app_core/Executor.h"
#include "app_core/Net.h"

namespace app {

// NetJoin, NetForget, NetApPassNew, NetApPassSet, NetScan, LinkReport, NetScanReport. Texts the
// command owns are wiped with secureZero and freed through p.owner.textFree on every path.
void netExecCommand(NetState* n, const ExecPorts& p, const Command& c);
// At every execTick: take and merge waiting reports, then end a request that has been busy for
// more than kNetBusyTimeoutMs.
void netExecTick(NetState* n, const ExecPorts& p);

}  // namespace app
