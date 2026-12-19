# G9 refuter — concurrency/ISR/memory lens (partial: turn limit)
No blocker/major.
- minor (NEW, plausible): Executor.cpp:551-584 + main.cpp:52-55,209-219 — manager task (prio 3, core 1) runs execTick every 100 ms while execBoot runs in setup (prio 1, core 1); a health event during boot makes tick publishState() read x.active/x.has_active mid-assignment (:564-565) → transient wrong key/degrees in AppState. x.running has two non-volatile writers (boot :581, tick :521). Plan A16 and the main.cpp:52-54 comment ignore execTick.
- minor (pre-existing): main.cpp:235-240 — setup reads gExec unlocked after wifiLinkInit; a WiFi command in that window can be overwritten in the UI by stale values (same as B5 1174-1179).
- minor (pre-existing): SelectNamed with capture-ring key pointer queued behind a 5th CaptureStop plays the old table under the new name; new capture registration refused as duplicate (identical at HEAD).
Clean: generator clock not used in ISR; table lifetime (engine copies to playback buffer; publish before drop); readActiveTable under mutex; WAVE seq; text ownership all paths; commitState; saved list; UI pending lock ordering; touch flag single task; NvsStore setPorts first; stack log buffers; app_bus call/live source.
Not covered: wifi_link internals, sweep task vs apply, LittleFSInit diff, PulseEngineAdapter.h, manager stack margin (hardware: STAT stk).
