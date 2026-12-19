# Cycle 15 plan refuter: board-independence (saved by orchestrator)

Result: 0 critical, 0 major, 5 minor. Layering holds: P5 (check_core_purity.py:212-222) resolves quoted includes against core root, so core cannot include ports; frozen Command/AppState/Dispatch headers carry no board facts; board.h/AppBus.h free functions reached only from platform/adapters; no framework header named board.h/ILog.h/AppBus.h to shadow.

- F1 minor — plan §6.5 `PinVerdict` enum: values are JC4827W543/S3-specific (LcdQspi, Backlight, Touch, SdCard, I2sAudio, FlashPsram). P4 reserved groups (crystal 0/1, battery 20, USB 24/25, console 37/38, SDIO-C6 14-19/54, LCD reset 27) have no value; plan declares only BoardCaps additive.
- F2 minor — plan §3 I3: check_core_purity.py has no integer-literal GPIO rule; `constexpr int kCapPin = 18;` in core passes. I3 names a checker that cannot detect it.
- F3 minor — plan §8.3 A3a.6 (I5): `constexpr int kCaptureIn = 18;` or `capRX.begin(18)` in main.cpp/lib passes; nothing enforces I5 outside boards/.
- F4 minor — src/main.cpp:1017-1029 banner comment matches both A3a.6 greps (lines 1021, 1026) and calls main.cpp macros the pin source of truth; plan does not tell G3a to reword it.
- F5 minor — D12/A3a.4/§6.10: the 27-literal order proof misses operator or case-grouping changes (`>`→`>=`, case moved between groups). Old `isValidEsp32S3OutputPin` is never executed; only oracle is a hand-written table.

Not findings: EdgePulseCapture.cpp register split (known exception I5); ui_lvgl touch pins via vendor macros (known exception); check_ports_purity.py keeps P7 minus `virtual`; core rules not loosened. Weak spot: P7 does not ban QueueHandle_t/BaseType_t/TickType_t (plausible only).
