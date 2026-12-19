# tools/capture

Bench-capture tools. Plan: `_1.Plans/14.SweepHardening-RemoveCompression_plan.md` section 6.12.

| File | Runs on | Needs | In loop C |
|---|---|---|---|
| `pico_capture.py` | Windows Python >= 3.9 | `picosdk`, `numpy`, the scope | never |
| `edge_checks.py` | any Python >= 3.8 | standard library only | self-test only |
| `test_edge_checks.py` | any Python >= 3.8 | standard library only | yes |
| `measure_period.py` | any Python >= 3.8 | standard library only | self-test only |

## Rules

- **Close PicoScope 7 first.** The scope allows one program at a time. If it is open, the open
  call returns status 3 and `pico_capture.py` prints "close PicoScope 7" and exits 2.
- Channels: A = crank (GPIO 17), B = cam (GPIO 9); DC coupling, +/-5 V, x1 probes.
- Timebase, measured on this unit with two channels: tb 0 and 1 are invalid; tb 2 = 10 ns; tb >= 3 = (tb - 2) x 20 ns (tb 7 = 100 ns). The interval used is the one the driver reports (`GetTimebase2`).
- A capture that lost samples or went over range is never a pass.

## Calling from WSL

```
export PICO_PY=/mnt/c/Users/<you>/AppData/Local/Programs/Python/Python313/python.exe
export PICO_SDK_DIR='C:\Program Files\Pico Technology\PicoScope 7 Automotive Stable'
```

`PICO_SDK_DIR` (or `--sdk-dir`) is the folder with the driver DLLs; it is put on `PATH` and
`os.add_dll_directory` before `picosdk` is imported. No path is built into the tool.
Pass file paths to Windows Python with `wslpath -w`.

```
OUT=$(wslpath -w captures/cycle14/C14-N2.csv)
"$PICO_PY" "$(wslpath -w tools/capture/pico_capture.py)" block --out "$OUT" --duration-ms 20
python3 tools/capture/measure_period.py captures/cycle14/C14-N2.csv --channel A ...

"$PICO_PY" "$(wslpath -w tools/capture/pico_capture.py)" stream --seconds 60 \
    --report "$(wslpath -w captures/cycle14/C14-S2.report.txt)" \
    --max-gap-us 45000 --teeth 58
```

### block

`block --out <file.npz|file.csv> [--duration-ms 100] [--timebase 7]`. No trigger.
`.npz` holds `dt`, `A`, `B` (volts), `variant`, `serial`, `timebase`, `overflow_flags`.
`.csv` has the header `Time,Channel A,Channel B`, a units row, then data (readable by
`measure_period.py`); above 200,000 samples it is refused with exit 2 and the message gives
the longest duration that fits (20 ms at 10 MS/s, 5 ms at 40 MS/s).

### stream

`stream --seconds N --report <file> --max-gap-us N [--channel A] [--teeth N]
[--gap-ratio-min 2.0] [--gap-ratio-max R] [--index-channel B --edges-per-index M]
[--sample-us 1] [--threshold 1.65] [--hysteresis 0.33] [--edges-out <file.npz>]`.
Both channels are digitised with hysteresis as the data arrives; only edge times are kept.
`--edges-out` writes them (`A`, `B` in seconds, plus `dt`, `duration_s`, `lost_samples`,
`overrange`) so `edge_checks.py soak` can re-run with other limits.

## edge_checks.py

```
python3 tools/capture/edge_checks.py levels <file.csv> --channels A,B --max-abs-v 0.3
python3 tools/capture/edge_checks.py soak <edges.npz|edges.txt> --channel A --max-gap-us 45000 \
        [--teeth 58 --gap-ratio-min 2.0 [--gap-ratio-max 4.0]] [--index-channel B --edges-per-index 270]
```

| Check | Rule |
|---|---|
| levels | every sample within +/- max-abs-v (any excursion counts) |
| soak R1 | no interval between rising edges above max-gap-us; also the time before the first and after the last edge, when the capture duration is known |
| soak R2 | an interval >= gap-ratio-min x the previous one is a gap; exactly N-1 intervals between consecutive gaps; first and last partial revolutions ignored |
| soak R3 | exactly M rising edges strictly between consecutive rising edges of the index channel |

R2 limit: after a **downward** RPM step the first interval is much longer than the one before,
so it looks like a gap and R2 fails falsely (a step up is fine; see `test_edge_checks.py`).
`--gap-ratio-max R` (a ratio above R is an RPM step, not a gap) removes that; R must lie
between the real gap ratio (3 for 60-2) and the smallest step ratio used.

Text edges file: lines `<channel> <time_s>`, optional `# key=value` metadata lines.

Last line is `VERDICT PASS` or `VERDICT FAIL`. A check that examined nothing is FAIL.

## Exit codes

| Code | pico_capture.py | edge_checks.py |
|---|---|---|
| 0 | captured; stream verdict PASS | PASS |
| 1 | stream verdict FAIL | FAIL |
| 2 | usage, SDK or open failure, scope busy | unreadable input or usage |
| 3 | timeout | |
| 4 | over-range on a channel | |
| 5 | samples lost in streaming | |

## Self-test

`python3 -I -S tools/capture/test_edge_checks.py` ends with
`test_edge_checks: <n> checks, <f> failure(s)`.
