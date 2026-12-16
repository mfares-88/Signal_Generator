// lib/wifi_link/cmd_dispatch.h - the WiFi control-frame transport (cycle 15, plan 15 §6.8).
//
// Transport-agnostic NDJSON control frames. The frame is parsed and executed by the one
// dispatcher in core/app_core/Dispatch.h (app::dispatchJson), which the serial CLI also uses for
// lines that start with '{'. This file only binds it to a reply sink: `void emit(const char*)`
// (the socket writer).
//
// Handles ONLY the §4.0 CONTROL frames:
//   rpm start stop invert selBuiltin selNamed loadDsl sweep
//   capStart capStop save
//   comp - removed in cycle 14; answered with an error ack
// LINK/QUERY frames (hello/list/provision/scan/forgetWifi) are handled by the caller
// (wifi_link.cpp), NOT here - except `list`, whose catalog enumeration lives here
// (cmd_emit_catalog) because it needs the PatternLibrary ordering that matches selBuiltin.
//
// `jsonLine` is one NUL-terminated NDJSON object (no trailing newline). `emit` receives complete
// frames to write to the client (each already includes its own trailing '\n'). Malformed frames
// get an ack error via emit.

#pragma once

// Run one control frame. Emits an `ack` (ok:true / ok:false+err) for every recognized frame.
// Unknown `t` is ignored here (the caller decides whether it is a link/query frame).
void cmd_dispatch(const char* jsonLine, void (*emit)(const char*));

// Emit the full pattern catalog as catBegin / pat... / catEnd frames (the `list` reply).
// Builtins are enumerated via builtinByIndex(i) so the emitted `i` matches what selBuiltin
// consumes; user rows have i=-1 and are selected by key.
void cmd_emit_catalog(void (*emit)(const char*));
