#!/usr/bin/env python3
"""idf/tools/bench_cycle.py - cycle-period and lost-alarm estimator over serial (plan 21 §6.8, §24).

Rows B-P4.6b and B-P4.7. Input: a serial log of the bench image and two ranges of `[bench] live`
sequence numbers, `--quiet a:b --stress c:d`, all at one pattern and one RPM. From each line n the
script takes t_n = cyc_start_us (32-bit, unwrapped) and uses d_n = t_{n+1} - t_n for neighbouring
lines of a range. `per` (the STAT per= value, or --per) is used only as a first guess.

  1. Seed. c_nom = slots x per / 40. For each pair of the quiet range k_n = round(d_n / c_nom).
     A pair with k_n <= 0 (the cycle is not shorter than the line interval, or the stamp did not
     move) gives NOT-DECIDED reason=cycle-ge-line; a pair with k_n >= per / 8 gives reason=seed.
     c1 = median of d_n / k_n.
  2. Quiet range. k = round((t_b - t_a) / c1); c0 = (t_b - t_a) / k; k_n = round(d_n / c0) per
     pair; their sum must be k (else reason=count). J = max |d_n - k_n x c0|. p0 = c0 / slots;
     ticks_per_slot = p0 x 40; resolution_ticks = 2 x J x 40 / (k x slots).
  3. Stress range. k_n = round(d_n / c0), r_n = d_n - k_n x c0, cum = sum r_n,
     lost = round(cum / p0), max = max |r_n|, k_s = sum k_n. A stress pair with k_n <= 0 (a frozen
     cyc_start_us: the timer stopped serving alarms) gives FAIL reason=stall, before the quiet_clean
     verdict of step 5 (quiet_clean is still computed and printed with its real value).
  4. cum_bound = J x (1 + k_s / k): the error of cum is at most J for its own stamp difference plus
     k_s times the error J / k of c0.
  5. quiet_clean = (J <= p0 / 4 and cum_bound <= p0 / 2); 0 -> NOT-DECIDED reason=quiet (J > p0 / 4)
     or reason=cum-bound. lost != 0 -> FAIL reason=lost. max - J > p0 / 2 -> FAIL reason=late (a
     sampled wrap certainly more than half a slot late: the script reads the one wrap stamp each
     line carries, so a late wrap that no line samples is invisible; lateness of every wrap is
     H-P4.2 / H-P4.3). lost == 0 and max + J <= p0 / 2 -> PASS. Otherwise NOT-DECIDED reason=near-limit.

Output, one line:
  CYCLE slots=<n> per=<n> c0_us=<f> p0_us=<f> ticks_per_slot=<f> resolution_ticks=<f> jitter_us=<f>
        quiet_clean=<0|1> windows=<n> max_abs_resid_us=<f> cum_resid_us=<f> cum_bound_us=<f>
        lost=<n> cycles_quiet=<k> cycles_stress=<k_s> verdict=<PASS|FAIL|NOT-DECIDED> [reason=<text>]
Exit 0 PASS, 1 FAIL, 2 NOT-DECIDED. Every bad invocation exits 3 with one line on stderr and no
CYCLE line: missing or unreadable log, missing --quiet or --stress, malformed range or b <= a.
NOT-DECIDED is never a pass. A 720-degree pattern at or below about 100 RPM has a cycle at least as
long as the line interval and ends reason=cycle-ge-line by design (use the crank-only built-in).

--selftest runs the twenty-three cases (a-w) of mutation M14 on synthetic logs from fixed seeds (per=741,
1080 slots, quiet 1:62 and stress 62:122 at one line per second unless the case says otherwise,
time stamps cut to whole microseconds with +-1 us jitter, +-2 us in case v, +-3 us in cases u and w,
+-4 us in case g). Each case checks the
verdict and the reason (absent for PASS) plus its listed fields; a case with a precondition asserts
it on the computed fields first; a case that raises is WRONG. Exit 0 / 1.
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


def seed_step(dq, c_nom, per):
    """Step 1. Returns (c1, k_n list, reason). A pair with k_n <= 0 (the cycle is not shorter than the line
    interval, or the stamp did not move) gives reason cycle-ge-line; a pair with k_n >= per / 8 gives seed."""
    kq = [round(x / c_nom) for x in dq]
    if any(k <= 0 for k in kq):
        return None, kq, "cycle-ge-line"
    if any(k >= per / 8 for k in kq):
        return None, kq, "seed"
    return statistics.median(x / k for x, k in zip(dq, kq)), kq, None


def estimate(live, per, quiet, stress):
    """Returns (fields dict, verdict, reason)."""
    f = dict(slots=None, per=per, c0_us=None, p0_us=None, ticks_per_slot=None, resolution_ticks=None,
             jitter_us=None, quiet_clean=0, windows=0, max_abs_resid_us=None, cum_resid_us=None,
             cum_bound_us=None, lost=None, cycles_quiet=None, cycles_stress=None,
             c1=None, seed_kmin=None, seed_kmax=None)   # c1 and seed_k* are not printed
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
    c1, kq, why = seed_step(dq, slots * per / TIMER_MHZ, per)
    f.update(seed_kmin=min(kq), seed_kmax=max(kq), c1=c1)
    if why:
        return f, "NOT-DECIDED", why

    # 2. quiet range
    span = t[b] - t[a]
    k = round(span / c1)
    if k <= 0:
        return f, "NOT-DECIDED", "count"
    f["cycles_quiet"] = k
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
    # 4. error bound of cum: J for its own stamp difference plus k_s times the error J / k of c0
    cum_bound = J * (1 + k_s / k)
    f.update(windows=len(ds), max_abs_resid_us=mx, cum_resid_us=cum, cum_bound_us=cum_bound, lost=lost,
             cycles_stress=k_s)
    # quiet_clean is computed first so that every printed line carries its real value, also a stall FAIL
    quiet_clean = (J <= p0 / 4) and (cum_bound <= p0 / 2)
    f["quiet_clean"] = 1 if quiet_clean else 0
    if any(kk <= 0 for kk in ks):          # a frozen stamp is exact: it does not depend on J
        return f, "FAIL", "stall"          # checked before the quiet_clean return below

    # 5. verdict
    if not quiet_clean:
        return f, "NOT-DECIDED", "quiet" if J > p0 / 4 else "cum-bound"
    if lost != 0:
        return f, "FAIL", "lost"
    if mx - J > p0 / 2:
        return f, "FAIL", "late"
    if mx + J <= p0 / 2:
        return f, "PASS", None
    return f, "NOT-DECIDED", "near-limit"


def line(f, verdict, reason):
    s = ("CYCLE slots=%s per=%s c0_us=%s p0_us=%s ticks_per_slot=%s resolution_ticks=%s jitter_us=%s "
         "quiet_clean=%d windows=%d max_abs_resid_us=%s cum_resid_us=%s cum_bound_us=%s lost=%s "
         "cycles_quiet=%s cycles_stress=%s verdict=%s"
         % (f["slots"] if f["slots"] is not None else "-", f["per"] if f["per"] is not None else "-",
            fmt(f["c0_us"]), fmt(f["p0_us"]), fmt(f["ticks_per_slot"]), ("-" if f["resolution_ticks"] is None else "%.6f" % f["resolution_ticks"]),
            fmt(f["jitter_us"]), f["quiet_clean"], f["windows"], fmt(f["max_abs_resid_us"]),
            fmt(f["cum_resid_us"]), fmt(f["cum_bound_us"]),
            f["lost"] if f["lost"] is not None else "-",
            "-" if f["cycles_quiet"] is None else f["cycles_quiet"],
            "-" if f["cycles_stress"] is None else f["cycles_stress"], verdict))
    return s + (" reason=%s" % reason if reason else "")


# ---- self-test (mutation M14, plan 21 section 24.6) ----------------------------------------------

PER_TICKS = 741
SLOTS = 1080
QUIET = (1, 62)     # 61 pairs
STRESS = (62, 122)  # 60 pairs
LINE_US = 1_000_000


def synth(seed, true_ticks=741, per=741, slots=1080, nlines=122, jitter=1, merge=(), phase=(),
          late=None, stall=None, repeat=None):
    """A synthetic bench log, one [bench] live line per second. Each line carries the wrap time of the
    last cycle start before the sample, cut to whole microseconds, plus integer jitter in
    [-jitter, +jitter]. merge = ((at_us, n_slots), ...): every wrap after t0 + at_us moves by n_slots true
    slot periods (+1 = a merged alarm, -1 = a dropped slot). phase = ((at_us, fraction), ...): every wrap
    after t0 + at_us moves by fraction x cycle. late = (seq, us): one sampled time stamp is us later.
    stall = (after_n, extra_us): lines after n are sampled extra_us later (a sampler stall).
    repeat = seq: line seq+1 prints the same time stamp as line seq (a frozen stamp)."""
    rng = random.Random(seed)
    slot_us = true_ticks / TIMER_MHZ
    cyc = slots * slot_us
    t0 = (1 << 32) - 30_000_000 + rng.random() * cyc  # the 32-bit counter wraps inside the run
    shifts = [(at, n * slot_us) for at, n in merge] + [(at, fr * cyc) for at, fr in phase]
    lines = ["STAT pat=60-2 rpm=6000 run=1 per=%d" % per]
    first_sample = t0 + 0.3e6
    prev_stamp = None
    for n in range(1, nlines + 1):
        s = first_sample + (n - 1) * LINE_US + rng.uniform(0, 2000)   # loop timing of the sampler
        if stall is not None and n > stall[0]:
            s += stall[1]

        def wrap(j):
            base = t0 + j * cyc
            return base + sum(d for at, d in shifts if base > t0 + at)
        j = int((s - t0) // cyc) + 1
        while wrap(j) > s:
            j -= 1
        stamp = int(wrap(j)) + rng.randint(-jitter, jitter)
        if late is not None and n == late[0]:
            stamp += late[1]
        if repeat is not None and n == repeat + 1:
            stamp = prev_stamp
        prev_stamp = stamp
        lines.append("[bench] live n=%d rpm_now=6000 edge=1 cycle_us=%d cyc_start_us=%d slots=%d"
                     % (n, int(cyc), stamp % (1 << 32), slots))
    return lines


def own_span_us(lines, a, b):
    """The span of two time stamps by modular subtraction (independent of unwrap())."""
    st = {}
    for ln in lines:
        m = re.search(r"live n=(\d+) .*cyc_start_us=(\d+)", ln)
        if m:
            st[int(m.group(1))] = int(m.group(2))
    return (st[b] - st[a]) % (1 << 32)


def selftest():
    # Fixed seeds. A case with a precondition asserts it on the computed fields first (WRONG if it fails).
    S62 = ((90.5e6, 1),)       # one merged alarm inside the stress range
    Q62 = ((30.5e6, 1),)       # one merged alarm inside the quiet range
    merge300 = tuple((61.4e6 + i * 0.2e6, 1) for i in range(300))   # 5 merged alarms per line interval
    cases = [
        # name, synth kwargs, (quiet, stress), want, pre(f, lines), post(f, lines)
        ("a", dict(seed=11, true_ticks=741), (QUIET, STRESS), dict(verdict="PASS", lost=0, tps=741, max_le=3), None, None),
        ("b", dict(seed=12, true_ticks=742), (QUIET, STRESS), dict(verdict="PASS", lost=0, tps=742, max_le=3), None, None),
        ("c", dict(seed=13, true_ticks=743), (QUIET, STRESS), dict(verdict="PASS", lost=0, tps=743, max_le=3), None, None),
        ("d", dict(seed=14, true_ticks=742, merge=S62), (QUIET, STRESS), dict(verdict="FAIL", reason="lost", lost=1), None, None),
        ("e", dict(seed=15, true_ticks=741, late=(87, 16)), (QUIET, STRESS), dict(verdict="FAIL", reason="late", lost=0), None, None),
        ("f", dict(seed=16, true_ticks=741, merge=Q62), (QUIET, STRESS), dict(verdict="NOT-DECIDED", reason="quiet", quiet_clean=0), None, None),
        ("g", dict(seed=17, true_ticks=741, jitter=4), (QUIET, STRESS), dict(verdict="NOT-DECIDED", reason="quiet", quiet_clean=0), None, None),
        ("h", dict(seed=22, nlines=121), ((1, 61), (61, 121)), dict(verdict="PASS", quiet_clean=1),
         lambda f, ln: f["cycles_quiet"] < f["cycles_stress"], None),
        ("i", dict(seed=22, nlines=121), ((1, 11), (11, 121)), dict(verdict="NOT-DECIDED", reason="cum-bound", quiet_clean=0),
         lambda f, ln: f["jitter_us"] <= f["p0_us"] / 4 and f["jitter_us"] * (1 + f["cycles_stress"] / f["cycles_quiet"]) > f["p0_us"] / 2, None),
        ("j", dict(seed=23, phase=((20.5e6, 0.3), (40.5e6, 0.3))), (QUIET, STRESS), dict(verdict="NOT-DECIDED", reason="count"), None, None),
        ("k", dict(seed=24, stall=(30, 1e6)), (QUIET, STRESS), dict(verdict="NOT-DECIDED", reason="seed"),
         lambda f, ln: f["seed_kmax"] >= PER_TICKS / 8, None),
        ("l", dict(seed=25, true_ticks=200002, per=200000, slots=240, nlines=231), ((1, 171), (171, 231)),
         dict(verdict="NOT-DECIDED", reason="cycle-ge-line"), None, None),
        ("m", dict(seed=26, true_ticks=200002, per=200000, slots=120, nlines=231), ((1, 171), (171, 231)),
         dict(verdict="PASS", quiet_clean=1, tps=200002, res_le=0.01), lambda f, ln: f["seed_kmin"] >= 1,
         lambda f, ln: abs(f["resolution_ticks"] - 2 * f["jitter_us"] * 40 / (f["cycles_quiet"] * f["slots"])) <= 1e-12),
        ("n", dict(seed=2, late=(87, 9)), (QUIET, STRESS), dict(verdict="NOT-DECIDED", reason="near-limit"),
         lambda f, ln: f["p0_us"] / 2 - f["jitter_us"] < f["max_abs_resid_us"] <= f["p0_us"] / 2, None),
        ("o", dict(seed=2, late=(87, 10)), (QUIET, STRESS), dict(verdict="NOT-DECIDED", reason="near-limit"),
         lambda f, ln: f["p0_us"] / 2 < f["max_abs_resid_us"] <= f["p0_us"] / 2 + f["jitter_us"], None),
        ("p", dict(seed=29, merge=((90.5e6, -1),)), (QUIET, STRESS), dict(verdict="FAIL", reason="lost", lost=-1), None, None),
        ("q", dict(seed=30, repeat=80), (QUIET, STRESS), dict(verdict="FAIL", reason="stall", quiet_clean=1), None, None),
        ("r", dict(seed=31), (QUIET, STRESS), dict(verdict="PASS"),
         lambda f, ln: abs(f["c1"] - own_span_us(ln, QUIET[0], QUIET[1]) / f["cycles_quiet"]) > 1e-5,
         lambda f, ln: abs(f["c0_us"] - own_span_us(ln, QUIET[0], QUIET[1]) / f["cycles_quiet"]) <= 1e-6),
        # u, v: a stress range (10 pairs) much shorter than the quiet range (61 pairs), so the clause
        # cum_bound <= p0/2 does not imply J <= p0/4 and the constant p0/4 itself is tested.
        ("u", dict(seed=41, jitter=3), (QUIET, (62, 72)), dict(verdict="NOT-DECIDED", reason="quiet", quiet_clean=0),
         lambda f, ln: f["p0_us"] / 4 < f["jitter_us"] <= f["p0_us"] / 3 and f["cum_bound_us"] <= f["p0_us"] / 2, None),
        ("v", dict(seed=41, jitter=2), (QUIET, (62, 72)), dict(verdict="PASS", quiet_clean=1),
         lambda f, ln: f["p0_us"] / 8 < f["jitter_us"] <= f["p0_us"] / 4 and f["cum_bound_us"] <= f["p0_us"] / 2, None),
        # w: a frozen stamp while the quiet range is dirty (J > p0/4): the stall is checked before quiet_clean.
        ("w", dict(seed=41, jitter=3, repeat=80), (QUIET, STRESS), dict(verdict="FAIL", reason="stall", quiet_clean=0),
         lambda f, ln: f["jitter_us"] > f["p0_us"] / 4, None),
        ("t", dict(seed=32, true_ticks=743, merge=merge300), (QUIET, STRESS), dict(verdict="FAIL", reason="lost", lost=300),
         lambda f, ln: f["ticks_per_slot"] - PER_TICKS >= 1.9, None),
    ]
    npass = 0
    total = 0

    def report(name, ok, ln, why=""):
        nonlocal npass, total
        total += 1
        npass += ok
        print("M14(%s) %s %s%s" % (name, "ok" if ok else "WRONG", ln, ("  [%s]" % why) if why else ""))

    for name, args, (qr, sr), want, pre, post in cases:
        lines = synth(**args)
        try:
            live, per = parse(lines)
            f, verdict, reason = estimate(live, per, qr, sr)
            out = line(f, verdict, reason)
            why = []
            if pre is not None and not pre(f, lines):
                why.append("precondition does not hold")
            if verdict != want["verdict"]:
                why.append("verdict %s, want %s" % (verdict, want["verdict"]))
            if reason != want.get("reason"):
                why.append("reason %s, want %s" % (reason, want.get("reason")))
            if "lost" in want and f["lost"] != want["lost"]:
                why.append("lost %s, want %s" % (f["lost"], want["lost"]))
            if "quiet_clean" in want and f["quiet_clean"] != want["quiet_clean"]:
                why.append("quiet_clean %s, want %s" % (f["quiet_clean"], want["quiet_clean"]))
            if "tps" in want and not (f["ticks_per_slot"] is not None and abs(f["ticks_per_slot"] - want["tps"]) <= 0.01):
                why.append("ticks_per_slot %s, want %s +-0.01" % (f["ticks_per_slot"], want["tps"]))
            if "max_le" in want and not (f["max_abs_resid_us"] is not None and f["max_abs_resid_us"] <= want["max_le"]):
                why.append("max %s > %s" % (f["max_abs_resid_us"], want["max_le"]))
            if "res_le" in want and not (f["resolution_ticks"] is not None and f["resolution_ticks"] <= want["res_le"]):
                why.append("resolution %s > %s" % (f["resolution_ticks"], want["res_le"]))
            if post is not None and not post(f, lines):
                why.append("oracle check failed")
            report(name, not why, out, "; ".join(why))
        except Exception as e:   # a case that raises is WRONG
            report(name, False, "exception", "%s: %s" % (type(e).__name__, e))

    # (s) the seed step on its own: 20 pairs of exactly 50 x c and one of 50.4 x c give exactly c.
    try:
        c = 20000.25
        d = [50 * c] * 20 + [50.4 * c]
        c1, kq, why = seed_step(d, c, PER_TICKS)
        report("s", why is None and c1 == c, "seed c1=%r want %r" % (c1, c), "" if (why is None and c1 == c) else "median expected")
    except Exception as e:
        report("s", False, "exception", "%s: %s" % (type(e).__name__, e))
    print("SELFTEST pass=%d fail=%d" % (npass, total - npass))
    return 0 if npass == total else 1


class Parser(argparse.ArgumentParser):
    def error(self, message):
        """Every bad invocation exits 3 with one line on stderr (a FAIL or NOT-DECIDED code would lie)."""
        sys.stderr.write("bench_cycle: error: %s\n" % " ".join(str(message).split()))
        sys.exit(3)


def rng_arg(s):
    a, b = s.split(":")
    a, b = int(a), int(b)
    if b <= a:
        raise argparse.ArgumentTypeError("range a:b needs b > a")
    return a, b


def main():
    ap = Parser(description=__doc__.splitlines()[0])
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
    try:
        with open(a.log, errors="replace") as fh:
            live, per = parse(fh)
    except OSError as e:
        ap.error("cannot read %s: %s" % (a.log, e.strerror or e))
    if a.per:
        per = a.per
    f, verdict, reason = estimate(live, per, a.quiet, a.stress)
    print(line(f, verdict, reason))
    return {"PASS": 0, "FAIL": 1, "NOT-DECIDED": 2}[verdict]


if __name__ == "__main__":
    sys.exit(main())
