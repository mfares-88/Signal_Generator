#!/usr/bin/env python3
"""idf/tools/bench_cycle.py - cycle-period and lost-alarm estimator over serial (plan 21 rev 4 §6.8).

Rows B-P4.6b and B-P4.7. Input: a serial log of the bench image and two ranges of `[bench] live`
sequence numbers, `--quiet a:b --stress c:d`, all at one pattern and one RPM. From each line n the
script takes t_n = cyc_start_us (32-bit, unwrapped) and uses d_n = t_{n+1} - t_n for neighbouring
lines of a range. `per` (the STAT per= value, or --per) is used only as a first guess.

  1. Seed. c_nom = slots x per / 40. For each pair of the quiet range k_n = round(d_n / c_nom);
     every k_n must be < per / 8 (else NOT-DECIDED reason=seed). c1 = median of d_n / k_n.
  2. Quiet range. k = round((t_b - t_a) / c1); c0 = (t_b - t_a) / k; k_n = round(d_n / c0) per
     pair; their sum must be k (else reason=count). J = max |d_n - k_n x c0|. p0 = c0 / slots;
     ticks_per_slot = p0 x 40; resolution_ticks = 2 x J x 40 / (k x slots).
  3. Stress range. k_n = round(d_n / c0), r_n = d_n - k_n x c0, cum = sum r_n,
     lost = round(cum / p0), max = max |r_n|, k_s = sum k_n.
  4. cum_bound = 2 x J (needs k >= k_s).
  5. quiet_clean = (J <= p0 / 4 and k >= k_s); 0 -> NOT-DECIDED. lost != 0 -> FAIL.
     max - J > p0 / 2 -> FAIL. lost == 0 and max + J <= p0 / 2 -> PASS. Otherwise NOT-DECIDED.

Output, one line:
  CYCLE slots=<n> per=<n> c0_us=<f> p0_us=<f> ticks_per_slot=<f> resolution_ticks=<f> jitter_us=<f>
        quiet_clean=<0|1> windows=<n> max_abs_resid_us=<f> cum_resid_us=<f> cum_bound_us=<f>
        lost=<n> verdict=<PASS|FAIL|NOT-DECIDED> [reason=<text>]
Exit 0 PASS, 1 FAIL, 2 NOT-DECIDED, 3 bad input. NOT-DECIDED is never a pass.

--selftest runs the seven cases of mutation M14 on synthetic logs from fixed seeds (per=741, 1080
slots, quiet 61 s and stress 60 s at one line per second, time stamps cut to whole microseconds
with +-1 us jitter, +-4 us in case g) and checks the expected results.
"""
import argparse
import random
import re
import statistics
import sys

TIMER_MHZ = 40  # GPTimer ticks per microsecond (lib/ckp_gen/SlotPeriod.h kTimerHz = 40 MHz)

LIVE = re.compile(r"\[bench\] live n=(\d+) .*?cyc_start_us=(\d+) slots=(\d+)")
PER = re.compile(r"\bper=(\d+)")


def parse(lines):
    """Returns ({seq: (cyc_start_us, slots)}, last per= value or None)."""
    live, per = {}, None
    for ln in lines:
        m = LIVE.search(ln)
        if m:
            live[int(m.group(1))] = (int(m.group(2)), int(m.group(3)))
            continue
        if "STAT" in ln:
            p = PER.search(ln)
            if p:
                per = int(p.group(1))
    return live, per


def unwrap(values):
    out, base, prev = [], 0, None
    for v in values:
        if prev is not None and v < prev and prev - v > (1 << 31):
            base += 1 << 32
        out.append(v + base)
        prev = v
    return out


def fmt(x):
    return "-" if x is None else ("%.4f" % x)


def estimate(live, per, quiet, stress):
    """Returns (fields dict, verdict, reason)."""
    f = dict(slots=None, per=per, c0_us=None, p0_us=None, ticks_per_slot=None, resolution_ticks=None,
             jitter_us=None, quiet_clean=0, windows=0, max_abs_resid_us=None, cum_resid_us=None,
             cum_bound_us=None, lost=None)
    a, b = quiet
    c, d = stress
    seqs = sorted(set(range(a, b + 1)) | set(range(c, d + 1)))
    missing = [s for s in seqs if s not in live]
    if missing:
        return f, "NOT-DECIDED", "gap(n=%d)" % missing[0]
    if per is None or per <= 0:
        return f, "NOT-DECIDED", "no-per"
    slots_set = {live[s][1] for s in seqs}
    if len(slots_set) != 1 or 0 in slots_set:
        return f, "NOT-DECIDED", "slots"
    slots = slots_set.pop()
    f["slots"] = slots
    # One unwrapped time line over both ranges, in sequence order.
    t = dict(zip(seqs, unwrap([live[s][0] for s in seqs])))
    dq = [t[n + 1] - t[n] for n in range(a, b)]
    ds = [t[n + 1] - t[n] for n in range(c, d)]
    if not dq or not ds:
        return f, "NOT-DECIDED", "empty-range"

    # 1. seed
    c_nom = slots * per / TIMER_MHZ
    kq = [round(x / c_nom) for x in dq]
    if any(k <= 0 or k >= per / 8 for k in kq):
        return f, "NOT-DECIDED", "seed"
    c1 = statistics.median(x / k for x, k in zip(dq, kq))

    # 2. quiet range
    span = t[b] - t[a]
    k = round(span / c1)
    if k <= 0:
        return f, "NOT-DECIDED", "count"
    c0 = span / k
    kn = [round(x / c0) for x in dq]
    J = max(abs(x - kk * c0) for x, kk in zip(dq, kn))
    p0 = c0 / slots
    f.update(c0_us=c0, p0_us=p0, ticks_per_slot=p0 * TIMER_MHZ,
             resolution_ticks=2 * J * TIMER_MHZ / (k * slots), jitter_us=J)
    if sum(kn) != k:
        return f, "NOT-DECIDED", "count"

    # 3. stress range
    ks = [round(x / c0) for x in ds]
    r = [x - kk * c0 for x, kk in zip(ds, ks)]
    cum = sum(r)
    mx = max(abs(x) for x in r)
    lost = round(cum / p0)
    k_s = sum(ks)
    f.update(windows=len(ds), max_abs_resid_us=mx, cum_resid_us=cum, cum_bound_us=2 * J, lost=lost)

    # 5. verdict
    quiet_clean = (J <= p0 / 4) and (k >= k_s)
    f["quiet_clean"] = 1 if quiet_clean else 0
    if not quiet_clean:
        return f, "NOT-DECIDED", "quiet" if J > p0 / 4 else "quiet-shorter-than-stress"
    if lost != 0:
        return f, "FAIL", "lost"
    if mx - J > p0 / 2:
        return f, "FAIL", "late"
    if mx + J <= p0 / 2:
        return f, "PASS", None
    return f, "NOT-DECIDED", "near-limit"


def line(f, verdict, reason):
    s = ("CYCLE slots=%s per=%s c0_us=%s p0_us=%s ticks_per_slot=%s resolution_ticks=%s jitter_us=%s "
         "quiet_clean=%d windows=%d max_abs_resid_us=%s cum_resid_us=%s cum_bound_us=%s lost=%s verdict=%s"
         % (f["slots"] if f["slots"] is not None else "-", f["per"] if f["per"] is not None else "-",
            fmt(f["c0_us"]), fmt(f["p0_us"]), fmt(f["ticks_per_slot"]), ("-" if f["resolution_ticks"] is None else "%.6f" % f["resolution_ticks"]),
            fmt(f["jitter_us"]), f["quiet_clean"], f["windows"], fmt(f["max_abs_resid_us"]),
            fmt(f["cum_resid_us"]), fmt(f["cum_bound_us"]),
            f["lost"] if f["lost"] is not None else "-", verdict))
    return s + (" reason=%s" % reason if reason else "")


# ---- self-test (mutation M14) --------------------------------------------------------------------

PER_TICKS = 741
SLOTS = 1080
QUIET = (1, 62)     # 61 s: at least as long as the stress range (k >= k_s, §6.8 step 4)
STRESS = (62, 122)  # 60 s


def synth(seed, true_ticks, jitter=1, merge_stress=False, merge_quiet=False, late_us=0):
    """A synthetic bench log. One [bench] live line per second; each carries the wrap time of the
    last cycle start before the sample, cut to whole microseconds, plus integer jitter in
    [-jitter, +jitter]. A merged alarm shifts every later wrap by one true slot period. A late
    wrap moves one sampled time stamp by late_us."""
    rng = random.Random(seed)
    slot_us = true_ticks / TIMER_MHZ
    cyc = SLOTS * slot_us
    t0 = (1 << 32) - 30_000_000 + rng.random() * cyc  # the 32-bit counter wraps inside the run
    merge_at = None
    if merge_stress:
        merge_at = t0 + 90.5e6   # inside the stress range
    if merge_quiet:
        merge_at = t0 + 30.5e6   # inside the quiet range
    lines = ["STAT pat=60-2 rpm=6000 run=1 per=%d" % PER_TICKS]
    first_sample = t0 + 0.3e6
    late_seq = STRESS[0] + 25 if late_us else None
    for n in range(1, STRESS[1] + 1):
        s = first_sample + (n - 1) * 1e6 + rng.uniform(0, 2000)   # loop timing of the sampler
        # the last wrap W_j <= s; W_j = t0 + j x cyc, plus one slot for wraps after a merge
        def wrap(j):
            base = t0 + j * cyc
            return base + (slot_us if (merge_at is not None and base > merge_at) else 0.0)
        j = int((s - t0) // cyc) + 1
        while wrap(j) > s:
            j -= 1
        w = wrap(j)
        stamp = int(w) + rng.randint(-jitter, jitter)
        if n == late_seq:
            stamp += late_us
        lines.append("[bench] live n=%d rpm_now=6000 edge=1 cycle_us=%d cyc_start_us=%d slots=%d"
                     % (n, int(cyc), stamp % (1 << 32), SLOTS))
    return lines


def selftest():
    cases = [
        ("a", dict(seed=11, true_ticks=741), dict(lost=0, verdict="PASS", tps=741, max_le=3)),
        ("b", dict(seed=12, true_ticks=742), dict(lost=0, verdict="PASS", tps=742, max_le=3)),
        ("c", dict(seed=13, true_ticks=743), dict(lost=0, verdict="PASS", tps=743, max_le=3)),
        ("d", dict(seed=14, true_ticks=742, merge_stress=True), dict(lost=1, verdict="FAIL")),
        ("e", dict(seed=15, true_ticks=741, late_us=16), dict(lost=0, verdict="FAIL")),
        ("f", dict(seed=16, true_ticks=741, merge_quiet=True), dict(quiet_clean=0, verdict="NOT-DECIDED")),
        ("g", dict(seed=17, true_ticks=741, jitter=4), dict(quiet_clean=0, verdict="NOT-DECIDED")),
    ]
    npass = 0
    for name, args, want in cases:
        live, per = parse(synth(**args))
        f, verdict, reason = estimate(live, per, QUIET, STRESS)
        ok = verdict == want["verdict"]
        if "lost" in want:
            ok = ok and f["lost"] == want["lost"]
        if "quiet_clean" in want:
            ok = ok and f["quiet_clean"] == want["quiet_clean"]
        if "tps" in want:
            ok = ok and f["ticks_per_slot"] is not None and abs(f["ticks_per_slot"] - want["tps"]) <= 0.01
        if "max_le" in want:
            ok = ok and f["max_abs_resid_us"] is not None and f["max_abs_resid_us"] <= want["max_le"]
        npass += ok
        print("M14(%s) %s %s" % (name, "ok" if ok else "WRONG", line(f, verdict, reason)))
    print("SELFTEST pass=%d fail=%d" % (npass, len(cases) - npass))
    return 0 if npass == len(cases) else 1


def rng_arg(s):
    a, b = s.split(":")
    a, b = int(a), int(b)
    if b <= a:
        raise argparse.ArgumentTypeError("range a:b needs b > a")
    return a, b


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("log", nargs="?")
    ap.add_argument("--quiet", type=rng_arg)
    ap.add_argument("--stress", type=rng_arg)
    ap.add_argument("--per", type=int, help="first guess of the slot period in ticks (default: last STAT per=)")
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        return selftest()
    if not a.log or not a.quiet or not a.stress:
        ap.error("log, --quiet and --stress are required")
    with open(a.log, errors="replace") as fh:
        live, per = parse(fh)
    if a.per:
        per = a.per
    f, verdict, reason = estimate(live, per, a.quiet, a.stress)
    print(line(f, verdict, reason))
    return {"PASS": 0, "FAIL": 1, "NOT-DECIDED": 2}[verdict]


if __name__ == "__main__":
    sys.exit(main())
