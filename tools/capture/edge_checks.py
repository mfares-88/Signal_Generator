#!/usr/bin/env python3
"""Edge and level checks for bench captures (plan 14, sections 4 D14 and 6.12).

Python >= 3.8, standard library only. Importable by pico_capture.py; also a command:

  edge_checks.py levels <file.csv> --channels A,B --max-abs-v 0.3
  edge_checks.py soak <edges file> --channel A --max-gap-us <n>
                 [--teeth N --gap-ratio-min 2.0 [--gap-ratio-max R]]
                 [--index-channel B --edges-per-index M]

Edges file: a .npz written by pico_capture.py stream (one float64 array of rising-edge
times in seconds per channel, named "A" and "B", plus "dt", "duration_s", "lost_samples",
"overrange"), or a text file with lines "<channel> <time_s>" and optional
"# key=value" metadata lines (same keys).

Exit 0 verdict PASS, 1 verdict FAIL, 2 unreadable input or usage. The last output line is
"VERDICT PASS" or "VERDICT FAIL". A check that could not examine anything is a FAIL, never
a pass.
"""
import argparse
import ast
import os
import struct
import sys
import zipfile

MAX_LISTED = 10


class InputError(Exception):
    pass


# --------------------------------------------------------------------------- digitiser

class Digitiser(object):
    """Schmitt trigger over a stream of samples; keeps its state between feed() calls.

    A sample at or above threshold + hysteresis/2 is high, at or below threshold -
    hysteresis/2 is low, anything between keeps the previous state. The first definite
    level only sets the state (no edge). An edge is stamped with the time of the sample
    that crossed the upper limit (resolution: one sample interval plus the rise time).
    """

    def __init__(self, threshold=1.65, hysteresis=0.33):
        self.hi = threshold + hysteresis / 2.0
        self.lo = threshold - hysteresis / 2.0
        self.state = None

    def feed(self, samples, t0, dt):
        rising = []
        falling = []
        st = self.state
        for i, x in enumerate(samples):
            if x >= self.hi:
                if st == 0:
                    rising.append(t0 + i * dt)
                st = 1
            elif x <= self.lo:
                if st == 1:
                    falling.append(t0 + i * dt)
                st = 0
        self.state = st
        return rising, falling


# --------------------------------------------------------------------------- edges file

def _read_npy(raw):
    if raw[:6] != b"\x93NUMPY":
        raise InputError("not an .npy member")
    major = raw[6]
    if major == 1:
        hlen = struct.unpack("<H", raw[8:10])[0]
        start = 10
    else:
        hlen = struct.unpack("<I", raw[8:12])[0]
        start = 12
    hdr = ast.literal_eval(raw[start:start + hlen].decode("latin-1").strip())
    descr, shape = hdr["descr"], hdr["shape"]
    if hdr.get("fortran_order"):
        raise InputError("fortran-order arrays are not supported")
    codes = {"<f8": ("d", 8), "<f4": ("f", 4), "<i8": ("q", 8), "<i4": ("i", 4),
             "<i2": ("h", 2), "|b1": ("?", 1), "|u1": ("B", 1), "<u8": ("Q", 8)}
    if descr not in codes:
        raise InputError("array type %s is not supported" % descr)
    code, size = codes[descr]
    count = 1
    for s in shape:
        count *= s
    body = raw[start + hlen:start + hlen + count * size]
    if len(body) != count * size:
        raise InputError("array data is truncated")
    return list(struct.unpack("<%d%s" % (count, code), body))


def read_edges(path):
    """Return (edges {channel: [t_s,...]}, meta {key: float})."""
    edges, meta = {}, {}
    try:
        if zipfile.is_zipfile(path):
            with zipfile.ZipFile(path) as z:
                for name in z.namelist():
                    if not name.endswith(".npy"):
                        continue
                    key = name[:-4]
                    vals = _read_npy(z.read(name))
                    if key in ("dt", "duration_s", "lost_samples", "overrange"):
                        if vals:
                            meta[key] = float(vals[0])
                    else:
                        edges[key] = vals
        else:
            with open(path, "r", encoding="utf-8") as f:
                for ln in f:
                    ln = ln.strip()
                    if not ln:
                        continue
                    if ln.startswith("#"):
                        body = ln[1:].strip()
                        if "=" in body:
                            k, _, val = body.partition("=")
                            try:
                                meta[k.strip()] = float(val)
                            except ValueError:
                                pass
                        continue
                    parts = ln.split()
                    if len(parts) != 2:
                        raise InputError("bad line %r" % ln[:40])
                    edges.setdefault(parts[0], []).append(float(parts[1]))
    except (OSError, UnicodeDecodeError, zipfile.BadZipFile, ValueError, SyntaxError,
            KeyError, struct.error) as e:
        raise InputError("cannot read %s: %s" % (path, e))
    if not edges:
        raise InputError("no edge arrays in %s" % path)
    for ch, ts in edges.items():
        for i in range(1, len(ts)):
            if not ts[i] > ts[i - 1]:
                raise InputError("edge times of channel %s are not increasing at %d" % (ch, i))
    return edges, meta


def write_edges_text(path, edges, meta):
    with open(path, "w", encoding="utf-8") as f:
        for k in sorted(meta):
            f.write("# %s=%r\n" % (k, meta[k]))
        for ch in sorted(edges):
            for t in edges[ch]:
                f.write("%s %.9f\n" % (ch, t))


# --------------------------------------------------------------------------- soak

def _fmt_t(t):
    return "t=%.6f s" % t


def soak_check(edges, channel, max_gap_us, teeth=None, gap_ratio_min=2.0, gap_ratio_max=None,
               index_channel=None, edges_per_index=None, meta=None):
    """Return (passed, report_lines). edges: {name: [rising times in s]}."""
    meta = meta or {}
    out = []
    viol = []          # (time_s, text)
    counts = {}
    if channel not in edges:
        raise InputError("channel %s is not in the edges file (has %s)"
                         % (channel, sorted(edges)))
    ts = edges[channel]
    n = len(ts)
    out.append("channel=%s rising_edges=%d" % (channel, n))
    ok = True

    lost = meta.get("lost_samples", 0.0)
    over = meta.get("overrange", 0.0)
    if lost:
        ok = False
        viol.append((0.0, "samples lost during capture: %d (capture is not a pass)" % lost))
    if over:
        ok = False
        viol.append((0.0, "a channel was over range during capture"))
    out.append("lost_samples=%d overrange=%d" % (lost, over))

    if n < 2:
        out.append("no interval to examine")
        ok = False
        iv = []
    else:
        iv = [ts[i + 1] - ts[i] for i in range(n - 1)]
        out.append("interval_min_us=%.3f interval_max_us=%.3f"
                   % (min(iv) * 1e6, max(iv) * 1e6))

    # R1: largest gap
    limit = max_gap_us * 1e-6
    r1 = 0
    for i, d in enumerate(iv):
        if d > limit:
            r1 += 1
            viol.append((ts[i], "R1 gap %.1f us after edge %d (limit %.1f us)"
                         % (d * 1e6, i, max_gap_us)))
    dur = meta.get("duration_s")
    if dur and n:
        head, tail = ts[0], dur - ts[-1]
        if head > limit:
            r1 += 1
            viol.append((0.0, "R1 leading gap %.1f us before the first edge" % (head * 1e6)))
        if tail > limit:
            r1 += 1
            viol.append((ts[-1], "R1 trailing gap %.1f us after the last edge" % (tail * 1e6)))
    counts["R1"] = r1
    out.append("R1 max_gap_us=%g violations=%d" % (max_gap_us, r1))
    if r1:
        ok = False

    # R2: edges per revolution
    revs = None
    if teeth is not None:
        r2 = 0
        gaps = []
        for i in range(1, len(iv)):
            ratio = iv[i] / iv[i - 1]
            if ratio >= gap_ratio_min and (gap_ratio_max is None or ratio <= gap_ratio_max):
                gaps.append(i)
        revs = 0
        for a, b in zip(gaps, gaps[1:]):
            revs += 1
            between = b - a - 1
            if between != teeth - 1:
                r2 += 1
                viol.append((ts[a + 1], "R2 %d intervals between gaps, expected %d"
                             % (between, teeth - 1)))
        counts["R2"] = r2
        out.append("R2 teeth=%d gap_ratio_min=%g%s gaps_found=%d revolutions_checked=%d "
                   "violations=%d" % (teeth, gap_ratio_min,
                                      "" if gap_ratio_max is None
                                      else " gap_ratio_max=%g" % gap_ratio_max,
                                      len(gaps), revs, r2))
        if r2:
            ok = False
        if revs == 0:
            ok = False
            viol.append((0.0, "R2 fewer than two gaps found: no complete revolution examined"))

    # R3: crank edges per index edge
    idx_n = None
    if index_channel is not None:
        if index_channel not in edges:
            raise InputError("index channel %s is not in the edges file" % index_channel)
        idx = edges[index_channel]
        r3 = 0
        idx_n = 0
        j = 0
        for a, b in zip(idx, idx[1:]):
            while j < n and ts[j] <= a:
                j += 1
            k = j
            while k < n and ts[k] < b:
                k += 1
            idx_n += 1
            if k - j != edges_per_index:
                r3 += 1
                viol.append((a, "R3 %d edges between index edges, expected %d"
                             % (k - j, edges_per_index)))
            j = k
        counts["R3"] = r3
        out.append("R3 index_channel=%s index_edges=%d edges_per_index=%d "
                   "index_periods_checked=%d violations=%d"
                   % (index_channel, len(idx), edges_per_index, idx_n, r3))
        if r3:
            ok = False
        if idx_n == 0:
            ok = False
            viol.append((0.0, "R3 fewer than two index edges: nothing examined"))

    viol.sort(key=lambda x: x[0])
    out.append("violations_total=%d" % len(viol))
    for t, txt in viol[:MAX_LISTED]:
        out.append("  violation %s: %s" % (_fmt_t(t), txt))
    if len(viol) > MAX_LISTED:
        out.append("  ... %d more not listed" % (len(viol) - MAX_LISTED))

    nc = ["falling edges, pulse width and levels (use `levels` and measure_period.py)",
          "edge time resolution is one sample interval plus rise time"]
    if teeth is None:
        nc.append("edges per revolution (--teeth not given)")
    else:
        nc.append("the first and last partial revolution")
    if index_channel is None:
        nc.append("crank edges per index edge (--index-channel not given)")
    else:
        nc.append("crank edges before the first and after the last index edge")
    out.append("not_covered: " + "; ".join(nc))
    out.append("VERDICT PASS" if ok else "VERDICT FAIL")
    return ok, out


# --------------------------------------------------------------------------- levels

def levels_check(path, channels, max_abs_v):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import measure_period as mp
    out = []
    ok = True
    for ch in channels:
        try:
            name, unit, t, v, skipped = mp.read_capture(path, ch, None)
        except mp.InputError as e:
            raise InputError(str(e))
        lo, hi = min(v), max(v)
        mean = sum(v) / len(v)
        runs, viol = 0, []
        inside = False
        for i, x in enumerate(v):
            bad = abs(x) > max_abs_v
            if bad and not inside:
                runs += 1
                if len(viol) < MAX_LISTED:
                    viol.append((t[i], x))
            inside = bad
        out.append("channel=%s samples=%d min_v=%.4f max_v=%.4f mean_v=%.4f "
                   "excursions=%d (|v| > %g V)" % (name, len(v), lo, hi, mean, runs, max_abs_v))
        for tt, x in viol:
            out.append("  violation %s: %.4f V" % (_fmt_t(tt), x))
        if runs:
            ok = False
    out.append("not_covered: noise spectrum; levels between samples; any time outside the "
               "capture window")
    out.append("VERDICT PASS" if ok else "VERDICT FAIL")
    return ok, out


# --------------------------------------------------------------------------- command

def build_parser():
    p = argparse.ArgumentParser(prog="edge_checks.py", description=__doc__.split("\n\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    a = sub.add_parser("levels", help="every sample within +/- max-abs-v, no edge")
    a.add_argument("csv")
    a.add_argument("--channels", required=True, help="comma separated, e.g. A,B")
    a.add_argument("--max-abs-v", type=float, required=True)
    s = sub.add_parser("soak", help="gap, edges per revolution, edges per index")
    s.add_argument("edges")
    s.add_argument("--channel", required=True)
    s.add_argument("--max-gap-us", type=float, required=True)
    s.add_argument("--teeth", type=int)
    s.add_argument("--gap-ratio-min", type=float, default=2.0)
    s.add_argument("--gap-ratio-max", type=float, default=None,
                   help="optional: an interval more than this many times the previous one is "
                        "an RPM step, not a gap")
    s.add_argument("--index-channel")
    s.add_argument("--edges-per-index", type=int)
    return p


def add_soak_options(p):
    """Used by pico_capture.py stream so both tools take the same check options."""
    p.add_argument("--channel", default="A")
    p.add_argument("--max-gap-us", type=float, required=True)
    p.add_argument("--teeth", type=int)
    p.add_argument("--gap-ratio-min", type=float, default=2.0)
    p.add_argument("--gap-ratio-max", type=float, default=None)
    p.add_argument("--index-channel")
    p.add_argument("--edges-per-index", type=int)


def validate_soak_args(a):
    if a.max_gap_us <= 0:
        raise InputError("--max-gap-us must be positive")
    if a.teeth is not None and a.teeth < 2:
        raise InputError("--teeth must be at least 2")
    if a.gap_ratio_min <= 1.0:
        raise InputError("--gap-ratio-min must be above 1")
    if (a.index_channel is None) != (a.edges_per_index is None):
        raise InputError("--index-channel and --edges-per-index go together")
    if a.edges_per_index is not None and a.edges_per_index < 1:
        raise InputError("--edges-per-index must be at least 1")


def main(argv=None):
    a = build_parser().parse_args(argv)
    try:
        if a.cmd == "levels":
            chans = [c.strip() for c in a.channels.split(",") if c.strip()]
            if not chans or not a.max_abs_v > 0:
                raise InputError("need --channels and a positive --max-abs-v")
            ok, lines = levels_check(a.csv, chans, a.max_abs_v)
        else:
            validate_soak_args(a)
            edges, meta = read_edges(a.edges)
            ok, lines = soak_check(edges, a.channel, a.max_gap_us, a.teeth, a.gap_ratio_min,
                                   a.gap_ratio_max, a.index_channel, a.edges_per_index, meta)
    except InputError as e:
        print("error: %s" % e, file=sys.stderr)
        return 2
    print("\n".join(lines))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
