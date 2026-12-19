# 🏗️ ESP32-S3 Signal Generator — Architecture Overview

> **Dated note (2026-12-16, cycle 14):** Engine compression simulation was removed from the firmware in cycle 14 (`MSG_SET_COMPRESSION`, `comp_*` NVS keys, `CompressionTables.h`, serial `COMP`, WiFi `comp`, the UI row and panel). Serial `COMP` now answers `ERR COMP removed`, and NVS schema v3 erases the retired keys at boot. Lines below that mention compression are marked "removed in cycle 14". The Android compression screen is deferred (plan 14, FU-3). See `_2.Outcomes/14.SweepHardening-RemoveCompression_outcome.md`.

> **Dated note (2026-12-16, cycle 15):** The application contract moved to `core/app_core/` (`app::Command`, `app::AppState`, one dispatcher for serial text, legacy opcodes and NDJSON), the interfaces to the platform moved to `ports/`, and the JC4827W543 pin rules moved to `boards/jc4827w543/`. `lib/sweep_compression/` was split into `lib/storage/` and `lib/sweep/`. The `gCtrlQ` queue of `CtrlMsg` messages is replaced by `app_bus::submit()` and `app_bus::call()`; the manager task in `src/main.cpp` executes the commands. Where the text below still names an old file or message, the current name is given. See `_2.Outcomes/15.Phase1a-AppCore-Ports-StorageSplit_outcome.md`.

> **Audience:** Beginner programmer with basic C++ knowledge and no Android experience.
> This document walks you through the *entire* system — what each piece does, how they talk to each other, and where every file lives.

---

## 1. The Big Picture — What Does This Project Do?

This project is an **automotive crankshaft signal generator**. In real cars, the engine's crankshaft has a toothed wheel, and a sensor (called CKP — Crankshaft Position sensor) reads those teeth to tell the car's computer how fast the engine is spinning (RPM) and where the crankshaft is in its rotation.

This project **simulates** that signal electronically, so mechanics and engineers can test car ECUs (Engine Control Units) on a workbench without a running engine.

The system has **two halves** that work together:

| Half | What It Is | Language |
|------|-----------|----------|
| **ESP32 Firmware** | The brain on the physical board — generates the actual electrical signals | C++ |
| **Android App** | A phone companion — provides a big-screen remote control over WiFi | Kotlin |

---

## 2. Top-Level System Diagram

```mermaid
graph TB
    subgraph PHONE["📱 Android Phone"]
        APP["SignalGen Companion App<br/>(Kotlin / Jetpack Compose)"]
    end

    subgraph BOARD["🔌 ESP32-S3 Board (the hardware)"]
        subgraph CORE0["CPU Core 0"]
            WIFI["WiFi Link<br/>(TCP server)"]
            LVGL["Touchscreen UI<br/>(LVGL graphics)"]
        end

        subgraph CORE1["CPU Core 1"]
            MGR["Manager Task<br/>(command dispatcher)"]
            SWEEP["Sweep<br/>(RPM ramp simulation; compression removed in cycle 14)"]
        end

        subgraph ISR["Hardware Timer ISR"]
            GEN["Signal Generator<br/>(GPIO pin toggle)"]
        end

        NVS["NVS Flash Storage<br/>(remembers settings)"]
        FS["LittleFS<br/>(pattern file storage)"]
    end

    subgraph OUTPUTS["⚡ Electrical Outputs"]
        CKP["Pin 17 → CKP (Crank)"]
        CAM1["Pin 9 → CAM1"]
        CAM2["Pin 14 → CAM2"]
    end

    subgraph INPUT["📥 Electrical Input"]
        CAP["Pin 18 ← Capture Input"]
    end

    APP <-->|"WiFi TCP:3333<br/>NDJSON protocol"| WIFI
    WIFI -->|"commands"| MGR
    LVGL -->|"commands"| MGR
    MGR -->|"apply pattern + RPM"| GEN
    MGR -->|"save settings"| NVS
    MGR -->|"save patterns"| FS
    SWEEP -->|"setRpm() fast path"| GEN
    GEN --> CKP
    GEN --> CAM1
    GEN --> CAM2
    CAP -->|"edge timestamps"| MGR

    style PHONE fill:#e3f2fd,stroke:#1565c0,stroke-width:2px,color:#000
    style BOARD fill:#fff3e0,stroke:#e65100,stroke-width:2px,color:#000
    style OUTPUTS fill:#e8f5e9,stroke:#2e7d32,stroke-width:2px,color:#000
    style INPUT fill:#fce4ec,stroke:#c62828,stroke-width:2px,color:#000
    style ISR fill:#ffccbc,stroke:#bf360c,stroke-width:2px,color:#000
```

> [!TIP]
> **Think of it like this:** The Manager Task is the "brain" that sits in the middle. Everything else (touchscreen, phone app, serial port) sends *requests* to the Manager, and the Manager tells the Generator what to do.

---

## 3. The Command Queue — The Heart of the System

The single most important concept in this codebase is the **app bus queue** (the FreeRTOS queue behind `app_bus::submit()`, 16 deep). It holds `app::Command` values. Think of it like a mailbox that the adapters (touchscreen, serial, WiFi) drop commands into, and the Manager task picks them up one at a time. Before cycle 15 this mailbox was `gCtrlQ`.

```mermaid
graph LR
    subgraph PRODUCERS["Message Producers (who sends commands)"]
        UI["🖥️ Touchscreen UI<br/>(LVGL callbacks)"]
        SER["⌨️ Serial CLI<br/>(USB debug port)"]
        WIFI2["📶 WiFi Link<br/>(phone commands)"]
    end

    Q["📬 app bus queue<br/>(FreeRTOS Queue of app::Command)<br/>capacity: 16 commands"]

    subgraph CONSUMER["Message Consumer"]
        MGR2["🧠 Manager Task<br/>(runs on Core 1)"]
    end

    UI -->|"app_bus::submit()"| Q
    SER -->|"app_bus::submit()"| Q
    WIFI2 -->|"app_bus::submit()"| Q
    Q -->|"xQueueReceive()"| MGR2

    style Q fill:#fff9c4,stroke:#f57f17,stroke-width:3px,color:#000
```

### What Commands Can Be Sent?

Every command is an `app::Command` (defined in `core/app_core/Command.h`), copied by value into the queue. Here are the command types:

| Command type | What It Does | Example |
|---------|-------------|---------|
| `SetRpm` | Change the engine speed | User drags RPM slider to 3000 |
| `Start` / `Stop` | Start or stop signal output | User presses the Run/Stop button |
| `SetInvert` | Flip the signal polarity | Signal goes HIGH↔LOW |
| `SelectBuiltin` | Pick a pre-loaded pattern by index | "Toyota 36-2" from dropdown |
| `SelectNamed` | Pick a pattern by name string | Find pattern by its key name |
| `LoadDsl` | Compile and load a custom pattern | User writes DSL code |
| `SetSweep` | Configure RPM sweep (ramp up/down) | Sweep 500→5000 RPM linearly |
| ~~`MSG_SET_COMPRESSION`~~ | ~~Enable compression simulation~~ | *Removed in cycle 14* |
| `CaptureStart` / `CaptureStop` | Record incoming signal from Pin 18 | Loopback self-test |
| `SaveUser` | Save a custom pattern permanently | Save captured pattern to flash |

Three commands need an answer and are sent with `app_bus::call()`, which only the Arduino loop task may use: `SaveSettings`, `ReadUserDsl` (serial `LOAD`) and `DeleteUser` (serial `DELETE`). The manager task runs every command. `MSG_SET_PATTERN` and `MSG_LOAD_TABLE` were removed in cycle 15 (they had no sender).

---

## 4. ESP32 Firmware — Library-by-Library Breakdown

The firmware is organized as **7 libraries** under `lib/`, plus the main integration file. Each library is a self-contained module:

```mermaid
graph TB
    MAIN["src/main.cpp<br/>🏠 Integration Point<br/>(wires everything together)"]

    subgraph LIBS["lib/ — The 7 Libraries"]
        direction TB
        GEN["ckp_gen/<br/>⚙️ Signal Generator<br/>(hardware timer + GPIO)"]
        CAP["ckp_capture/<br/>📥 Signal Capture<br/>(record incoming edges)"]
        PAT["patterns/<br/>📚 Pattern Library<br/>(64+ built-in patterns)"]
        DSL2["dsl/<br/>✏️ Pattern DSL Compiler<br/>(custom pattern language)"]
        SWP["sweep/ + storage/<br/>🔄 Sweep (RPM ramping)<br/>storage/: NVS settings, LittleFS patterns"]
        UILV["ui_lvgl/<br/>🖥️ Touchscreen UI<br/>(LVGL graphics + serial CLI)"]
        WFL["wifi_link/<br/>📶 WiFi Transport<br/>(TCP server + NDJSON)"]
    end

    MAIN --> GEN
    MAIN --> CAP
    MAIN --> PAT
    MAIN --> DSL2
    MAIN --> SWP
    MAIN --> UILV
    MAIN --> WFL

    style MAIN fill:#c8e6c9,stroke:#2e7d32,stroke-width:3px,color:#000
    style LIBS fill:#f3e5f5,stroke:#7b1fa2,stroke-width:2px,color:#000
```

---

### 4.1 `lib/ckp_gen/` — The Signal Generator Engine

> **What it does:** Produces the actual electrical signal on the output pins using a hardware timer interrupt (ISR).

**Key files:**

| File | Purpose |
|------|---------|
| [CkpGenerator.h](file:///home/mfares/0.Projects/0.Signal_Generator/lib/ckp_gen/CkpGenerator.h) | The **interface** (`IGenerator`) — a contract that any generator backend must follow |
| [TableCkpGenerator.h](file:///home/mfares/0.Projects/0.Signal_Generator/lib/ckp_gen/TableCkpGenerator.h) | The **implementation** — reads a byte-table pattern and toggles GPIO pins at the right timing |
| [PatternRef.h](file:///home/mfares/0.Projects/0.Signal_Generator/lib/ckp_gen/PatternRef.h) | The **pattern data structure** — a table of bytes where each bit represents a channel's HIGH/LOW state |

**How it works (simplified):**

```
Pattern Table (each byte = one "slot" in the crank rotation):
┌─────────────────────────────────────┐
│ Byte: [0x03] [0x01] [0x01] [0x00]  │  ← 4 slots
│       ─────  ─────  ─────  ─────   │
│ bit0:   1      1      1      0     │  = Crank pin: HIGH HIGH HIGH LOW
│ bit1:   1      0      0      0     │  = CAM1 pin:  HIGH LOW  LOW  LOW
│ bit2:   0      0      0      0     │  = CAM2 pin:  LOW  LOW  LOW  LOW
└─────────────────────────────────────┘

A hardware timer fires at a rate proportional to RPM.
Each tick → advance to the next byte → write bits to GPIO pins.
```

> [!NOTE]
> **For the C++ beginner:** `IGenerator` is an *abstract interface* (like a blueprint). It has `virtual` functions with `= 0` — meaning "any class that inherits from me MUST implement these functions." `TableCkpGenerator` is the class that actually does the work.

---

### 4.2 `lib/patterns/` — The Pattern Library

> **What it does:** Stores and manages all available signal patterns (60+ built-in automotive patterns like "Toyota 36-2", "GM 58x", "Honda 24+1", etc.).

**Key files:**

| File | Purpose |
|------|---------|
| [PatternLibrary.h](file:///home/mfares/0.Projects/0.Signal_Generator/lib/patterns/PatternLibrary.h) | Registry API — look up patterns by name or index |
| [builtin_tables_generated.h](file:///home/mfares/0.Projects/0.Signal_Generator/lib/patterns/builtin_tables_generated.h) | Auto-generated C arrays of all built-in patterns (127KB of data!) |
| [pattern_names_generated.h](file:///home/mfares/0.Projects/0.Signal_Generator/lib/patterns/pattern_names_generated.h) | Human-readable names for each pattern |

**Two tiers of patterns:**

```
┌──────────────────────────────────┐
│     PatternLibrary               │
│  ┌────────────────────────────┐  │
│  │  Builtin (read-only)      │  │  ← Compiled into the firmware, lives in flash
│  │  64+ automotive patterns  │  │     e.g. "sixty_minus_two", "gm_ls1_58x"
│  └────────────────────────────┘  │
│  ┌────────────────────────────┐  │
│  │  User (read-write)        │  │  ← Registered at runtime (up to 16)
│  │  DSL-compiled or captured │  │     Stored in LittleFS flash filesystem
│  └────────────────────────────┘  │
└──────────────────────────────────┘
```

---

### 4.3 `lib/dsl/` — The Custom Pattern Language

> **What it does:** A mini programming language that lets users *write* their own signal patterns as text, which gets compiled into byte-tables that the generator can play.

**The pipeline (how text becomes a signal):**

```mermaid
graph LR
    SRC["📝 DSL Source Code<br/>(text string)"] --> LEX["Lexer<br/>(splits into tokens)"]
    LEX --> PAR["Parser<br/>(builds syntax tree)"]
    PAR --> COM["Compiler<br/>(generates byte table)"]
    COM --> VAL["Validator<br/>(checks 12 safety rules)"]
    VAL --> OUT["✅ PatternRef<br/>(ready to play!)"]

    style SRC fill:#e8eaf6,stroke:#283593,color:#000
    style OUT fill:#c8e6c9,stroke:#2e7d32,color:#000
```

**Key files:**

| File | What It Does |
|------|-------------|
| [Dsl.h](file:///home/mfares/0.Projects/0.Signal_Generator/lib/dsl/Dsl.h) | Public API: `dslCompile(source)` → `DslResult` |
| [Lexer.cpp](file:///home/mfares/0.Projects/0.Signal_Generator/lib/dsl/Lexer.cpp) | Breaks source text into tokens (numbers, keywords, operators) |
| [Parser.cpp](file:///home/mfares/0.Projects/0.Signal_Generator/lib/dsl/Parser.cpp) | Turns tokens into a structured "AST" (Abstract Syntax Tree) |
| [Compiler.cpp](file:///home/mfares/0.Projects/0.Signal_Generator/lib/dsl/Compiler.cpp) | Converts the AST into a byte array (allocates in PSRAM) |
| [Validator.cpp](file:///home/mfares/0.Projects/0.Signal_Generator/lib/dsl/Validator.cpp) | Validates 12 safety rules (max size, valid ranges, etc.) |

> [!NOTE]
> **For the C++ beginner:** This is a classic *compiler pipeline* — the same 4 stages (lex→parse→compile→validate) used in real programming language compilers, just much simpler.

---

### 4.4 `lib/sweep/` and `lib/storage/` — RPM Sweep and persistence (split in cycle 15)

> **What it does:** Two related features:
> 1. **Sweep** — automatically ramps RPM up and down (e.g. 500→5000 RPM and back)
> 2. ~~**Compression**~~ — simulated how a real engine's compression stroke slows the crank slightly. *Removed in cycle 14.*

**Key files:**

| File | What It Does |
|------|-------------|
| `lib/sweep/Sweep.h` | Public API for sweep modes (Linear, Log, Waypoint); compression config removed in cycle 14 |
| `lib/sweep/Sweep.cpp` | FreeRTOS task that continuously adjusts RPM via `setRpm()` fast path |
| `lib/storage/NvsStore.h` | Persistent settings in NVS flash (survives power-off); `Settings` struct owned by the manager task |
| `lib/storage/NvsSchema.h` | NVS schema v3 decisions (version check, retired keys) |
| `lib/storage/PatternStorage.cpp` | Save/load user patterns to LittleFS filesystem |
| `lib/storage/LittleFSInit.cpp` | Initialize the LittleFS flash filesystem |

---

### 4.5 `lib/ui_lvgl/` — The On-Board Touchscreen UI

> **What it does:** Drives the LCD touchscreen on the ESP32-S3 board using the LVGL graphics library. Shows RPM, pattern name, waveform preview, and all controls.

**Key files:**

| File | What It Does |
|------|-------------|
| [ui_lvgl.cpp](file:///home/mfares/0.Projects/0.Signal_Generator/lib/ui_lvgl/ui_lvgl.cpp) | The massive UI implementation (150KB!) — all screens, widgets, callbacks |
| [ui_lvgl.h](file:///home/mfares/0.Projects/0.Signal_Generator/lib/ui_lvgl/ui_lvgl.h) | Public API: `ui_init()`, `ui_update_rpm()`, `ui_update_pattern()`, etc. |
| [serial_cli.cpp](file:///home/mfares/0.Projects/0.Signal_Generator/lib/ui_lvgl/serial_cli.cpp) | USB serial adapter (text commands and `{` NDJSON lines over the Serial Monitor). It reads bytes and passes them to the dispatcher in `core/app_core/Dispatch.cpp` |

> [!IMPORTANT]
> The UI **never** calls the generator directly. All user actions become `app::Command` values sent with `app_bus::submit()`; the manager task executes them. This is a critical safety rule — it prevents race conditions between CPU cores. (Two direct reads of `sweepCurrentRpm()` remain until cycle 16.)

---

### 4.6 `lib/wifi_link/` — WiFi Transport (Phone Connection)

> **What it does:** Runs a TCP server on port 3333 that the Android app connects to. Hands each NDJSON (Newline-Delimited JSON) command line to the dispatcher in `core/app_core/Dispatch.cpp`, which sends `app::Command` values through `lib/app_host`, and streams telemetry (RPM, pattern, status) back to the phone at 5–10 Hz.

**Key files:**

| File | What It Does |
|------|-------------|
| [wifi_link.h](file:///home/mfares/0.Projects/0.Signal_Generator/lib/wifi_link/wifi_link.h) | Public API + the `WifiLinkTelemetry` hook struct |
| [wifi_link.cpp](file:///home/mfares/0.Projects/0.Signal_Generator/lib/wifi_link/wifi_link.cpp) | WiFi setup (STA/AP modes), TCP server, mDNS, telemetry loop |
| [cmd_dispatch.h](file:///home/mfares/0.Projects/0.Signal_Generator/lib/wifi_link/cmd_dispatch.h) | Thin NDJSON adapter: calls `app::dispatchJson` with the WiFi reply sink |
| [wifi_creds.cpp](file:///home/mfares/0.Projects/0.Signal_Generator/lib/wifi_link/wifi_creds.cpp) | Store/retrieve WiFi SSID and password in NVS |

**The connection flow:**

```mermaid
sequenceDiagram
    participant Phone as 📱 Phone
    participant Board as 🔌 ESP32-S3
    
    Note over Board: First boot → creates<br/>WiFi hotspot "SignalGen-XXXX"
    Phone->>Board: Connect to SoftAP WiFi
    Phone->>Board: TCP connect → port 3333
    Phone->>Board: {"t":"hello"}
    Board->>Phone: {"t":"hello","fw":"1.0","pat":"sixty_minus_two"}
    
    Note over Phone,Board: Normal operation
    Phone->>Board: {"t":"rpm","v":3000}
    Board->>Phone: {"t":"telem","rpm":3000,"run":true,...}
    
    Note over Phone,Board: Provisioning (optional)
    Phone->>Board: {"t":"provision","ssid":"HomeWiFi","pass":"***"}
    Note over Board: Switches to home WiFi<br/>→ discoverable via mDNS
```

---

### 4.7 `lib/ckp_capture/` — Signal Capture (Input Recording)

> **What it does:** Records an external signal coming INTO the board (Pin 18), converts edge timestamps into a pattern table, and enables loopback self-testing (comparing output vs. input).

**Key files:**

| File | What It Does |
|------|-------------|
| [CaptureRecorder.h](file:///home/mfares/0.Projects/0.Signal_Generator/lib/ckp_capture/CaptureRecorder.h) | High-level API: `captureStart()`, `captureFetchPattern()`, `loopbackEnable()` |
| [EdgePulseCapture.h](file:///home/mfares/0.Projects/0.Signal_Generator/lib/ckp_capture/EdgePulseCapture.h) | Low-level: ISR-based edge timestamp capture using hardware interrupts |

---

## 5. Android App — Beginner's Guide

> **For someone who has never seen Android code:** The Android app is written in **Kotlin** (a modern language that runs on the Java Virtual Machine) using **Jetpack Compose** (a UI framework where you describe what the screen looks like using functions, similar to how React works for web).

### App Architecture

```mermaid
graph TB
    subgraph SCREENS["📱 UI Screens (what you see)"]
        HOME["HomeScreen<br/>Pattern picker + RPM slider"]
        CUSTOM["CustomBuilderScreen<br/>DSL code editor"]
        ADV["AdvancedScreen<br/>Sweep controls (compression removed on firmware in cycle 14; Android screen deferred)"]
        CONN["ConnectionScreen<br/>WiFi setup + provisioning"]
    end

    subgraph NAV["Navigation"]
        NAV2["AppNav<br/>Bottom bar + routing"]
    end

    subgraph VIEWMODEL["🧠 Business Logic"]
        VM["ConnectionViewModel<br/>Manages connection state"]
    end

    subgraph DATA["📡 Data Layer"]
        REPO["DeviceRepository<br/>Sends commands, receives telemetry"]
        DISC["DiscoveryManager<br/>Finds the board on the network (mDNS)"]
        PROV["ProvisioningManager<br/>Handles WiFi provisioning flow"]
    end

    subgraph NET["🌐 Network Layer"]
        TCP["TcpClient<br/>Raw TCP socket connection"]
        NDJSON["NdjsonProtocol<br/>JSON encode/decode"]
    end

    SCREENS --> NAV2
    SCREENS --> VM
    VM --> REPO
    VM --> DISC
    VM --> PROV
    REPO --> NDJSON
    NDJSON --> TCP
    TCP <-->|"TCP:3333"| ESP["🔌 ESP32-S3"]

    style SCREENS fill:#e3f2fd,stroke:#1565c0,stroke-width:2px,color:#000
    style DATA fill:#fff3e0,stroke:#e65100,stroke-width:2px,color:#000
    style NET fill:#fce4ec,stroke:#c62828,stroke-width:2px,color:#000
```

### Android File Map

| File | What It Does |
|------|-------------|
| [MainActivity.kt](file:///home/mfares/0.Projects/0.Signal_Generator/android/app/src/main/java/com/signalgen/companion/MainActivity.kt) | Entry point — sets up Compose and the app theme |
| [AppNav.kt](file:///home/mfares/0.Projects/0.Signal_Generator/android/app/src/main/java/com/signalgen/companion/ui/nav/AppNav.kt) | Bottom navigation bar (Home / Custom / Advanced / Connection) |
| [HomeScreen.kt](file:///home/mfares/0.Projects/0.Signal_Generator/android/app/src/main/java/com/signalgen/companion/ui/HomeScreen.kt) | Main screen: pattern picker + RPM control + waveform preview |
| [CustomBuilderScreen.kt](file:///home/mfares/0.Projects/0.Signal_Generator/android/app/src/main/java/com/signalgen/companion/ui/CustomBuilderScreen.kt) | DSL code editor for writing custom patterns |
| [AdvancedScreen.kt](file:///home/mfares/0.Projects/0.Signal_Generator/android/app/src/main/java/com/signalgen/companion/ui/AdvancedScreen.kt) | Sweep mode; compression settings (removed on firmware in cycle 14; Android screen deferred) |
| [ConnectionScreen.kt](file:///home/mfares/0.Projects/0.Signal_Generator/android/app/src/main/java/com/signalgen/companion/ui/ConnectionScreen.kt) | WiFi connection + provisioning UI |
| [ConnectionViewModel.kt](file:///home/mfares/0.Projects/0.Signal_Generator/android/app/src/main/java/com/signalgen/companion/ui/ConnectionViewModel.kt) | State management for connection lifecycle |
| [DeviceRepository.kt](file:///home/mfares/0.Projects/0.Signal_Generator/android/app/src/main/java/com/signalgen/companion/data/DeviceRepository.kt) | Translates UI actions into NDJSON commands |
| [NdjsonProtocol.kt](file:///home/mfares/0.Projects/0.Signal_Generator/android/app/src/main/java/com/signalgen/companion/data/net/NdjsonProtocol.kt) | JSON frame encoder/decoder for the wire protocol |
| [TcpClient.kt](file:///home/mfares/0.Projects/0.Signal_Generator/android/app/src/main/java/com/signalgen/companion/data/net/TcpClient.kt) | Raw TCP socket management (connect/disconnect/read/write) |
| [DiscoveryManager.kt](file:///home/mfares/0.Projects/0.Signal_Generator/android/app/src/main/java/com/signalgen/companion/data/DiscoveryManager.kt) | mDNS service discovery (`_siggen._tcp`) |
| [ProvisioningManager.kt](file:///home/mfares/0.Projects/0.Signal_Generator/android/app/src/main/java/com/signalgen/companion/data/ProvisioningManager.kt) | Handles the SoftAP → home-WiFi transition |

---

## 6. Threading Model — Who Runs Where?

The ESP32-S3 has **two CPU cores** and uses FreeRTOS (a real-time operating system). Understanding which code runs on which core is critical:

```mermaid
graph TB
    subgraph C0["🟦 CPU Core 0"]
        LOOP["Arduino loop()<br/>① LVGL UI handler<br/>② Serial CLI poll<br/>③ Capture fetch"]
        WIFITASK["WiFi Link Task<br/>(priority 1)<br/>TCP server + telemetry"]
    end

    subgraph C1["🟥 CPU Core 1"]
        MGRTASK["Manager Task<br/>(priority 3)<br/>Executes app::Command from the app bus queue"]
        SWEEPTASK["Sweep Task<br/>(priority 2)<br/>Adjusts RPM continuously"]
    end

    subgraph TIMER["⚡ Hardware Timer (ISR — interrupts any core)"]
        ISRFN["Timer ISR<br/>Fires every slot<br/>Reads pattern byte<br/>Writes GPIO pins"]
    end

    LOOP -.->|"app_bus queue"| MGRTASK
    WIFITASK -.->|"app_bus queue"| MGRTASK
    MGRTASK -->|"apply()"| ISRFN
    SWEEPTASK -->|"setRpm()"| ISRFN

    style C0 fill:#bbdefb,stroke:#1565c0,stroke-width:2px,color:#000
    style C1 fill:#ffcdd2,stroke:#c62828,stroke-width:2px,color:#000
    style TIMER fill:#fff9c4,stroke:#f57f17,stroke-width:2px,color:#000
```

> [!IMPORTANT]
> **Why this matters:** The timer ISR runs at up to 6000+ RPM timing rates. It must be *extremely fast* (just read one byte, write GPIO pins, advance index). No memory allocation, no WiFi, no I/O — just bit-banging. Everything slower (pattern loading, NVS writes, UI drawing) happens in the tasks above.

---

## 7. Data Flow — "User Changes RPM" End-to-End

Here's what happens when you drag the RPM slider on the phone app, tracing through every layer:

```mermaid
sequenceDiagram
    actor User as 👆 User
    participant App as 📱 HomeScreen
    participant Repo as DeviceRepository
    participant TCP as TcpClient
    participant WifiLink as wifi_link.cpp
    participant CmdDisp as cmd_dispatch.cpp (adapter)
    participant Queue as app bus queue
    participant Mgr as managerTask
    participant Gen as TableCkpGenerator
    participant ISR as Timer ISR
    participant Pin as GPIO Pin 17

    User->>App: Drags RPM slider to 3000
    App->>Repo: sendRpm(3000)
    Repo->>TCP: write({"t":"rpm","v":3000}\n)
    TCP-->>WifiLink: TCP data arrives
    WifiLink->>CmdDisp: cmd_dispatch(jsonLine)
    CmdDisp->>Queue: app_bus::submit(SetRpm, 3000)
    Queue-->>Mgr: xQueueReceive()
    Mgr->>Gen: setRpm(3000)
    Note over Gen: Recalculates timer period:<br/>period = 60,000,000 / (3000 × slots)
    Gen->>ISR: Updates timer alarm interval
    loop Every timer tick
        ISR->>Pin: Write next pattern byte to GPIO
    end
    Note over Pin: ⚡ Crank signal now at 3000 RPM
```

---

## 8. Storage Architecture

The ESP32-S3 uses two separate flash storage systems:

```mermaid
graph LR
    subgraph NVS_STORE["NVS (Non-Volatile Storage)"]
        direction TB
        NS1["'siggen' namespace<br/>─────────────────<br/>pattern_key: string<br/>rpm: uint32<br/>invert_mask: uint8<br/>sweep_*: sweep config<br/>~~comp_*: compression config~~ (retired in cycle 14; erased at boot)"]
        NS2["'wifi' namespace<br/>─────────────────<br/>ssid: string<br/>pass: string<br/>provisioned: bool"]
    end

    subgraph LITTLEFS["LittleFS (File System)"]
        direction TB
        F1["user_patterns/<br/>Custom pattern .bin files"]
    end

    subgraph FLASH["Flash Memory (read-only)"]
        direction TB
        R1["builtin_tables_generated.h<br/>64+ built-in pattern arrays<br/>(compiled into firmware .rodata)"]
    end

    style NVS_STORE fill:#e8eaf6,stroke:#283593,stroke-width:2px,color:#000
    style LITTLEFS fill:#e0f2f1,stroke:#00695c,stroke-width:2px,color:#000
    style FLASH fill:#fce4ec,stroke:#880e4f,stroke-width:2px,color:#000
```

---

## 9. Complete File Tree (Annotated)

```
Signal_Generator/
├── core/                             ← Application logic, portable (std library only; cycle 15)
│   └── app_core/                       Command.h, AppState.h/.cpp, Text.h/.cpp, Json.h/.cpp, Dispatch.h/.cpp
│
├── ports/                            ← Interfaces the platform offers upward (cycle 15): ILog.h, AppBus.h, board.h
│
├── src/
│   └── main.cpp                    ← 🏠 THE integration file (852 lines)
│                                      Wires all libraries together, runs setup() + loop()
│
├── lib/                            ← 📦 Self-contained libraries
│   ├── ckp_gen/                    ← ⚙️ Signal generation (hardware timer ISR)
│   │   ├── CkpGenerator.h            Interface contract (IGenerator)
│   │   ├── TableCkpGenerator.h/.cpp   Byte-table backend implementation
│   │   └── PatternRef.h               Pattern data structure
│   │
│   ├── ckp_capture/                ← 📥 Signal capture (input recording)
│   │   ├── CaptureRecorder.h/.cpp     High-level capture + loopback API
│   │   └── EdgePulseCapture.h/.cpp    Low-level ISR edge timestamps
│   │
│   ├── patterns/                   ← 📚 Pattern registry
│   │   ├── PatternLibrary.h/.cpp      Builtin + user pattern lookup
│   │   ├── builtin_tables_generated.h Auto-generated pattern byte arrays
│   │   └── pattern_names_generated.h  Human-readable pattern names
│   │
│   ├── dsl/                        ← ✏️ Custom pattern language compiler
│   │   ├── Dsl.h                      Public API: dslCompile()
│   │   ├── Lexer.h/.cpp               Tokenizer
│   │   ├── Parser.h/.cpp              Syntax tree builder
│   │   ├── Compiler.h/.cpp            Byte-table code generator
│   │   └── Validator.h/.cpp           12-rule safety checker
│   │
│   ├── sweep/                      ← 🔄 RPM sweep task (split from sweep_compression in cycle 15)
│   │   └── Sweep.h/.cpp               FreeRTOS task for sweep
│   │
│   ├── storage/                    ← 💾 NVS settings and LittleFS pattern files (cycle 15)
│   │   ├── NvsStore.h/.cpp            NVS flash persistent settings (Settings struct)
│   │   ├── NvsSchema.h                NVS schema v3 decisions
│   │   ├── PatternStorage.h/.cpp      LittleFS user pattern file I/O
│   │   └── LittleFSInit.h/.cpp        Filesystem initialization
│   │
│   ├── ui_lvgl/                    ← 🖥️ On-board touchscreen UI
│   │   ├── ui_lvgl.h/.cpp             Full LVGL UI (150KB!)
│   │   └── serial_cli.h/.cpp          USB serial adapter (text and NDJSON lines)
│   │
│   ├── app_host/                   ← AppHost: serial and NDJSON adapters' Host functions over app_bus (cycle 15)
│   │   └── AppHost.h/.cpp
│   │
│   └── wifi_link/                  ← 📶 WiFi companion transport
│       ├── wifi_link.h/.cpp           TCP server, mDNS, telemetry loop
│       ├── cmd_dispatch.h/.cpp        NDJSON adapter (calls app::dispatchJson)
│       └── wifi_creds.h/.cpp          WiFi credentials in NVS
│
├── android/                        ← 📱 Android companion app
│   └── app/src/main/java/com/signalgen/companion/
│       ├── MainActivity.kt            App entry point
│       ├── data/                      Data layer
│       │   ├── DeviceRepository.kt       Command sender + telemetry receiver
│       │   ├── DiscoveryManager.kt       mDNS board discovery
│       │   ├── ProvisioningManager.kt    WiFi provisioning flow
│       │   └── net/
│       │       ├── TcpClient.kt          Raw TCP socket
│       │       └── NdjsonProtocol.kt     JSON frame codec
│       └── ui/                        UI layer
│           ├── HomeScreen.kt             Pattern + RPM + waveform
│           ├── CustomBuilderScreen.kt    DSL editor
│           ├── AdvancedScreen.kt         Sweep (+ compression: Android screen deferred)
│           ├── ConnectionScreen.kt       WiFi setup
│           ├── ConnectionViewModel.kt    State management
│           └── nav/AppNav.kt            Bottom navigation bar
│
├── include/
│   └── lv_conf.h                   ← LVGL configuration (display size, features, etc.)
│
├── boards/                         ← Board files: jc4827w543/ (pin rules, signal pins, cycle 15) and board JSON for PlatformIO
├── platformio.ini                  ← 🔧 Build configuration (pins, flags, libraries)
└── partitions_signalgen.csv        ← Flash memory partition layout
```

---

## 10. Key Concepts Glossary

| Term | What It Means |
|------|---------------|
| **CKP** | Crankshaft Position — the main engine speed/position sensor |
| **CAM** | Camshaft Position — a secondary sensor for valve timing |
| **PatternRef** | A struct holding a byte-table + metadata that defines a complete signal pattern |
| **ISR** | Interrupt Service Routine — a function the CPU jumps to when a hardware timer fires |
| **FreeRTOS** | The real-time operating system that manages tasks, queues, and timing on the ESP32 |
| **app bus queue** | The FreeRTOS queue of `app::Command` values (behind `app_bus::submit()`); was `gCtrlQ` before cycle 15 |
| **LVGL** | Light and Versatile Graphics Library — drives the touchscreen LCD |
| **NVS** | Non-Volatile Storage — ESP32's key-value flash storage (like a settings database) |
| **LittleFS** | A file system for flash memory (stores user pattern files) |
| **NDJSON** | Newline-Delimited JSON — each line of text is one complete JSON message |
| **mDNS** | Multicast DNS — lets the phone find the board on the network by name |
| **SoftAP** | Software Access Point — the board creates its own WiFi network |
| **DSL** | Domain-Specific Language — a small custom language for defining patterns |
| **PSRAM** | Pseudo-Static RAM — 8MB of extra memory on the ESP32-S3 for large data |
| **Sweep** | Automatically ramping RPM up and down between two values |
| ~~**Compression**~~ | ~~Simulating the RPM dip that happens in a real engine's compression stroke~~ (removed in cycle 14) |
