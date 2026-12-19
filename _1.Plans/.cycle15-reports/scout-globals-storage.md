# Cycle 15 scout: globals, storage split, board knowledge (Phase 1a prep)

Source: scout agent report, saved verbatim in substance by the orchestrator. graphify not installed; grep/read fallback. Line numbers from grep output; ISR/task columns from code reading.

## 1. Extern and global state (lib/ and src/)

Definitions: `lib/sweep_compression/NvsStore.cpp:21-28` (NVS mirror), `src/main.cpp:110` (`gCtrlQ`), `src/main.cpp:147` (`g_dsl_error`), `src/main.cpp:382` (`g_loopback_error`).

| Global | Type | Declared | Defined | Readers / writers | Context |
|---|---|---|---|---|---|
| `g_pattern_key[]` | char[PATTERN_KEY_BUFLEN] | NvsStore.h:142 | NvsStore.cpp:21 | W: NvsStore.cpp:413-417; main.cpp:575, 640, 667, 1081. R: NvsStore.cpp:442, 448; main.cpp:1072-1073; serial_cli.cpp:62 (extern) | Task |
| `g_rpm` | uint32_t | NvsStore.h:143 | NvsStore.cpp:22 | W: NvsStore.cpp:421; main.cpp:540. R: main.cpp:450, 897, 937 (wlBaseRpm), 1070; serial_cli.cpp:63, 286 | Task; also wifi-link callback |
| `g_invert_mask` | uint8_t | NvsStore.h:144 | NvsStore.cpp:23 | W: NvsStore.cpp:424; main.cpp:618. R: NvsStore.cpp:442, 449; main.cpp:1106 | Task |
| `g_sweep_low_rpm` | uint16_t | NvsStore.h:146 | NvsStore.cpp:25 | W: NvsStore.cpp:430, 435; main.cpp:755. R: NvsStore.cpp:442, 451; main.cpp:1096 | Task |
| `g_sweep_high_rpm` | uint16_t | NvsStore.h:147 | NvsStore.cpp:26 | W: NvsStore.cpp:431, 436; main.cpp:756. R: NvsStore.cpp:443, 451; main.cpp:1097 | Task |
| `g_sweep_mode` | uint8_t | NvsStore.h:148 | NvsStore.cpp:27 | W: NvsStore.cpp:432, 437; main.cpp:757. R: main.cpp:451, 482, 1098 | Task |
| `g_sweep_interval_us` | uint32_t | NvsStore.h:149 | NvsStore.cpp:28 | W: NvsStore.cpp:433, 438; main.cpp:758. R: NvsStore.cpp:444, 451; main.cpp:1099 | Task |
| `s_pending_rpm` | volatile uint32_t (static) | — | NvsStore.cpp:94 | W: :342; R: :351, 361 | Debounced RPM save; crosses tasks |
| `gCtrlQ` | QueueHandle_t | ctrl_msg.h:64 | main.cpp:110 (created :1058) | Producers: UI, CLI (serial_cli.cpp:28-51,129,155-160,331,345), wifi; `sendCtrl` main.cpp:197-201. Consumer: main loop main.cpp:530 | Queue, 16 slots |
| `g_dsl_error[128]` | volatile char | ui_lvgl.cpp:224 extern | main.cpp:147 (mux :148) | W: main.cpp:186-193 under portMUX. R: main.cpp:955 (wlDslError); ui_lvgl.cpp | DSL compile task; read by UI timer and wifi |
| `g_loopback_error[96]` | volatile char | — | main.cpp:382 | W: main.cpp:904-907. R: LVGL timer (reader not confirmed) | main loop → LVGL timer |
| `ui_get_active_pattern_for_wave()` | extern "C" fn | ui_lvgl.cpp:1859 | main.cpp:153 | back-edge src→lib | |
| `ui_get_edge_counter()` | extern "C" fn | ui_lvgl.cpp:1874 | main.cpp:156 | back-edge src→lib | |

ISR touch: `TableCkpGenerator.cpp:758` (`dedic_gpio_bundle_write`); ISR reads playback buffer and `_bundle` only, none of the globals.

## 2. lib/sweep_compression/

| File | Role | Public API | Depends on |
|---|---|---|---|
| `SweepCompression.h/.cpp` | Sweep engine | `SweepMode` (h:25), `SweepConfig` (h:32), `sweepInit(IGenerator*)` (h:45), `sweepSet` (h:49), `sweepSetBaseRpm` (h:56) | `IGenerator`; FreeRTOS; esp_timer; Arduino |
| `NvsStore.h/.cpp` | Storage (NVS `siggen`); owns the globals and `s_pending_rpm`; Serial logs | set/get PatternKey, Rpm, InvertMask, Sweep; begin; globals h:142-149 | NvsSchema.h; nvs; Arduino |
| `NvsSchema.h` | Storage schema | `Action`, `VersionRead`, `SettleResult` | stdint only |
| `PatternStorage.h/.cpp` | Storage, LittleFS DSL + compiled cache | saveDsl, loadDsl, saveCompiledCache, loadCompiledCache, deletePattern | LittleFS, heap_caps, mbedtls sha256; `SIGGEN_USE_LITTLEFS` |
| `LittleFSInit.h/.cpp` | Storage mount + smoke test | `initLittleFS()`, `littleFsSmokeTest()` | LittleFS, Arduino; Serial |

Split = file move: `SweepCompression.*` → sweep; the other four → storage.

## 3. Board knowledge outside a board file

`boards/` holds only `boards/esp32-s3-n4r8.json` (PlatformIO build data, no GPIO).

| Location | What |
|---|---|
| `TableCkpGenerator.cpp:37-87` | `isValidEsp32S3OutputPin()`: chip ranges + JC4827W543 reserved sets (LCD 45,47,21,48,40,39; BL 1; GT911 8,4,38; SD 10-13; I2S 42,2,41), each with Serial.printf |
| `TableCkpGenerator.cpp:153-163` | validates crank/cam1/cam2 pins in `begin()` |
| `TableCkpGenerator.cpp:197-234` | gpio_config, drive cap, dedic_gpio bundle |
| `ui_lvgl.cpp:13,22-23,55-82` | SIGGEN_HAS_DISPLAY; PINS_JC4827W543.h; TAMC_GT911; touch pins |
| `EdgePulseCapture.cpp:6-14` | raw GPIO_IN_REG / GPIO_IN1_REG |
| `main.cpp:41,64,150,963` | SIGGEN_HAS_DISPLAY / SIGGEN_BACKEND_TABLE |

## 4. Serial/log calls

TableCkpGenerator.cpp ~27; NvsStore.cpp ~20; LittleFSInit.cpp 7; SweepCompression.cpp none found; ckp_capture 0 (snprintf into `s_loopback_msg` CaptureRecorder.cpp:222 → `g_loopback_error`); patterns 0.

## 5. `_last_error`

`TableCkpGenerator.h:213` `mutable GenError _last_error`; `lastError()` h:120 (virtual, CkpGenerator.h:92). ~45 writers in task context (begin, apply, start/stop); ISR does not write. Readers: main.cpp:326, 549, 597-598, 609-610. Scout view: single writer task in practice, but not guaranteed (cycle-14 FU-10 says two tasks write it — architect to resolve).

## 6. Framework includes

Platform-bound: TableCkpGenerator.*, CaptureRecorder.cpp, EdgePulseCapture.cpp, SweepCompression.cpp, NvsStore.cpp, PatternStorage.cpp, LittleFSInit.cpp, ui_lvgl/*, wifi_link.cpp/wifi_creds.cpp.
Portable candidates: CkpGenerator.h, SlotPeriod.h, StallDetect.h, PatternRef.h, NvsSchema.h, the four storage/sweep headers (except NvsStore.h globals), lib/dsl Lexer/Parser/Validator (Dsl.h `!defined(ARDUINO)` gate; Compiler.cpp:51 `__has_include`), lib/patterns (verify), cmd_dispatch.* (verify).

## 7. core/ and purity

core/: sig_model (Angle.h, EdgeEvent.h, Profile.*, Status.h), sig_codec (Crc32.*, Record.*), sig_compile (Compile.*, Events.*).
`test/check_core_purity.py`: :18 `ALLOWED_DIRS = {sig_model, sig_compile, sig_codec}` (new subdir must be added); :19 allowed system includes stdint.h, stddef.h, string.h, type_traits, algorithm; :21 FRAME_LIMIT 512; :27-30 banned prefixes (ESP_, esp_, lv_, CONFIG_, BOARD_, gpio_, Arduino, freertos, IRAM_ATTR, …); :31-38 banned words (malloc, new, delete, printf, float, double, **virtual**, throw, **mutable**, asm …); :40 std::vector/string/function/map; :42-45 float literals; :47,57-58 namespace-scope `inline`/`extern` banned.
Note: `virtual` is banned in core/ — ports with virtual interfaces must live in `ports/`, not core/, or the architect must address it.
Manifest: `name | flags | sources`, e.g. `test_sig_model | -O2 -Icore | test/test_sig_model.cpp core/sig_model/Profile.cpp`.

## Gaps

ISR trace partial; `g_loopback_error` reader unconfirmed; wifi_link portability unverified; read NvsStore.h:19-30 (mirror design) before the port.
