# Headless hardware-design agents: research

Date: 2026-12-16. Method: web search plus GitHub API (stars, last push) and READMEs.
Confidence marks: [H] read from primary source today, [M] secondary or partial, [L] inferred or unverified.
The sandbox had no `gh`, `kicad-cli` or `ngspice`, so nothing here was run locally.

## 0. Bottom line

1. The strongest evidence says the best "KiCad MCP" is little or no MCP. A maintainer of one of the larger KiCad MCP servers
   (ProductOfAmerica/mcp-server-kicad) put it in maintenance mode in Oct 2026 after a controlled test. Plain Claude Code with
   KiCad installed and `kicad-cli` ERC/DRC/netlist checks got 18/18 single edits right. The same model with the 109-tool plugin got 3/18. [H]
2. Recommended stack: **code-as-source** (SKiDL or raw `.kicad_sch`/`.kicad_pcb` edits via skills), `kicad-cli` as the gate,
   a thin read-only KiCad MCP for review, Freerouting for non-critical nets, CadQuery or build123d for the enclosure, and
   ngspice for the analog stages.
3. Headless agents are good at netlists, ERC/DRC loops, BOM/part sourcing, parametric enclosures and exports.
   They are weak at placement, analog and isolation layout, and multi-unit symbol wiring. Those need human review or GUI steps.

## 1. KiCad: CLI and API layer

| Item | What it gives | Notes | Conf |
|---|---|---|---|
| `kicad-cli` (KiCad 9/10) | `sch erc`, `pcb drc`, `sch export netlist/pdf/svg/bom`, `pcb export gerbers/drill/pos/step/svg/pdf`, `pcb render` (raytraced PNG), `jobset run` | Official manual: https://docs.kicad.org/10.0/en/cli/cli.html (9.0 equivalent exists). KiCad 10 is current. Confirm flags with `-h` per subcommand. Some flag names came from a mirror only | H (existence), M (flags) |
| KiCad IPC API (`kicad-python`/`kipy` 0.9.3) | Live edit of an **open** PCB or schematic editor over a socket | Needs a running KiCad GUI (so Xvfb or WSLg on WSL2). The repo on GitHub is stale (2022). The PyPI package is current. Not truly headless | M |
| pcbnew SWIG Python | Scripted board edits and DSN/SES, offline | Being removed in the KiCad 11 era (mixelpixx plans to drop SWIG from 2027-01-01). Avoid new dependence | H |
| Direct file edit (`.kicad_sch`, `.kicad_pcb` s-expr) | Anything | Works well per the test above if verified by `kicad-cli` afterwards. Large files: search and patch, do not read whole | H |
| DSN export headless | Needed by Freerouting | Reported as a gap in KiCad 9 via CLI (third-party claim). The KiCad 10 status is unverified, so plan a GUI-free workaround (pcbnew SWIG `ExportSpecctraDSN`) or a one-click human step | L |

## 2. KiCad MCP servers

| Repo | Stars | Last push | License | Scope | Maturity / notes | Conf |
|---|---|---|---|---|---|---|
| https://github.com/mixelpixx/KiCAD-MCP-Server | 3972 | 2026-12-16 | MIT | Broad PCB design, KiCad 9 and 10, Python + TypeScript, JLCPCB tools | Active, most popular. Announced SWIG removal and KiCad 11 target from 2027. Its successor Konnect-EDA is closed-source | H |
| https://github.com/Orchis-ai-LLC/Konnect-EDA | 294 | 2026-12-07 | closed (free for individuals) | 228 tools, Rust, KiCad 10 IPC plus `kicad-cli`, schematic + layout + routing + ERC/DRC + JLCPCB | Beta. Licence terms matter if the project becomes commercial | M |
| https://github.com/oaslananka/kicad-mcp-pro | 305 | 2026-12-16 | AGPL-3.0 | Read-only review profile by default (25 tools), `build` profile writes, `release` for fab outputs; ERC/DRC, DFM, BOM, JLCPCB catalog | Active, CI, security scorecard. "First-pass assistant, not sign-off." Its own page admits some features are GUI-only. Coverage figures on the page are inconsistent. AGPL | H |
| https://github.com/ProductOfAmerica/mcp-server-kicad | 15 | 2026-11-19 | GPL-3.0 | 109 tools, schematic + PCB + libs + ERC/DRC + exports, KiCad 9/10 | **Maintenance mode** since Oct 2026, recommends plain Claude Code instead | H |
| https://github.com/lamaalrajih/kicad-mcp | 543 | 2025-10-17 | MIT | Mostly read-only: project analysis, DRC, BOM, visualisation | Stale 14 months | H |
| https://github.com/MJP-Sys/kicad-mcp-server | 2 | 2026-03-23 | MIT | small | Not worth it | H |
| `kicad-mcp` (PyPI, IPC API) and `kicad-buddy` (PyPI) | n/a | n/a | n/a | IPC-based, one instance per editor; CLI exports | Unchecked | L |

Field report (JLCPCB blog, Claude Code plus kicad-mcp-pro): https://jlcpcb.com/blog/kicad-mcp-how-to-design-a-pcb-with-claude-code [H]
- Schematic built from a 16-net netlist in one call with ERC clean, but ERC did not prove the schematic matched intent.
  The author added a separate pin-by-pin netlist comparison.
- The server had no autorouter. Claude wrote its own A* router, which violated edge clearance (0.35 mm vs 0.5 mm rule).
- Auto-layout stacked three op-amp units on one spot and the server could not wire multi-unit parts.
- Fragile live-API sessions: a second KiCad window or a modal dialog stalled calls. Board not fabricated or bench-tested.

## 3. Code-as-schematic tools

| Tool | Stars / last push | KiCad output | MCP? | Fit | Conf |
|---|---|---|---|---|---|
| SKiDL https://github.com/devbisme/skidl (MIT) | 1759 / 2026-11-09 | Netlist and `.kicad_sch` generation (schematic generator quality varies, no real layout) | No official. Third-party MCPs and a Claude skills plugin exist (https://github.com/nickkraakman/skidl-skills, 29 stars) | Best fit: Python, diffable, ERC in SKiDL plus KiCad | M |
| atopile https://github.com/atopile/atopile (MIT) | 4207 / 2026-10-14 | Compiles `.ato` to `.kicad_pcb`/netlist; constraint solver picks parts; layout done in KiCad | Agent integration claimed in docs, not verified. Third-party `atoplace` (3 stars) auto-places | Good for power and passive-heavy boards; own language to learn; part picking leans on its library | M |
| circuit-synth https://github.com/circuit-synth/circuit-synth (MIT) | 302 / 2026-03-08 | Python to KiCad project via `kicad-cli` (KiCad 8+) | Claims agent/MCP-style tooling, not verified | Small project, stale 9 months | L |
| tscircuit https://github.com/tscircuit/tscircuit (MIT) | 3195 / 2026-12-16 | React/TSX, own web ecosystem; KiCad import/export utilities exist; own autorouter (https://github.com/tscircuit/tscircuit-autorouter, 103 stars) | Not verified | Different toolchain (Node). KiCad round-trip is a second-class path | L |
| JITX (commercial) | n/a | Own flow, exports to other EDA | Not checked | Paid; skip | L |

Judgement: SKiDL or direct s-expression edits keep KiCad as the single source of truth, which the 40-pin mating,
LCD outline and later hand edits all need. atopile is the credible alternative if the user wants constraint-driven
part selection. Pick one before the first schematic; do not mix.

## 4. Autorouting

| Tool | Facts | Fit | Conf |
|---|---|---|---|
| Freerouting https://github.com/freerouting/freerouting (GPL-3.0) | 2387 stars, v2.6.0 (2026-11-25), pushed 2026-12-16. CLI: `-de board.dsn -do board.ses`, headless docs in `docs/command_line_arguments.md` | Fine for digital, low-speed, power-via-pour. Needs DSN export and SES import (see section 1 gap). Net-class exclusion lets it skip GND/power | H (CLI), L (KiCad 10 headless DSN) |
| Trouting (KiCad 9/10 plugin) https://forum.kicad.info/t/trouting-a-new-autorouter-plugin-for-kicad-9-and-10-looking-for-testers/72457 | Tester call, new | Not mature | M |
| Agent-written routers | The JLCPCB field report shows the failure mode (rule violations) | Avoid | H |

For this board: route the isolation barrier, transformer sections, 24 V input and analog zone by hand or with human review. Autoroute only the digital fan-out.

## 5. Parts, symbols and footprints

| Source | Facts | Conf |
|---|---|---|
| KiCad official libraries | Bundled with KiCad. Default for connectors, passives, SOIC, etc. | H |
| easyeda2kicad https://github.com/uPesy/easyeda2kicad.py | 1815 stars, last push 2026-04-08. Converts LCSC/EasyEDA parts to KiCad symbol, footprint and 3D model by LCSC ID. Footprints need a visual check | H |
| JLCPCB/LCSC MCPs | https://github.com/Averyy/pcbparts-mcp (168 stars, MIT, active; JLCPCB/LCSC + Mouser + DigiKey search, EasyEDA/KiCad compatibility info); `@jlcpcb/mcp` on npm (search plus KiCad conversion); `jlcpcb-search-mcp` (PyPI); mageoch `lcsc-mcp-server` (needs JLCPCB API creds); https://github.com/l3wi/jlc-cli (15 stars, not MCP) | M |
| Octopart/Nexar, DigiKey, Mouser APIs | Reachable through kicad-mcp-pro with credentials (per its page) or via pcbparts-mcp. Nexar needs an account and key | M |
| SnapEDA / Ultra Librarian | Web download, login required. Not headless-friendly | M |

Rule for agents: prefer KiCad libs, then LCSC via easyeda2kicad. Every imported footprint must be checked against the datasheet
land pattern. Mains and automotive creepage is not captured by a library.

## 6. Headless CAD

| Tool | Facts | MCP | Fit | Conf |
|---|---|---|---|---|
| CadQuery https://github.com/CadQuery/cadquery | 6311 stars, pushed 2026-12-13. Python on OpenCASCADE, STEP/STL/SVG export | `cadquery-mcp` (PyPI, from cadquery-contrib/mcp-server, export tool with STEP/STL/DXF); `rishigundakaram/cadquery-mcp-server` (22 stars, stale since 2025-06); `caid-mcp` (PyPI) | Best for scripted parametric parts | M |
| build123d https://github.com/gumyr/build123d | 4150 stars, pushed 2026-12-16. Cleaner Python API, same OCC kernel | https://github.com/pzfreo/build123d-mcp (201 stars, Apache-2.0, active, pushed 2026-12-11) | Recommended: modern API, good agent ergonomics | H (repo), M (MCP quality) |
| FreeCAD headless | `freecadcmd` plus Python. Assemblies and TechDraw available | https://github.com/spkane/freecad-addon-robust-mcp-server (300 stars, Apache-2.0, headless mode, no screenshots there); proximile/FreeCAD-MCP (7 stars) | Heavier. Use only if assembly constraints or FEM are needed | M |
| OpenSCAD | CLI renders STL/PNG. CSG only, no STEP | petrijr/openscad-mcp (4 stars) | Quick checks only. Weak for STEP exchange | M |

Do not need an MCP for CAD: a skill that runs `python enclosure.py` (build123d) then exports STEP/STL and PNG is simpler and
reproducible. Use the MCP only if interactive iteration pays off.

KiCad to enclosure: `kicad-cli pcb export step --subst-models` (flags to verify) gives a STEP of the populated board, which
build123d/CadQuery can import (`import_step`). Pin-header and display STEPs come from vendors (Waveshare publishes STEP/DXF
for its boards, not checked here [L]) or are modelled as simple envelopes from datasheet dimensions.

Fit checks without a GUI, all scriptable in OCC: boolean intersection volume of PCB-stack versus enclosure (expect 0),
minimum distance via `BRepExtrema`, wall thickness and screw-boss clearance asserts, and bounding-box checks against the LCD outline.
Render PNGs of sections with CadQuery/build123d exporters or `kicad-cli pcb render` for the board.

## 7. Verification loops without a GUI

| Gate | Tool | Pass criterion |
|---|---|---|
| ERC | `kicad-cli sch erc --severity-all --exit-code-violations` | 0 errors, every warning waived with a reason |
| Intent check | Netlist diff versus a netlist generated from the SKiDL source or from a hand table | Pin-by-pin identical (ERC alone misses wrong nets) |
| DRC | `kicad-cli pcb drc --severity-all --exit-code-violations` with the fab's rule file | 0 violations, 0 unconnected, including clearance on the isolation barrier |
| Review renders | `kicad-cli sch export pdf/svg`, `pcb export svg/pdf`, `pcb render` PNG | Human reads them (section 9) |
| Fab outputs | gerbers, drill, pos, BOM through `kicad-cli jobset run` | Files produced, JLCPCB upload parsed OK |
| DFM | JLCPCB capability limits as a rules file (trace/space, drill, annular ring, edge clearance); kicad-mcp-pro has DFM tools | No violations (JLCPCB rules page: https://jlcpcb.com/capabilities/pcb-capabilities, [M]) |
| SPICE | ngspice batch. Wrappers: `spicebridge` (28 tools, ngspice, AC/transient/DC, Monte Carlo) and `spicelib-mcp` on PyPI; also PySpice or plain `ngspice -b`. [M] Source/licence not checked | See below |
| Mechanical | OCC interference script (section 6) | Intersection volume 0, min gap at least N mm |

SPICE targets for this board: transformer VR output (coupled-inductor model with leakage, winding resistance, source impedance,
load of an ECM input) for amplitude versus frequency and droop at low and high RPM; 8-32 V input protection (reverse polarity, load-dump
clamp such as ISO 7637-2 pulse 5 with a TVS model, with the vendor SPICE model); open-drain Hall edge rate; level-shifter propagation.
SPICE gives pass/fail numbers only if the user supplies model parameters. TVS and transformer models come from datasheets and are approximate.
Simulation cannot replace a bench test on a real ECM.

## 8. Recommended team (for `.claude/agents/`)

Follows the existing rules in AGENTS.md: each agent owns its paths, returns compact JSON, no model override in dispatch.

| Agent | Role | Tools / MCP | Skills to write | Owns |
|---|---|---|---|---|
| `hw-architect` (or reuse `architect`) | Board contract: header pin map, nets, power budget, outline and mounting-hole table, interface to firmware `BoardCaps` | Read, Write, Bash | `board-contract-hw` | `hardware/contract/*.md` |
| `hw-schematic` | Source schematic (SKiDL or `.kicad_sch`), symbol/footprint selection, ERC, netlist diff | Bash (`kicad-cli`, python), optional kicad-mcp-pro in review mode, pcbparts-mcp | `kicad-schematic`, `part-sourcing` (library-first rule), `erc-gate` | `hardware/sch/`, `hardware/lib/` |
| `hw-pcb` | Outline, placement plan, routing, DRC, gerber/BOM/pos | Bash (`kicad-cli`, Freerouting jar, pcbnew python), build or release profile only on request | `kicad-pcb`, `drc-gate`, `freerouting-flow`, `jlcpcb-dfm` | `hardware/pcb/`, `hardware/fab/` |
| `hw-sim` | SPICE of transformer VR stage, protection, edges; produces plots and a pass/fail table | Bash (ngspice), spicebridge or spicelib-mcp optional | `spice-vr-stage`, `spice-protection` | `hardware/sim/` |
| `mech-cad` | Parametric enclosure (build123d), STEP/STL, fit checks, renders | Bash (python venv), build123d-mcp optional | `enclosure-cad`, `step-fit-check` | `hardware/mech/` |
| `hw-reviewer` (maps to `refuter`) | Adversarial read of schematic against datasheets and ECM interface: intent, pinout, polarity, isolation | Read-only, kicad-cli exports | reuse `refute-lenses` plus HW lens | none |
| `scribe` (existing) | Writes the bench-verification and ordering guide | existing | existing | docs |

Keep it to 4 new implementers (schematic, pcb, sim, mech) plus a hardware lens for `refuter`. Do not add a "BOM/ordering" agent; the user orders.

### Loop E (hardware), analogous to A-D

1. E1 Schematic: ERC clean plus netlist diff against the contract. NOT-RUN if `kicad-cli` is missing.
2. E2 Simulation: ngspice cases pass the numeric limits in the contract.
3. E3 PCB: DRC clean (0 errors, 0 unconnected) with fab rules, board outline and mounting holes match the contract table.
4. E4 Manufacturability: gerber/drill/pos/BOM generated; JLCPCB rule checks pass; every BOM line has an LCSC or other part number.
5. E5 Mechanical: STEP of board plus LCD plus enclosure has zero interference and meets the min-gap numbers.
6. E6 Renders: schematic PDF, PCB top/bottom render, enclosure PNGs written to `hardware/review/` for the human.
Report format: same compact JSON. Items that only a physical build can show (EMC, isolation test, real ECM response,
fit of the header) are listed as **deferred hardware-only**, never as passed. Wire it into `tools/run_pipeline.sh` as loop E.

### Human gates

- G1 After the contract (header pinout and board outline vs LCD STEP/DXF): the user confirms the pin map and mounting holes.
- G2 Schematic PDF review by the user (or a second reviewer) before layout begins. Highest-value gate: nets, polarity, isolation barrier.
- G3 PCB review: top/bottom renders, 3D view, and a placement check of the transformer, protection and header zones. GUI KiCad open once.
- G4 3D fit review of the enclosure STEP against the actual LCD module (physical caliper check of the real boards).
- G5 The user places the order (prototype run first, small quantity). Agents never order.
- G6 Bench bring-up: PicoScope capture of VR output on the bench through the existing `capture-analyse` flow.

## 9. Known limits (step in by hand or GUI)

- Placement quality: agent placement is overlap-checked but not electrically sensible (decoupling distance, transformer orientation).
  Expect the user to place the key parts in the KiCad GUI once; the agent then routes and checks.
- Analog and isolated sections: no autorouter understands the isolation gap (creepage and clearance across the VR transformer,
  slots, no copper or silk across the barrier). Set rules by net class and keepouts, and check by DRC plus a visual.
- Multi-unit symbols, hierarchical sheets and power-flag handling are the most error-prone parts for MCP writers.
- ERC passes wrong designs. The netlist diff and the datasheet review are the real intent checks.
- Footprints from easyeda2kicad, SnapEDA and similar: land patterns and pad-1 marks can be wrong; 3D model offsets are often wrong.
- Live IPC editing requires a running KiCad; modal dialogs and second windows stall it. Prefer file edits plus `kicad-cli`.
- SPICE: transformer parasitics and ECM input impedance are unknown for the target ECMs, so results are bounds, not guarantees.
- Automotive protection (load dump, ISO 7637 / ISO 16750) compliance cannot be proven by simulation; this is a bench task.
- MCP churn: KiCad-MCP projects change fast (one entered maintenance mode, another is going closed-source, SWIG dependency is ending). Pin versions.

## 10. Setup on WSL2 (Ubuntu), plan only, not executed

1. KiCad 10 (or 9) with CLI: `sudo add-apt-repository ppa:kicad/kicad-10.0-releases && sudo apt update && sudo apt install kicad` (PPA name
   to verify at https://www.kicad.org/download/linux/). Use `kicad-cli` only; no display needed. Fallback: the official Docker image `kicad/kicad:10.0`.
   If the IPC API or pcbnew GUI is ever needed: WSLg is available on Windows 11, or `xvfb-run`.
2. Python env: `python3 -m venv .venv-hw && pip install skidl build123d cadquery easyeda2kicad kicad-python spicelib`. Pin versions in
   `hardware/requirements-hw.txt` (do not mix into the firmware `requirements.txt`). CadQuery and build123d both pull OCP wheels; install
   one or the other per venv if a conflict occurs.
3. `sudo apt install ngspice openjdk-21-jre-headless` (Freerouting jar: download the release from https://github.com/freerouting/freerouting/releases, v2.6.0).
4. Optional MCP entries in project `.mcp.json` (examples, verify package names at install time):
   - `kicad-review`: `uvx kicad-mcp-pro` with `KICAD_MCP_PROFILE` left at read-only default, `KICAD_CLI_PATH=/usr/bin/kicad-cli`
     (env var names per the project's docs, [M]).
   - `parts`: https://github.com/Averyy/pcbparts-mcp (or the JLCPCB MCP) for LCSC search.
   - `cad`: `uvx build123d-mcp`, optional.
   - `spice`: `uvx spicebridge` or `uvx spicelib-mcp`, optional.
   Keep write-capable profiles off by default; grant per cycle. Avoid AGPL code in any redistributed tool (kicad-mcp-pro is AGPL; fine for local use).
5. Repo layout: `hardware/{contract,sch,pcb,lib,sim,mech,fab,review}`, agent files `.claude/agents/hw-*.md`, `mech-cad.md`,
   skills under `.claude/skills/`. Add `tools/run_hw.sh` and a loop-E entry in `run-pipeline`.
6. Add to the locked-areas list: verified `hardware/pcb/*.kicad_pcb` after fabrication, and `hardware/fab/` for released gerbers.

## 11. Risks

1. An MCP bet may age badly (maintenance mode, licence change, KiCad 11 move). Mitigation: file-first, CLI gate, MCP optional.
2. Silent electrical errors that ERC and DRC pass (wrong pin map to the ESP32 header, wrong polarity on the transformer secondary, swapped Hall output).
   Mitigation: contract table, netlist diff, adversarial hardware review, human G2.
3. Isolation and automotive input protection are safety-relevant; a plausible-looking agent design can be unsafe. Treat them as human-reviewed.
4. 3D mismatch with the Waveshare 10.1" and Guition 4.3" modules because vendor STEP files may be missing or approximate. Measure the real boards.
5. Fab surprises: JLCPCB capability, basic/extended part stock, and assembly offsets. Use fab previews before ordering.
6. Windows/WSL path and display issues for KiCad GUI steps.
7. Cost and context: tool-heavy MCPs inflate context (the maintainer's test saw 1.8x). Prefer skills plus CLI.

## 12. Open questions for the user

1. SKiDL (Python source) or atopile (constraint language) or direct KiCad file editing as the schematic source of truth?
2. KiCad 10 or 9 (JLCPCB's built-in importer and your own machine's version)? Do you already have KiCad on Windows that must stay compatible?
3. Do you accept a one-time GUI placement session for the PCB, with agents handling everything else?
4. Which fab and assembly service (JLCPCB, a local Egyptian house)? This sets DFM rules and the LCSC-first parts policy.
5. Do you have STEP/DXF for the Waveshare 10.1" and Guition 4.3" boards, or should the agent model envelopes from measured dimensions?
6. One board for both LCD boards (pin-compatible headers), or two variants?
7. Is closed-source or AGPL tooling acceptable (Konnect-EDA, kicad-mcp-pro), or must everything be MIT/Apache/GPL-compatible?
8. Transformer model: which part and datasheet (leakage, DCR) will SPICE use, and is a bench-measured model available later?
9. Creepage/clearance target across the VR isolation barrier (working voltage from the 24 V truck rail and the ECM side)?
10. How strict should loop E be about NOT-RUN items when `kicad-cli` is absent in cloud sessions (the `signal-generator` cloud environment)?

## 13. User decisions (2026-12-16)

| # | Decision |
|---|---|
| 1 | The user must be able to open and edit the design in the KiCad GUI, and agents must continue from the user's edits. SKiDL writes KiCad 6–10 schematics one way only (code → KiCad; no documented import of a hand-edited `.kicad_sch` back into SKiDL). **Source of truth: the KiCad project files** (`.kicad_sch`, `.kicad_pcb`, text S-expressions), edited by agents directly or through scripts, checked with `kicad-cli`. SKiDL at most for generating a first block netlist. Pending the orchestrator's recommendation being accepted |
| 2 | KiCad version: the user installs whatever is recommended on both computers (one stable major version everywhere) |
| 3 | One manual GUI placement session accepted |
| 4 | Outputs: Gerbers plus every source file a supplier needs; a local Egyptian fab is being looked for. The enclosure CAD source and STEP/STL must be delivered for 3D printing at any provider |
| 5 | Board STEP/DXF files: the user tries to get them later; otherwise measurements plus photos |
| 6 | Two enclosures at different stages: a Guition S3 "limited" unit (Hall CRANK, CAM1, CAM2 and one VR crank, on banana breakouts) and the full P4 unit |
| 7 | **No KiCad MCP servers.** Claude Code plus `kicad-cli` only |
| 8 | Transformer SPICE model after a part is chosen and measured on the user's UNI-T UT622E LCR meter |
| 9 | Isolation spacing proposed by the architect (plan 18.a) |
| 10 | Loop E reports NOT-RUN wherever `kicad-cli` is absent (same rule as loops A–D) |
