# G6 refute: signal-correctness lens (diff c18-base..c18-B5, plan 18 rev 3)

Result: no critical and no major findings. One minor finding.

## Findings

### S-1 (minor): a typed phase at or near the end of the domain is refused instead of wrapping to 0

```
severity: minor
where:    studio/src/main.js:168-169; contracts/editor/README.md:368 (ch{c}-phase = SetPhase{sg_units_from_mdeg(c, typed)});
          core/sig_edit/View.cpp:25-30 (unitsFromMilliDeg returns 0..65536); core/sig_edit/Ops.cpp:212-213 (SetPhase a > 65535 -> BadArgument)
scenario: crank lane, type phase "360" (or anything from 359.9945 deg up) -> unitsFromMilliDeg(0, 360000) = 65536
          (359999 mdeg also gives 65536) -> SetPhase{65536} -> BadArgument, and the phase is left unchanged.
          On a cam the same happens from 719.989 deg up. 360 deg on the crank is the same phase as 0, so the user
          sees a refusal for a valid phase. The signal is not wrong; the edit is refused.
evidence: verified. Scratch probe printed unitsFromMilliDeg(0,359999)=65536 and unitsFromMilliDeg(1,719999)=65536;
          Ops.cpp:213 refuses a > 65535. The page follows the contract row, so the gap is in the contract mapping.
fix:      in the page's phase handler (or in the contract row), reduce the converted value mod 65536 before
          SetPhase. Paint fields must keep 65536, because 65536 is a valid PaintLevel end.
```

## Checked and found correct (with evidence)

| Area | What was checked | How |
|---|---|---|
| Strong guarantee | Every refusal leaves `work` and `revision` unchanged; candidate built in `scratch`, copied only on Ok (Ops.cpp:253-268) | Scratch harness, 3 seeds, 320,000 random ops/undo/redo/drags (210,000 refusals): 0 changes on refusal |
| Pool room before shift | `setMode` windows and `paintLevel` count first (`domainEdges(...nullptr...)`, `paintEdges(pt,nullptr)`), `runOp` checks `free_words` before `resizeWords`; `free_words` comes from `p`, so `scratch` cannot overflow | Read; harness under ASan+UBSan with pool-full states reached: no fault |
| PaintLevel | Merge of old edges, `a`, `b & 0xFFFF`; `b = 65536` wraps to candidate 0; `initial_high = W'(65535)` | Brute-force 65,536-entry level array oracle on 39,472 accepted paints (a=0 and b=65536 cases forced at 10 %): 0 mismatches |
| Editor minimum | `windowsTooFine` covers the wrap pair; crank 4 units -> compiled 2 units in a 720 cycle (`(v+1)>>1` keeps a 4-unit gap at 2, wrap included) | Harness: after every accepted PaintLevel/EdgeMove on a channel that was not already fine, the compiled gap of that lane is >= 2 and `vrCheck` is Ok: 0 failures |
| Conversion to windows | `domainEdges` matches `genTeeth` sub-slot levels (High runs whole tooth, Missing low, Teeth `j < num`); edge at 0 emitted when first != last; `initial_high` = last sub-slot | Read against Compile.cpp:63-91; harness lane check below |
| Preview vs compile | Preview lanes are drawn from `sg_compile` events (main.js:47-68), so they are the compiled signal by construction. Edit lanes are `domainEdges` without phase/invert | Harness: for every accepted op, compiled level at each of 65,536 units equals domain level at (u - phase) xor invert, exactly for every cam and a 360-cycle crank; crank in a 720 cycle within the documented 1-unit rounding (plan 6.3). 174,000 lane checks, 0 failures |
| Constant channel | Paint 0..65536 gives 0 edges; compile emits one event at 0 with the base state (Compile.cpp:185-190), so preview shows HIGH correctly | Read |
| Undo/redo ring | Drop-oldest index arithmetic at `count == cap`; equal candidate makes no snapshot | Read; harness with cap 8 and random undo/redo: `work` always valid and round-trips |
| Fixed width | `snapUnits`, `unitsFromMilliDeg`, `milliDegFromUnits` form products in uint64; `runSum` uint16 truncation is unreachable (a valid missing channel has teeth <= 16384, plus one run <= 16383 is < 65536) | Read and arithmetic |
| ProfileJson | Iterative 3-pass parser; syntax runs to the end first (syntax beats version: `"version": 2,` -> JsonSyntax); depth 16 accepted, 17 refused; `1.0` -> JsonVersion; `01` -> JsonSyntax; lone surrogate -> JsonSyntax; pair decoded; `-0`, `6e1`, 65536 -> JsonShape | Scratch probes, each status printed |
| Losslessness | JSON and record v1 round trip equal (`profilesEqual`) for every accepted state | Harness: 0 failures over ~94,000 states; 300,000-case mutation fuzz of canonical text under ASan+UBSan: no fault, every accepted text re-emits and re-parses equal |
| WASM adapter | Ranges checked on 32-bit values before narrowing (`code`, `ch` <= 255, `index`, `text_len` <= 65535; `a`, `b`, `c` passed whole to core range checks); every state function is BadArgument / 0 / -1 before `sg_new` | Read siggen_core.cpp:106-300 |

## Not findings (noted)

- `hitEdge` distance is not cyclic: an edge at unit 0 cannot be grabbed from the right end of a lane, and `MoveEdge` to the right end clamps to 65535 rather than wrapping. This matches plan 6.5 as written.
- `SetMode` to windows on a crank in a 720 cycle may move compiled events by 1 unit; this is the documented, accepted deviation in plan 6.3, and the preview shows the result.

## Commands run (scratch only, repository not edited except this report)

- `g++ -std=c++17 -O1 -g -fsanitize=address,undefined ... h.cpp core/sig_edit/*.cpp core/sig_codec/*.cpp core/sig_model/Profile.cpp core/sig_compile/*.cpp` then `h 20000`: `ok=6305 refused=12723 paints=2698 lanechk=12961 failures=0`
- Same at -O2, `h2 150000 12345`: `ok=44054 refused=98423 paints=18516 lanechk=88019 failures=0`
- `h2 150000 987654321`: `ok=43617 refused=98843 paints=18258 lanechk=86429 failures=0`
- JSON probe and fuzz `j` (ASan+UBSan): statuses as in the table; `fuzz 300000 ok 9103`, no sanitizer report, no round-trip failure
- Hardware-only (compiled edges on the pins, VR waveform): hardware-deferred, not covered by this lens run.
