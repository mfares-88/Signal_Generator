# ECU I/O interface research: VR output, Hall/digital outputs, power and input conditioning

Status: research and proposal only (no contract or code change). Date: 2026-12-16.
Scope: the later hardware phase (12/24 V supply, 5 V I/O, protection) plus a proper VR output.

Confidence marks: **[H]** taken directly from a primary datasheet or standard summary by a vendor;
**[M]** from a credible secondary source, or one source only; **[L]** engineering inference or forum
or anecdotal evidence. Must be checked on the bench.

## 0. Sources

| ID | Source | URL |
|---|---|---|
| S1 | onsemi NCV1124 dual VR interface datasheet | https://www.onsemi.com/download/data-sheet/pdf/ncv1124%20data%20sheet.pdf |
| S2 | TI LM1815 adaptive VR sensor amplifier datasheet (SNOSBU8F) | https://www.ti.com/lit/ds/symlink/lm1815.pdf |
| S3 | ADI/Maxim MAX9924–MAX9927 VR interface (product page and datasheet) | https://www.analog.com/en/products/max9924.html , https://www.analog.com/media/en/technical-documentation/data-sheets/MAX9924-MAX9927.pdf |
| S4 | Bosch Motorsport inductive speed sensor IS-C datasheet | https://www.bosch-motorsport.com/media/downloads/inductive_speed_sensor_is-c.pdf |
| S5 | Bosch Motorsport µLC test system (crank/cam HIL simulator) | https://cdn.shopify.com/s/files/1/0057/7712/9587/files/HIL_crankshaft_camshaft_simulation.pdf |
| S6 | Bosch Motorsport Hall speed sensor HA-D 90 datasheet | https://cdn.shopify.com/s/files/1/0057/7712/9587/files/Hall-Effect_Speed_Sensor_HA-D_90_Datasheet_51_en_2781699339.pdf |
| S7 | Bosch Mobility crankshaft speed sensor product sheet | https://www.bosch-mobility.com/media/global/solutions/commercial-vehicles/powertrain-solutions/natural-gas/crankshaft-speed-sensor/product_data_sheet_crankshaftspeedsensor.pdf |
| S8 | Allegro ATS16301 camshaft sensor datasheet | https://www.allegromicro.com/-/media/files/datasheets/ats16301-datasheet.pdf |
| S9 | Allegro ATS694 crankshaft speed+direction sensor datasheet | https://www.allegromicro.com/-/media/files/datasheets/ats694-datasheet.pdf |
| S10 | Allegro cam sensor family (A16100, ATS679, ATS675, ATS601), open-drain outputs | https://www.allegromicro.com/-/media/files/datasheets/a16100-datasheet.pdf , https://www.allegromicro.com/-/media/files/datasheets/ats601-datasheet.pdf |
| S11 | Infineon TLE4941plusC two-wire current speed sensor (product information) | https://www.mouser.com/datasheet/2/196/Infineon-Magnetic_Speed_Sensor_TLE4941plusC-PI-v01-540069.pdf |
| S12 | Infineon TLE4955C, two-wire PWM current output (transmission) | https://www.infineon.com/assets/row/public/documents/30/49/infineon-tle4955c-datasheet-en.pdf |
| S13 | TI LM74930-Q1 application note SNOAAA1 (ISO 16750-2 load-dump values) | https://ti.com/document-viewer/lit/html/SNOAAA1 |
| S14 | ADI LT Journal: LTC4380 surge stopper, ISO 7637-2 / ISO 16750-2 | https://www.analog.com/en/resources/technical-articles/low-quiescent-current-surge-stopper-robust-automotive-supply-protection.html |
| S15 | ADI: load-dump protection for 24 V automotive | https://www.analog.com/en/resources/technical-articles/loaddump-protection-for-24v-automotive-applications.html |
| S16 | ESP-IDF peripheral index, ESP32-P4 (no DAC entry; SDM, I2S, LEDC, MCPWM, RMT, PARLIO) | https://docs.espressif.com/projects/esp-idf/en/latest/esp32p4/api-reference/peripherals/index.html |
| S17 | ESP-IDF peripheral index, ESP32-S3 (no DAC entry) and ESP32 (has `dac.html`) | https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/peripherals/index.html , https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/peripherals/index.html |
| S18 | ESP-IDF SDM driver, ESP32-P4 (8-bit "simple DAC" needs external active LPF) | https://docs.espressif.com/projects/esp-idf/en/latest/esp32p4/api-reference/peripherals/sdm.html |
| S19 | ADI article: fail-safe low-speed VR sensors (amplitude is proportional to speed) | https://www.analog.com/en/resources/technical-articles/failsafe-lowspeed-variablereluctance-sensors.html |
| S20 | US patent 6,909,277 (VR amplification): ~0.7 Vpp at low speed, ~50 Vpp at high speed | https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/6909277 |
| S21 | US patent 9,103,847 (Freescale VR arming threshold): ~10 mVpp to ~400 Vpp | https://patents.justia.com/patent/9103847 |
| S22 | HELLA TechWorld: crankshaft sensor testing (200–1000 Ω inductive) | https://www.hella.com/techworld/en/technical/sensors-and-actuators/crankshaft-sensor/ |
| S23 | Woodward KB: VR multiple zero crossing, 10 kΩ across VR+/VR− | https://support.woodward.com/en-US/kb/articles/vr-sensor-signal-multiple-zero-crossing |
| S24 | HP Academy / Link / Haltech forum and vendor notes on Hall pull-ups (anecdotal) | https://www.hpacademy.com/forum/build-threads/show/hall-effect-sensor-wiring , https://support.haltech.com/portal/en/kb/articles/ht-010610-cherry-hall-effect-sensor |
| S25 | FenderBender: crank and cam sensors (PCM supplies no pull-up on VR input) | https://www.fenderbender.com/33026484 |

Not found online (gaps, see section 6): pinouts or input-stage details for MEDG17.9.8, the Actros MCM
(MP4/MP5) or the MR/PLD (MP1–MP3); OEM sensor resistance for those engines.

---

## 1. VR (variable-reluctance) emulation

### 1.1 What a real VR sensor outputs

- Two-wire passive coil on a magnet. No supply. The voltage is proportional to the rate of change of flux. Speed comes from the interval between zero crossings. [H] S4, S25
- Amplitude rises with speed, gap and load: [M] S19, S20, S21
  - roughly 0.7 Vpp at low speed to about 50 Vpp at high speed in one patent (S20);
  - about 10 mVpp to about 400 Vpp across 0–10 000 rpm in another (S21).
  - So "0.2 Vpp at cranking to 100+ Vpp" is plausible, but the figures depend on the sensor, the air gap and the ECU load. [M]
- Shape: sine-like.
  - The output swings one way as the tooth approaches and the other way as it leaves. The zero crossing is near the tooth centre. [M] S2 (application figure), S23
  - Around the missing-tooth gap the swing is larger and slower, because of the longer flux ramp. [L] Physics; no primary source fetched.
- Source impedance. Coil resistance is a few hundred ohms to about 1 kΩ; inductance is tens to hundreds of mH:
  - Bosch IS-C: 340 Ω, at most 64 mH [H] S4;
  - HELLA: 200–1000 Ω for inductive crank sensors [M] S22;
  - Bosch IA-C (motorsport): about 370 mH and at most 200 Vpp, from a search snippet only [M].
- A real coil is therefore not a stiff source. ECU input resistors (about 10–50 kΩ) and RC filters load it lightly. [M] S1, S2

### 1.2 What ECU VR input stages expect (evidence from VR interface ICs)

| Property | Evidence | Conf. |
|---|---|---|
| **Differential or single-ended** | MAX9924–27 take differential VR inputs and also legacy single-ended (one side grounded) inputs (S3). NCV1124 and LM1815 are ground-referenced, single-ended (S1, S2). OEM ECUs use both, so the generator must be able to drive the pair without assuming which side is grounded. | H (ICs) / L (per OEM) |
| **Zero-crossing timing** | LM1815 triggers on the **negative-going zero crossing** and only after it has been armed by a positive excursion (S2). MAX9924 uses zero crossing for phase (S3). So **polarity matters**: reversed VR wires shift the timing by half a tooth or stop it from arming. | H |
| **Arming / adaptive threshold** | LM1815 adaptive mode: arms at about 45 mV for small signals. Above about ±230 mV the threshold tracks **80 % of the positive peak** (S2). The minimum input is about 150 mVpp. Fixed mode: at least 200 mV (typically 300 mV). MAX9924: adaptive threshold about 1/3 of the peak, with a programmable minimum threshold of tens of mV (S3; search snippet). | H (LM1815) / M (MAX9924 numbers) |
| **Consequence of tracking thresholds** | If the next tooth's peak drops sharply below the tracked threshold (e.g. 80 % of the last peak), that tooth is missed. A generated amplitude must therefore **change slowly with RPM** and must not step between teeth. A missing-tooth gap with a bigger swing is tolerated, because thresholds decay. | M (inference from S2/S3) |
| **Minimum amplitude** | About 150 mVpp (LM1815), about 160 mV ± hysteresis (NCV1124, S1). An ECU calibration may raise it in software at higher RPM (unverified). | H / L |
| **Input network, bias and clamp** | NCV1124: a series resistor (e.g. 20–22 kΩ) plus an internal clamp at about ±12 mA. Inputs up to ±250 V with 22 kΩ (S1). LM1815: an external 18 kΩ plus a clamp (S2). The ECU inputs clamp internally, so a very high Vpp is not needed for function. | H |
| **Open/short diagnostics** | NCV1124 DIAG: raises a bias current about 50 % and checks whether the comparator flips at V_RS = 0. This **infers the sensor resistance from a DC bias current** (S1). So an ECU can tell an open circuit or a wrong DC resistance from a DC bias test. Some PCMs apply no DC pull-up on a VR input at all (S25). | H (IC) / L (per OEM) |
| **Load across pins** | Ringing or double zero crossings are fixed with about 10 kΩ across VR+/VR− (S23). Some ECUs fit such a load, so the source must drive about 10 kΩ. | M |

**Implication for the emulator**:

- present a DC path of about 0.2–2 kΩ between the two VR pins (a "fake coil resistance");
- add no DC offset of its own across the pair;
- be bipolar about the zero line;
- have a selectable polarity;
- change amplitude smoothly.

[M]

### 1.3 Ways to generate a VR signal from the MCU

**MCU fact check.**

- The ESP32-S3 and ESP32-P4 have **no DAC peripheral**. The IDF peripheral index lists `dac` only for the classic ESP32. [H] S16, S17
- Both chips have:
  - **SDM** (sigma-delta, 8-bit "simple DAC" with an external active low-pass filter) [H] S18;
  - LEDC/MCPWM PWM;
  - I2S with DMA;
  - RMT.
- The P4 also has **PARLIO**, a parallel DMA output. [H] S16
- An analog waveform therefore needs either a filtered PWM/SDM channel (slow) or an **external DAC** fed over I2S or SPI.

| Option | How | Fidelity | ECU compat. | Cost / complexity | Timing coupling to edge engine |
|---|---|---|---|---|---|
| A. **Bipolar square / trapezoid, edge-driven** | The existing timer GPIO edge switches the output between +A and −A. A fixed RC/slew limit gives a trapezoid. A is set by a slow DAC (SDM/PWM + LPF, or I2C/SPI DAC). | Low–med. Zero crossings exact; shape not sinusoidal. | Good for zero-crossing ECUs. **Bosch's own µLC HIL simulates "inductive" as ±12 V levels** (S5) [H]. Risk: ECUs that check the waveform shape or peak ratios (unknown). | Low | Edges remain timer-exact. The amplitude path is slow (ms) and outside the ISR. |
| B. **Edge-driven analog shaper** | As A, followed by an integrator or band-pass that turns each edge into a smooth half-wave. | Medium. More VR-like. | Good. A filter phase shift that depends on RPM moves the zero crossing (µs-scale); it needs analysis or compensation. | Low–med | Edges are timer-driven, but the crossing has an RPM-dependent delay. |
| C. **Per-tooth synthesised waveform (DDS/stream)** | Samples are generated from the tooth table and streamed by I2S/PARLIO DMA to an external DAC (≥ 192 kS/s). | High: real VR shape, gap signature, amplitude curve. | Best. | Medium–high (DAC, buffer management, CPU) | **A second time base.** The I2S clock is not the 40 MHz edge timer. Crank/cam phase alignment and RPM steps must be generated in the stream, not by the ISR. Sample quantisation is ≥ 5 µs at 192 kS/s; sub-sample crossings come from interpolated samples, but this needs validation. |
| D. **Transformer-coupled output** (on top of A/B/C) | Amp → step-up transformer → floating VR pair. | n/a (output stage) | Truly floating. The winding resistance looks like a coil to DC-bias diagnostics. | Medium (magnetics) | **Fails at low frequency.** A cam VR with 1 tooth per 720° at 150 rpm is about 1.25 Hz, and 60-2 at 150 rpm is about 150 Hz. Unsuitable for cam VR and for the cranking crank. [M] (physics; the hobby sound-card transformer approach found only on Scribd). |
| E. **DC-coupled differential (bridge) amplifier**, optionally on an isolated rail | Two op-amps driven in anti-phase (or a fully differential stage) on ±15 V or ±24 V. A series R of about 300–1000 Ω emulates the coil. | n/a (output stage) | Works to 0 Hz (cam at cranking). A floating option needs an isolated DC-DC for each VR channel. | Medium | None |
| F. **Amplitude scaling with RPM** | A(rpm) curve per channel in the profile; the DAC is updated at about 100 Hz–1 kHz with a slew limit. | Needed with A–C. | Required for adaptive thresholds (1.2). | Firmware only | Outside the ISR. Interpolated by the RPM task. |

Amplitude range to target: **about 0.1 Vpp to about 30 Vpp** (±15 V) covers the thresholds of every IC
found (S1–S3) with margin. ECU inputs clamp at a few volts through 18–22 kΩ (S1, S2), so 100+ Vpp
only stresses the clamps and is not needed for functional bench work. [M] Optional high-voltage
mode: open question Q3.

### 1.4 Can one universal VR output serve all the listed ECUs?

**Probably yes, for function**, with a DC-coupled differential output and these settings per
channel [M/L; there is no OEM input-stage data for MEDG17.9.8, MCM or MR, see Q1]:

- **Amplitude curve**: Vpp against RPM (table, interpolated), with a minimum and maximum. Plus a "cranking low" test preset.
- **Polarity**: normal or inverted. This selects which digital edge becomes the negative-going zero crossing.
- **Shape**: square/trapezoid (A), shaped (B) or synthesised (C, later). Plus a gap-amplitude factor (C only).
- **Output reference**:
  - floating (isolated rail);
  - VR− tied to ECU sensor ground (single-ended ECUs);
  - VR− biased to a DC level (bench experiments only).
- **Emulated coil resistance**: a fixed series R of about 500 Ω, or switchable 300 Ω / 1 kΩ, so that ECU DC-bias open/short diagnostics see a plausible coil. No DC offset across the pair.
- **Output enable / open-circuit simulation**: a relay or switch. Useful for fault-code testing.

Trucks (Actros MR, MP1–MP3) with **VR on both crank and cam** need **two VR channels**. The cam VR
must work down to about 1 Hz, which rules out the transformer for the cam (option D). [M]

---

## 2. Hall-effect and digital crank/cam inputs

### 2.1 What sensors present to the ECU

| Interface | Evidence | Typical use | Conf. |
|---|---|---|---|
| **3-wire open-collector/open-drain** (Vcc, GND, OUT). **The ECU supplies the pull-up.** | Allegro ATS16301, A16100, ATS679, ATS694/696, ATS601/675: all open-drain OUT (S8–S10). ATS16301: Vcc 4.4–24 V; reverse output limited to −0.5 V with R_PU ≥ 1 kΩ (S8). Bosch HA-D 90: "open collector for 1 kΩ", supply 5–18 V (S6). | The dominant crank and cam Hall interface in cars | H |
| **Pull-up voltage** | Set by the ECU, usually 5 V. Sometimes 12 V (battery) or an 8 V sensor supply. The sensor's own supply (5/8/12 V) is independent of the pull-up rail (S24, forum and vendor notes). ATS694 is characterised at V_PU = 5 V, R_PU = 1 kΩ (S9). | — | M (rail per OEM: L) |
| **Pull-up strength** | About 1–4.7 kΩ in aftermarket ECUs. A weak pull-up degrades high tooth counts (S24). | — | L |
| **Polarity (tooth = high or low)** | A **build option of the sensor**. Allegro offers "LT = low opposite target tooth" (S8). Bosch HA-D 90 is "active high" (S6). There is no universal rule, so polarity must be selectable. | — | H (that it varies) |
| **Pulse-width protocol (speed + direction)** | ATS694: one fixed pulse per tooth, **45 µs forward, 90 µs (or 135 µs) reverse**, open-drain (S9). Bosch µLC emulates "DG23i" (5 V idle, 0 V for 45/90 µs) and "TLE4953" (0 V idle, 5 V for 60/120 µs) (S5). This is used with start-stop or direction-sensing crank sensors (S7: "with or without direction detection"). | Newer petrol engines with start-stop (OEM mapping unknown) | H (protocol exists) / L (which ECUs) |
| **Push-pull/totem-pole 5 V** | No primary crank/cam sensor found with a push-pull output. The bench simulators (S5) output 0/5 V levels. A push-pull source driving an ECU input that has a pull-up still works when the source can sink the pull-up current and is not damaged by the pull-up voltage. | Simulators, some aftermarket ECUs | M |
| **2-wire current mode (about 7/14 mA)** | Infineon TLE4941plusC: a two-wire current interface with a 7 mA level, read across R_M (e.g. 75 Ω) in the ECU (S11). The 14 mA level comes from secondary summaries [M]. TLE4955C: two-wire PWM current, transmission/ABS (S12). | **Wheel speed / transmission**, not normally crank/cam | H (exists) / M (not crank/cam) |

### 2.2 Make and family mapping (uncertain)

| Target | Crank | Cam | Conf. |
|---|---|---|---|
| Kia/Hyundai GDI with Bosch MEDG17.9.8 | VR (user-stated) | Hall, 3-wire (aftermarket listings for Hyundai/Kia cam sensors show 3-pin Hall) | crank: user; cam: L |
| Mercedes Actros MP4/MP5 (MCM) | VR (user-stated) | VR (user-stated for MP1–MP3; MP4/MP5 cam unverified) | L |
| Mercedes MR/PLD (MP1–MP3) | VR | VR | user-stated |
| VAG, BMW, PSA, Toyota, Chinese makes, recent | Mixed. Recent petrol engines tend to use a differential Hall crank (with direction for start-stop) and a Hall cam. Older engines and many diesels use VR crank. Toyota traditionally uses VR for both crank and cam on many engines. | Mostly Hall | L (no primary source fetched; Bosch S7 confirms both Hall and inductive crank variants are current products) |

### 2.3 A universal digital (Hall-type) output per channel

```
            +5V_int  +12V_int (or VBAT)
               |        |
          [SW_PU5]  [SW_PU12]        (select: none / 5 V / 12 V internal pull-up, 1-2.2 kOhm)
               \       /
                R_pu ---+
                        |
ECU OUT pin  <--R_s(47-100 Ohm)--+--[TVS / clamp to ~36 V, reverse clamp]
                                 |
                       protected low-side switch (open-drain, current-limited 30-80 mA,
                                 |                thermal shutdown, rated >= 40 V)
                               GND (ECU sensor ground)
    optional high-side switch (push-pull mode) from 5 V, current-limited
    readback: divider -> MCU ADC/comparator (sense ECU pull-up voltage, detect short)
    timer GPIO -> (invert in firmware) -> gate drive
```

- **Modes**: open-drain with the ECU pull-up (default); open-drain with an internal pull-up of 5 V or 12 V (ECU without one, or bench scope); 5 V push-pull; pulse-protocol (fixed 45/90 µs or 60/120 µs pulses per tooth; firmware only). [M]
- **Polarity invert**: in firmware, as a per-channel flag in the profile. Nothing in hardware.
- **Auto-detect** (recommended): with the output off and the internal pull-up off, read the line through the readback divider. About 5 V means the ECU has a 5 V pull-up, about 8–12 V means a higher rail, about 0 V means no pull-up (offer the internal one). This avoids fighting the ECU rail. [L, design proposal]
- **Protection**:
  - The output must survive the ECU pull-up rail (≤ 12 V, or 24–28 V on trucks if a pull-up goes to battery) plus load dump on the harness.
  - Rate the switch and TVS for **≥ 36–40 V** [M, inferred from S13 clamp levels]. A truck harness on an unprotected 24 V bus needs more margin (Q5).
  - Survive reverse connection (sensor ground and signal swapped). The Allegro sensors themselves tolerate only −0.5 V at the output with R_PU ≥ 1 kΩ (S8), so ECUs do not expect more.
  - Survive a hard short to the 12/24 V rail (current limit plus thermal shutdown).
- **Sensor supply passthrough**: the ECU provides 5/8/12 V sensor supply. The generator should **not** use it (or only sense it, for a "sensor powered" indication), so it adds no load. [L]
- 2-wire current mode: optional and not needed for the listed crank/cam targets. It can be added later as a switched 7/14 mA current sink on the same connector. [M]

---

## 3. Power and I/O conditioning (later phase)

### 3.1 Supply from 12 V or 24 V vehicle power

- ISO 16750-2 load dump: [H] S13, S14, S15
  - Test A (unsuppressed): 79–101 V (12 V systems) and 151–202 V (24 V systems), 40–400 ms and 100–350 ms respectively, Ri 0.5–4 Ω and 1–8 Ω.
  - Test B (centrally suppressed): 35 V (12 V) and 58 V (24 V).
- On a bench PSU these events do not occur. On a vehicle, or on a truck battery with an alternator, they do. Design for **Test B on the board** (≤ 58 V) and leave Test A to a TVS or surge stopper in front. [M]
- Proposed chain: [M] S13, S14
  1. connector;
  2. fuse or PTC;
  3. reverse-polarity protection (ideal-diode controller, e.g. the LM74930-Q1 class from S13, or a P-FET);
  4. surge stopper (e.g. LTC4380, S14), or a TVS sized for 24 V Test B;
  5. wide-input buck (≥ 60 V rating) to 5 V;
  6. LDO or buck to 3.3 V.
- ISO 7637-2 pulses (1, 2a, 3a/3b) are covered by the same TVS, input LC and surge-stopper chain. [M] S14
- Budget: P4 board + 10.1" LCD + amps. The ±15 V rail for VR comes from the 5 V or 12 V rail through an isolated or charge-pump DC-DC, one per VR channel if floating outputs are chosen. [L]

### 3.2 Inputs for capture (real sensor or ECU signals)

| Input type | Conditioning | Conf. |
|---|---|---|
| Hall / digital 0–5 V or 0–12 V (up to 24 V) | Series R (10–47 kΩ) → divider → **Schmitt-trigger buffer or comparator with hysteresis** → MCU. Clamp diodes or TVS at the connector; ESD diode at the pin. Selectable threshold (about 1.5 V or 2.5 V for 5 V logic, about 6 V for 12 V) via divider choice or a DAC-set comparator. | M |
| Hall sensor powered from the bench | A switchable 5 V/12 V sensor supply with current limit, plus an internal pull-up to read an open-drain sensor | M |
| VR from a real sensor | **Use an automotive VR interface IC as the receiver**, e.g. **MAX9924/MAX9926** (differential, adaptive) (S3) or **NCV1124** (dual, ±250 V with 22 kΩ) (S1). This gives the same zero-crossing behaviour as the ECUs. An optional ADC tap through a divider captures the waveform shape (for the amplitude-curve learning in Q4). | H (ICs) / M (use) |
| Isolation | Optional: digital isolator or high-speed optocoupler for each capture group, to break ground loops (laptop USB + PicoScope + vehicle). The timing skew of the isolator must be characterised (tens of ns; well below the µs budget). | L |
| ESD and EMI | TVS/ESD diode at every connector pin; RC low-pass sized well above the max tooth frequency (6000 rpm × 60 = 6 kHz → corner ≥ 100 kHz). | M |

### 3.3 Level-shifted outputs and short-circuit protection

- Digital outputs: see 2.3 (a protected low-side switch is the universal element; 5 V push-pull is optional).
- VR outputs:
  - the op-amp needs a current limit and thermal protection;
  - the series coil-emulation resistor also limits fault current;
  - back-to-back TVS on each VR line to the chassis (rated ≥ 36–40 V).

[M]

### 3.4 Ground strategy

- **Hall/digital outputs**: common ground with the ECU sensor ground. A Hall sensor shares the ECU's sensor ground, and the signal is referenced to it. Run a dedicated sensor-ground wire per connector, not a chassis return. [M]
- **VR outputs**: DC-coupled and **floating by default** (isolated rail per VR channel or per VR pair). An ECU that ties VR− to its ground then defines the reference itself, and no ground loop forms. Selectable "VR− to GND" for single-ended ECUs that leave VR− floating. [M/L]
- **Host side**: USB/WiFi to the PC through a USB isolator or WiFi only when connected to a vehicle, to avoid ground loops through the laptop and scope. [L]
- A fully isolated design per channel is not justified for crank/cam. It costs DC-DCs and isolators and adds no function, apart from floating VR. [L]

---

## 4. Comparison and recommendation

### 4.1 Output architecture options

| Architecture | Covers | Pros | Cons | Verdict |
|---|---|---|---|---|
| U1. One "universal" pin per channel (an analog bipolar amp that can also do 0/5 V and sink a pull-up) | VR + Hall push-pull | One connector pin | An analog amp makes a poor open-drain. ECU pull-up and diagnostics confusion. Complex protection. | Not recommended |
| U2. **Per channel: VR driver + protected digital driver, selected by a relay or analog switch onto one connector pin pair** | VR, open-drain (ext/int pull-up), 5 V push-pull, pulse protocol | One harness per channel. Each stage is optimal. Off-state of the unused stage is clean. | Two output stages per channel | **Recommended** |
| U3. Separate fixed VR channels and separate Hall channels | Same | Simplest hardware | Wiring is changed per ECU. Channel count is fixed. | Acceptable fallback |

### 4.2 Recommended architecture (U2), per channel (crank, cam1, cam2, …)

```
                  profile/channel config (sensor type, polarity, pull-up, A(rpm), shape)
                                   |
 timer ISR edges (unchanged) --> GPIO_EDGE ----+-----------------------------+
                                               |                             |
                                     [Digital path]                    [VR path]
                          polarity XOR (firmware)        amplitude DAC (SDM+LPF or SPI/I2C DAC, slow)
                          protected low-side switch          |
                          + PU select (none/5V/12V)    bipolar switch/H-bridge sets +A / -A from GPIO_EDGE
                          + optional high-side (PP)         |
                          + readback ADC               slew/shape filter (option B), fixed
                                               |      differential amp (+/-15 V, floating rail)
                                               |      R_coil emu (~500 Ohm) + TVS
                                               |             |
                                        mode relay / analog switch (VR | DIGITAL | OFF/open)
                                               |
                                        connector: SIG / SIG- (VR-) / SGND / (sensor supply sense)
```

- **Edges stay timer-driven.** The ISR still toggles one GPIO per channel. Both VR (option A/B) and digital paths are derived from that edge, so **zero crossings keep the current timing accuracy**. Only the slow amplitude DAC is new, and it is updated from the RPM task (no ISR work; complies with `isr-rules`). [M]
- **Phase-2 fidelity upgrade (optional)**: option C (an I2S/PARLIO-streamed external DAC) for real VR shape and gap signature. It brings in a second time base and must be prototyped and measured against the timer edges before adoption. [M]
- **ESP32-S3 vs P4**: neither has a DAC (S16, S17). Both have SDM/LEDC for the slow amplitude path and I2S for option C; the P4 adds PARLIO. The board difference is limited to board files and `BoardCaps` (number of VR channels, presence of an amplitude DAC, mode switches). [H for peripherals; L for the mapping]

Candidate ICs:

- Use only these as **references**:
  - MAX9924/MAX9926 (S3) and NCV1124 (S1) as capture receivers and as a "golden ECU input" test fixture for loop verification;
  - LM74930-Q1-class ideal diode (S13) and LTC4380-class surge stopper (S14) for the supply.
- The researched sources did not support specific parts for the following. They are left to the hardware design step:
  - the protected low-side switch;
  - the analog switch or relay;
  - the bipolar amplifier;
  - the amplitude DAC.

### 4.3 What the profile/firmware must carry per channel (contract input for the architect)

| Field | Values | Notes |
|---|---|---|
| `sensor_type` | `vr`, `hall_od`, `push_pull_5v`, `pulse_protocol`, (`current_2wire` reserved) | Selects the hardware mode switch |
| `polarity` | `normal` / `inverted` | Digital: tooth = high/low. VR: which edge is the negative-going zero crossing |
| `pullup` | `ecu` (none), `int_5v`, `int_12v` | Digital only; auto-detect result shown in the UI |
| `vr_amp_curve` | list of (rpm, Vpp), min/max, slew limit | VR only. Presets: "cranking low", "typical car", "truck" |
| `vr_shape` | `square`, `shaped`, (`synth` later) | |
| `vr_reference` | `floating`, `vrminus_gnd` | |
| `vr_coil_r` | 300 / 500 / 1000 Ω (if switchable) | For DC-bias diagnostics |
| `pulse_protocol` | fwd width, rev width (µs), idle level | e.g. 45/90 µs (S9), 60/120 µs (S5) |
| `fault` | `none`, `open`, `short_gnd`, `low_amp` | Bench fault injection (DTC testing) |

Impact on the existing timing engine:

- no change to edge scheduling for VR A/B or digital modes;
- `pulse_protocol` needs a fixed-width pulse scheduled after each tooth edge, which is one extra compare event per tooth (check ISR budget at 6000+ rpm × 58 teeth);
- direction (reverse rotation) would be a new engine feature.

[M]

---

## 5. Risks

- An OEM ECU may validate VR waveform shape or amplitude against RPM in software, beyond the IC threshold logic. In that case option A (square) could set a plausibility DTC, and option C would be needed. [L]
- The tracking threshold (80 % of peak in LM1815, S2) can drop teeth if the amplitude steps. The firmware slew limit is mandatory. [M]
- 24 V truck harness: the ECU pull-ups or sensor supply may sit on higher rails than in cars. Verify before connecting the digital output to an MR/MCM (Q2). [L]
- Floating VR rails add isolated DC-DCs (cost and noise). Their ripple must stay well below the 4–45 mV arming thresholds (S2, S3) to keep low-amplitude tests clean. [M]

## 6. Open questions for the user

1. **Q1 (OEM input data).** Do you have wiring diagrams or pinouts (e.g. from WIS/EPC, or a Bosch ME/MED pinout) for MEDG17.9.8, the MCM (MP4/MP5) and the MR (MP1–MP3)? Specifically:
   - VR pin pairs and whether VR− is grounded inside the ECU;
   - sensor resistances;
   - the cam sensor type on MP4/MP5.
   Nothing authoritative was found online.
2. **Q2 (truck rails).** Is the bench truck ECU on 24 V, and are any sensor pull-ups or supplies at 24 V rather than 5 V?
3. **Q3 (VR amplitude ceiling).** Is about 30 Vpp (±15 V) enough, or do you want a high-voltage mode (e.g. 100+ Vpp) to stress ECU input clamps? A high-voltage mode needs a transformer or a high-voltage amp, and it is not needed for function.
4. **Q4 (real VR capture).** Can you capture a real VR crank signal (cranking, idle, about 3000 rpm) with the PicoScope for each target? That would calibrate the default `vr_amp_curve` presets and show the shape of the gap signature.
5. **Q5 (vehicle vs bench).** Will the generator ever be powered from a running vehicle or truck (alternator present), or only from a bench PSU and battery? The answer sets the load-dump design target (Test A or Test B).
6. **Q6 (channel count).** How many outputs of each kind at once? Proposal:
   - 1 crank and 2 cam channels, each switchable VR or digital;
   - 2 capture inputs (1 VR-capable, 1 digital).
7. **Q7 (direction sensors).** Any target ECU known to use a direction-encoding crank sensor (45/90 µs pulses, start-stop engines)? If so, `pulse_protocol` and reverse rotation move up in priority.
8. **Q8 (fidelity).** Accept phase 1 = edge-driven VR (square or shaped, timer-exact crossings), with true synthesised VR (I2S DAC) as an optional later step only if an ECU rejects it?
