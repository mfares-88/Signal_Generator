---
name: isr-rules
description: Hard rules for interrupt and real-time signal code on ESP32-S3 and ESP32-P4 in this project. Use when writing or reviewing the pulse engine, capture, or anything called from an ISR.
---

# ISR and real-time rules

The pulse-engine ISR is the product. A late or wrong edge is a wrong test result on an ECU.

## In the ISR - always

- Function and everything it calls is `IRAM_ATTR`; data it reads is in internal DRAM, never flash
  or PSRAM. Flash writes (NVS, LittleFS) disable the flash cache; code or data there faults.
- Bounded work, no loops over unbounded data. The only loop allowed is the catch-up loop that
  emits edges already due.
- All output channels change in ONE GPIO bundle write. Never one pin at a time.
- Multiply-and-shift only. No division, no floating point.
- Shared state with tasks: single naturally-aligned words, or a pointer swapped at the cycle wrap.

## In the ISR - never

- Heap, logging, queues that can block, locks, virtual calls, `std::function`.
- Reading a buffer a task may be rewriting. Tasks write the inactive buffer; the ISR swaps
  pointers at index 0 only.

## Edge scheduling

- Schedule from an anchor: `(tick, angle)` of the last emitted edge. On `setRpm`, re-anchor there;
  never recompute absolute targets for the whole cycle with a new period.
- After programming the next alarm, check whether it is already due; if so, emit immediately
  (catch-up). The timer must never be left waiting for a count that has passed.
- The compiler enforces the board's minimum edge spacing (`BoardCaps`); the ISR does not assume it.

## Verification you can and cannot claim

- Host: scheduling arithmetic with a virtual timer - yes.
- Build: IRAM placement can be checked in the map file - yes.
- Timing, jitter, minimum spacing, behaviour during flash writes: **hardware only**. Report as
  hardware-deferred with the PicoScope procedure from plan 8 section 12.

## APIs

Check every driver call (`gptimer_*`, `dedic_gpio_*`, which calls are ISR-safe) against the ESP-IDF
source or the `espressif-docs` MCP server for the IDF version in use. Do not rely on memory.
