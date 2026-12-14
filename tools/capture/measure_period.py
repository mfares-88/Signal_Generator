#!/usr/bin/env python3
"""Measure the period of a pulse train in a PicoScope CSV export (plan 12, section 6.8).

Python >= 3.8, standard library only. Reads one file, writes only to stdout / stderr.
Exit 0: measured or pass. Exit 1: verdict FAIL / FAIL-N+1. Exit 2: usage or input problem
(a capture that cannot be measured is never a pass).
"""
import argparse
import math
import statistics
import sys

TICK_MATCH_WINDOW = 0.30
UNIT_SCALE = {"s": 1.0, "ms": 1e-3, "us": 1e-6, "µs": 1e-6, "μs": 1e-6, "ns": 1e-9}


class InputError(Exception):
    pass


def parse_number(cell, dec_comma):
    cell = cell.strip()
    if not cell:
        return None
    if dec_comma:
        cell = cell.replace(",", ".")
    try:
        x = float(cell)
    except ValueError:
        return None
    return x if math.isfinite(x) else None


def unit_of(cell):
    c = cell.strip().strip("()[]").strip().lower()
    return c if c in UNIT_SCALE else None


def read_capture(path, channel, time_unit_opt):
    try:
        with open(path, "r", encoding="utf-8-sig", newline=None) as f:
            lines = [ln.rstrip("\r\n") for ln in f if ln.strip()]
    except (OSError, UnicodeDecodeError) as e:
        raise InputError("cannot read %s: %s" % (path, e))
    if len(lines) < 2:
        raise InputError("no data rows in %s" % path)
    header = lines[0]
    counts = [(header.count(d), d) for d in ("\t", ";", ",")]
    n_best, delim = max(counts, key=lambda c: c[0])
    if n_best == 0:
        raise InputError("cannot detect the delimiter in the header line")
    dec_comma = delim != ","
    names = [c.strip() for c in header.split(delim)]
    data_names = names[1:]

    matches = []
    want = channel.strip().lower()
    for idx, nm in enumerate(data_names):
        low = nm.lower()
        words = low.split()
        if low == want or (words and words[-1] == want):
            matches.append(idx)
    if not matches and want.isdigit():
        k = int(want)
        if 1 <= k <= len(data_names):
            matches = [k - 1]
    if len(matches) != 1:
        raise InputError("channel %r matches %d of the columns %s"
                         % (channel, len(matches), data_names))
    col = matches[0] + 1

    rows = lines[1:]
    unit = None
    first = rows[0].split(delim)
    if parse_number(first[0], dec_comma) is None:
        unit = unit_of(first[0])
        rows = rows[1:]
        if unit is None and time_unit_opt is None:
            raise InputError("time unit unknown; pass --time-unit")
    if time_unit_opt is not None:
        unit = time_unit_opt
    if unit is None:
        raise InputError("time unit unknown; pass --time-unit")
    scale = UNIT_SCALE[unit]

    t, v, skipped = [], [], 0
    for r in rows:
        cells = r.split(delim)
        tt = parse_number(cells[0], dec_comma) if cells else None
        vv = parse_number(cells[col], dec_comma) if len(cells) > col else None
        if tt is None or vv is None:
            skipped += 1
            continue
        t.append(tt * scale)
        v.append(vv)
    if rows and skipped * 100.0 > len(rows):
        raise InputError("%d of %d rows are not numbers (more than 1 %%)" % (skipped, len(rows)))
    if len(t) < 2:
        raise InputError("fewer than 2 numeric samples")
    for i in range(1, len(t)):
        if not t[i] > t[i - 1]:
            raise InputError("time is not strictly increasing at data row %d" % (i + 1))
    return data_names[matches[0]], unit, t, v, skipped


def find_rising_edges(t, v, hyst_pct):
    lo, hi = min(v), max(v)
    if not hi - lo > 0:
        raise InputError("no signal: channel is constant")
    mid = (lo + hi) / 2.0
    h = (hi - lo) * hyst_pct / 100.0
    lo_thr, hi_thr = mid - h, mid + h
    edges = []
    armed = False
    for i, x in enumerate(v):
        if x <= lo_thr:
            armed = True
        elif armed and x >= hi_thr:
            j = i
            while j > 0 and v[j - 1] >= mid:
                j -= 1
            if j == 0:
                # cannot happen while armed, kept so a bad input never crashes the tool
                armed = False
                continue
            t0, t1, v0, v1 = t[j - 1], t[j], v[j - 1], v[j]
            edges.append(t0 + (mid - v0) / (v1 - v0) * (t1 - t0))
            armed = False
    return lo, hi, edges


def build_parser():
    p = argparse.ArgumentParser(
        prog="measure_period.py",
        description="Measure the cycle period of a pulse train in a PicoScope CSV export "
                    "(plan 12, section 6.8). Prints key=value lines; the last line is the verdict.")
    p.add_argument("csv", metavar="CSV")
    p.add_argument("--channel", required=True, metavar="NAME_OR_INDEX",
                   help="column name (case-insensitive, exact or last word) or 1-based data-column index")
    p.add_argument("--edges-per-cycle", type=int, default=1, metavar="M",
                   help="rising edges in one cycle (default 1)")
    p.add_argument("--slots-per-cycle", type=float, metavar="S",
                   help="table slots spanned by one cycle of M edges")
    p.add_argument("--expected-ticks", type=float, metavar="N",
                   help="expected timer ticks per slot (requires --slots-per-cycle)")
    p.add_argument("--tick-ns", type=float, default=25.0, help="timer tick in ns (default 25)")
    p.add_argument("--tolerance-pct", type=float, default=0.1,
                   help="allowed period error in percent (default 0.1)")
    p.add_argument("--require-tick-match", action="store_true",
                   help="PASS also needs |implied - N| <= 0.30 ticks (N versus N+1 rule)")
    p.add_argument("--time-unit", choices=["s", "ms", "us", "ns"],
                   help="time unit of the first column; overrides the units row")
    p.add_argument("--hysteresis-pct", type=float, default=10.0,
                   help="hysteresis around mid level, percent of amplitude (default 10)")
    return p


def g(x):
    return "%.12g" % x


def main(argv=None):
    ap = build_parser()
    a = ap.parse_args(argv)
    if a.edges_per_cycle < 1:
        ap.error("--edges-per-cycle must be >= 1")
    if a.slots_per_cycle is not None and not a.slots_per_cycle > 0:
        ap.error("--slots-per-cycle must be > 0")
    if a.expected_ticks is not None and a.slots_per_cycle is None:
        ap.error("--expected-ticks requires --slots-per-cycle")
    if a.expected_ticks is not None and not a.expected_ticks > 0:
        ap.error("--expected-ticks must be > 0")
    if a.require_tick_match and a.expected_ticks is None:
        ap.error("--require-tick-match requires --expected-ticks")
    if not a.tick_ns > 0 or a.tolerance_pct < 0 or not 0 <= a.hysteresis_pct < 50:
        ap.error("--tick-ns > 0, --tolerance-pct >= 0, 0 <= --hysteresis-pct < 50 required")

    try:
        name, unit, t, v, skipped = read_capture(a.csv, a.channel, a.time_unit)
        lo, hi, edges = find_rising_edges(t, v, a.hysteresis_pct)
        m = a.edges_per_cycle
        if len(edges) < m + 1:
            raise InputError("capture too short: %d edges, need at least %d" % (len(edges), m + 1))
    except InputError as e:
        print("measure_period: %s" % e, file=sys.stderr)
        return 2

    cycles = [edges[i + m] - edges[i] for i in range(len(edges) - m)]
    mean = math.fsum(cycles) / len(cycles)
    stdev = statistics.pstdev(cycles) if len(cycles) > 1 else 0.0
    ivals = [edges[i + 1] - edges[i] for i in range(len(edges) - 1)]
    tick = a.tick_ns * 1e-9

    out = [
        ("file", a.csv), ("channel", name), ("time_unit", unit), ("samples", len(t)),
        ("sample_interval_s", g((t[-1] - t[0]) / (len(t) - 1))), ("skipped_rows", skipped),
        ("level_lo", g(lo)), ("level_hi", g(hi)), ("edges", len(edges)),
        ("edges_per_cycle", m), ("cycles", len(cycles)),
        ("cycle_period_s_mean", g(mean)), ("cycle_period_s_min", g(min(cycles))),
        ("cycle_period_s_max", g(max(cycles))), ("cycle_period_s_stdev", g(stdev)),
        ("edge_interval_s_min", g(min(ivals))), ("edge_interval_s_max", g(max(ivals))),
        ("edge_frequency_hz", g(m / mean)),
    ]
    implied = None
    if a.slots_per_cycle is not None:
        implied = mean / (a.slots_per_cycle * tick)
        out += [("slots_per_cycle", g(a.slots_per_cycle)), ("tick_ns", g(a.tick_ns)),
                ("implied_ticks_per_slot", "%.3f" % implied)]
    verdict = "VERDICT MEASURED"
    code = 0
    if a.expected_ticks is not None:
        n = a.expected_ticks
        expected = n * a.slots_per_cycle * tick
        err = (mean / expected - 1.0) * 100.0
        resid = implied - n
        out += [("expected_ticks", g(n)), ("tick_residual", "%.3f" % resid),
                ("expected_cycle_s", g(expected)), ("error_pct", "%.4f" % err),
                ("tolerance_pct", g(a.tolerance_pct))]
        if a.require_tick_match and abs(implied - (n + 1)) <= TICK_MATCH_WINDOW:
            verdict, code = "VERDICT FAIL-N+1", 1
        elif abs(err) <= a.tolerance_pct and (
                not a.require_tick_match or abs(resid) <= TICK_MATCH_WINDOW):
            verdict, code = "VERDICT PASS", 0
        else:
            verdict, code = "VERDICT FAIL", 1
    for k, val in out:
        print("%s=%s" % (k, val))
    print(verdict)
    return code


if __name__ == "__main__":
    sys.exit(main())
