#!/usr/bin/env python3
"""Self-test for edge_checks.py (plan 14, section 6.12). Standard library only.

Builds synthetic edge lists and CSV files, calls the module functions and the command line
(subprocess, same interpreter) and checks verdicts and exit codes.
Last line: "test_edge_checks: <n> checks, <f> failure(s)"; exit 1 on any failure.
Run as: python3 -I -S tools/capture/test_edge_checks.py
"""
import importlib.util
import os
import struct
import subprocess
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "edge_checks.py")
spec = importlib.util.spec_from_file_location("edge_checks", TOOL)
ec = importlib.util.module_from_spec(spec)
sys.modules["edge_checks"] = ec
spec.loader.exec_module(ec)

pspec = importlib.util.spec_from_file_location("pico_capture", os.path.join(HERE, "pico_capture.py"))
pc = importlib.util.module_from_spec(pspec)
sys.modules["pico_capture"] = pc
pspec.loader.exec_module(pc)

checks = 0
failures = 0


def check(cond, what):
    global checks, failures
    checks += 1
    if not cond:
        failures += 1
        print("FAIL: " + what)


# ------------------------------------------------------------------ generators

def crank_60_2(revs, rpm_of_t, t0=0.01):
    """Rising edges of a 60-2 wheel. rpm_of_t(t) gives RPM; one slot lasts 1/rpm seconds."""
    t, out = t0, []
    for _ in range(revs):
        for slot in range(60):
            if slot < 58:
                out.append(t)
            t += 1.0 / rpm_of_t(t)
    return out


def fixed(rpm):
    return lambda t: rpm


def sweep(rpm0, rate_per_s):
    return lambda t: rpm0 + rate_per_s * t


def soak(edges, **kw):
    kw.setdefault("max_gap_us", 45000)
    return ec.soak_check({"A": edges}, "A", **kw)


def rule_count(lines, rule):
    for ln in lines:
        if ln.startswith(rule + " "):
            return int(ln.rsplit("violations=", 1)[1])
    return None


def write_npy(z, name, values, dtype="<f8", code="d"):
    hdr = "{'descr': '%s', 'fortran_order': False, 'shape': (%s), }" % (
        dtype, "%d," % len(values) if len(values) != 1 else "1,")
    hdr += " " * ((64 - (10 + len(hdr) + 1) % 64) % 64) + "\n"
    raw = (b"\x93NUMPY\x01\x00" + struct.pack("<H", len(hdr)) + hdr.encode("latin-1")
           + struct.pack("<%d%s" % (len(values), code), *values))
    z.writestr(name + ".npy", raw)


def run_cli(args):
    p = subprocess.run([sys.executable, "-I", "-S", TOOL] + args, capture_output=True, text=True)
    return p.returncode, p.stdout, p.stderr


def run_tool(name, args):
    p = subprocess.run([sys.executable, "-I", "-S", os.path.join(HERE, name)] + args,
                       capture_output=True, text=True)
    return p.returncode, p.stdout, p.stderr


def write_csv(path, t, cols, names):
    with open(path, "w") as f:
        f.write("Time," + ",".join("Channel " + n for n in names) + "\n")
        f.write("(s)," + ",".join("(V)" for _ in names) + "\n")
        for i, tt in enumerate(t):
            f.write("%.9f,%s\n" % (tt, ",".join("%.4f" % c[i] for c in cols)))


# ------------------------------------------------------------------ tests

def test_soak():
    # clean 60-2, fixed RPM
    for rpm in (100, 3000, 6000):
        e = crank_60_2(12, fixed(rpm))
        ok, ln = soak(e, teeth=58)
        check(ok and ln[-1] == "VERDICT PASS", "clean 60-2 at %d RPM passes" % rpm)
    check(rule_count(ln, "R2") == 0, "clean 60-2 R2 has no violation")
    m = [x for x in ln if x.startswith("R2")][0]
    check("revolutions_checked=10" in m, "12 revolutions give 10 complete between gaps: " + m)

    # 1 RPM/ms sweep
    e = crank_60_2(100, sweep(300, 1000.0))
    ok, ln = soak(e, max_gap_us=45000, teeth=58)
    check(ok, "60-2 during a 1 RPM/ms sweep passes")

    # one missing tooth
    e = crank_60_2(12, fixed(3000))
    del e[58 * 5 + 20]
    ok, ln = soak(e, teeth=58)
    check(not ok and rule_count(ln, "R2") >= 1 and ln[-1] == "VERDICT FAIL",
          "one missing tooth fails R2")

    # one extra edge
    e = crank_60_2(12, fixed(3000))
    e.insert(58 * 5 + 20, (e[58 * 5 + 19] + e[58 * 5 + 20]) / 2.0)
    ok, ln = soak(e, teeth=58)
    check(not ok and rule_count(ln, "R2") >= 1, "one extra edge fails R2")

    # 600 ms gap
    e = crank_60_2(400, fixed(3000))
    cut = [x for x in e if not 2.0 <= x < 2.6]
    ok, ln = soak(cut, max_gap_us=45000)
    check(not ok and rule_count(ln, "R1") == 1, "a 600 ms gap fails R1 exactly once")
    check(any("violation t=" in x for x in ln), "the violation is listed with a timestamp")

    # trailing stall seen only through the capture duration
    e = crank_60_2(12, fixed(3000))
    ok, ln = ec.soak_check({"A": e}, "A", 45000, meta={"duration_s": e[-1] + 0.6})
    check(not ok and rule_count(ln, "R1") == 1, "a stall at the end of the capture fails R1")

    # R1 boundaries. Rule (README, soak R1): an interval above max-gap-us fails; exactly at it passes.
    # 62500 us = 0.0625 s is exact in binary, so "exactly at the limit" is exact here.
    check(62500 * 1e-6 == 0.0625, "R1 boundary limit 62500 us is exact in binary")
    for gap, want, tag in ((0.060, 1, "60 ms vs 45 ms (1x-2x)"), (0.0449, 0, "44.9 ms vs 45 ms"),
                           (0.0451, 1, "45.1 ms vs 45 ms"), (0.089, 1, "89 ms vs 45 ms (just under 2x)")):
        ok, ln = ec.soak_check({"A": [1.0, 1.0 + gap, 1.0 + 2 * gap]}, "A", 45000)
        n = rule_count(ln, "R1")
        check(n == 2 * want, "R1 interval %s -> %d violations, got %s" % (tag, 2 * want, n))
        ok, ln = ec.soak_check({"A": [1.0, 1.0 + gap]}, "A", 45000)
        check(rule_count(ln, "R1") == want, "R1 single interval %s -> %d violation" % (tag, want))
    ok, ln = ec.soak_check({"A": [1.0, 1.0625]}, "A", 62500)
    check(rule_count(ln, "R1") == 0 and ok, "R1 interval exactly at the limit passes")
    ok, ln = ec.soak_check({"A": [1.0, 1.0626]}, "A", 62500)
    check(rule_count(ln, "R1") == 1 and not ok, "R1 interval just above the limit fails")
    # head: first edge at t (capture starts at 0)
    for t0, want, tag in ((0.060, 1, "60 ms"), (0.0449, 0, "44.9 ms"), (0.089, 1, "89 ms")):
        ok, ln = ec.soak_check({"A": [t0, t0 + 0.01]}, "A", 45000, meta={"duration_s": t0 + 0.01})
        check(rule_count(ln, "R1") == want, "R1 head %s vs 45 ms -> %d" % (tag, want))
    ok, ln = ec.soak_check({"A": [0.0625, 0.0725]}, "A", 62500, meta={"duration_s": 0.0725})
    check(rule_count(ln, "R1") == 0, "R1 head exactly at the limit passes")
    ok, ln = ec.soak_check({"A": [0.0626, 0.0726]}, "A", 62500, meta={"duration_s": 0.0726})
    check(rule_count(ln, "R1") == 1, "R1 head just above the limit fails")
    # tail: last edge to end of capture
    for tl, want, tag in ((0.060, 1, "60 ms"), (0.0449, 0, "44.9 ms"), (0.089, 1, "89 ms")):
        ok, ln = ec.soak_check({"A": [0.0, 0.01]}, "A", 45000, meta={"duration_s": 0.01 + tl})
        check(rule_count(ln, "R1") == want, "R1 tail %s vs 45 ms -> %d" % (tag, want))
    ok, ln = ec.soak_check({"A": [0.0, 0.0625]}, "A", 62500, meta={"duration_s": 0.0625 + 0.0625})
    check(rule_count(ln, "R1") == 0 and ok, "R1 tail exactly at the limit passes")
    ok, ln = ec.soak_check({"A": [0.0, 0.0625]}, "A", 62500, meta={"duration_s": 0.0625 + 0.0626})
    check(rule_count(ln, "R1") == 1, "R1 tail just above the limit fails")

    # lost samples are never a pass
    e = crank_60_2(12, fixed(3000))
    ok, ln = ec.soak_check({"A": e}, "A", 45000, meta={"lost_samples": 4.0})
    check(not ok, "lost samples give FAIL")

    # fewer than 2 edges, and R2 with no complete revolution
    ok, ln = soak([0.1])
    check(not ok, "one edge cannot pass")
    ok, ln = soak(crank_60_2(1, fixed(3000)), teeth=58)
    check(not ok, "R2 with fewer than two gaps cannot pass")

    # R3
    p = 74.1e-6
    crank, idx = [], []
    t = 0.001
    for k in range(6):
        idx.append(t - p / 2)
        for _ in range(270):
            crank.append(t)
            t += p
    ok, ln = ec.soak_check({"A": crank, "B": idx}, "A", 6667, index_channel="B",
                           edges_per_index=270)
    check(ok and rule_count(ln, "R3") == 0, "270 edges per index passes R3")
    del crank[3 * 270 + 100]
    ok, ln = ec.soak_check({"A": crank, "B": idx}, "A", 6667, index_channel="B",
                           edges_per_index=270)
    check(not ok and rule_count(ln, "R3") == 1, "269 instead of 270 fails R3 once")
    check(any("269 edges" in x for x in ln), "the R3 violation names the count 269")

    # RPM steps with --teeth (plan 14 S4/S2: is R2 valid across a jump?)
    def stepped(rpm_a, rpm_b, t_jump):
        return lambda t: rpm_a if t < t_jump else rpm_b
    up = crank_60_2(150, stepped(100, 6000, 0.9))
    ok, ln = soak(up, max_gap_us=45000, teeth=58)
    check(ok, "R2 holds across an RPM step up (100 to 6000)")
    down = crank_60_2(150, stepped(6000, 100, 0.05))
    ok, ln = soak(down, max_gap_us=45000, teeth=58)
    check(not ok and rule_count(ln, "R2") >= 1,
          "R2 gives a false failure across an RPM step down (plan 14 S2/S4 finding)")
    ok, ln = soak(down, max_gap_us=45000, teeth=58, gap_ratio_max=4.0)
    check(ok, "R2 with --gap-ratio-max 4 holds across the step down")
    e = crank_60_2(12, fixed(3000))
    del e[58 * 5 + 20]
    ok, ln = soak(e, teeth=58, gap_ratio_max=4.0)
    check(not ok, "--gap-ratio-max 4 still fails a missing tooth")


def test_digitiser():
    d = ec.Digitiser(1.65, 0.33)
    r, f = d.feed([0, 0, 3.3, 3.3, 1.6, 1.7, 0, 3.3], 0.0, 1.0)
    check(r == [2.0, 7.0] and f == [6.0], "digitiser edges with hysteresis: %s %s" % (r, f))
    r2, _ = d.feed([3.3, 0, 3.3], 8.0, 1.0)
    check(r2 == [10.0], "digitiser keeps its state between chunks")
    d = ec.Digitiser()
    r, f = d.feed([3.3, 3.3, 0, 3.3], 0.0, 1.0)
    check(r == [3.0] and f == [2.0], "first high level is not an edge")
    d = ec.Digitiser()
    r, f = d.feed([1.6, 1.7, 1.6, 1.7], 0.0, 1.0)
    check(r == [] and f == [], "noise inside the hysteresis band makes no edge")


def test_files(tmp):
    e = crank_60_2(12, fixed(3000))
    idx = [e[0] - 1e-5, e[-1] + 1e-5]
    p = os.path.join(tmp, "good.npz")
    with zipfile.ZipFile(p, "w") as z:
        write_npy(z, "A", e)
        write_npy(z, "B", idx)
        write_npy(z, "dt", [1e-6])
        write_npy(z, "lost_samples", [0], "<i8", "q")
    edges, meta = ec.read_edges(p)
    check(len(edges["A"]) == len(e) and abs(edges["A"][5] - e[5]) < 1e-15, "npz edges read back")
    check(meta.get("lost_samples") == 0 and meta.get("dt") == 1e-6, "npz metadata read back")
    rc, out, err = run_cli(["soak", p, "--channel", "A", "--max-gap-us", "45000", "--teeth", "58"])
    check(rc == 0 and out.rstrip().endswith("VERDICT PASS"), "CLI soak on npz passes (rc=%d)" % rc)
    check("not_covered:" in out and "interval_min_us=" in out, "report has counts and not_covered")

    pt = os.path.join(tmp, "bad.txt")
    bad = list(e)
    del bad[100]
    ec.write_edges_text(pt, {"A": bad}, {"lost_samples": 0.0})
    rc, out, err = run_cli(["soak", pt, "--channel", "A", "--max-gap-us", "45000", "--teeth", "58"])
    check(rc == 1 and out.rstrip().endswith("VERDICT FAIL"), "CLI soak on text edges fails (rc=%d)" % rc)

    rc, out, err = run_cli(["soak", os.path.join(tmp, "nope.txt"), "--channel", "A",
                            "--max-gap-us", "1"])
    check(rc == 2, "missing edges file gives exit 2")
    rc, out, err = run_cli(["soak", pt, "--channel", "Z", "--max-gap-us", "1"])
    check(rc == 2, "unknown channel gives exit 2")
    rc, out, err = run_cli(["soak", pt, "--channel", "A", "--max-gap-us", "1",
                            "--index-channel", "B"])
    check(rc == 2, "--index-channel without --edges-per-index gives exit 2")

    # levels
    n = 400
    t = [i * 1e-6 for i in range(n)]
    quiet = [0.02 * ((i % 5) - 2) / 2.0 for i in range(n)]
    pq = os.path.join(tmp, "quiet.csv")
    write_csv(pq, t, [quiet, quiet], ["A", "B"])
    rc, out, err = run_cli(["levels", pq, "--channels", "A,B", "--max-abs-v", "0.3"])
    check(rc == 0 and out.rstrip().endswith("VERDICT PASS"), "quiet channels pass levels (rc=%d)" % rc)
    offs = [0.8] * n
    pl = os.path.join(tmp, "offset.csv")
    write_csv(pl, t, [quiet, offs], ["A", "B"])
    rc, out, err = run_cli(["levels", pl, "--channels", "A,B", "--max-abs-v", "0.3"])
    check(rc == 1 and "VERDICT FAIL" in out, "a non-zero level fails levels")
    stray = list(quiet)
    for i in range(200, 210):
        stray[i] = 3.3
    ps = os.path.join(tmp, "stray.csv")
    write_csv(ps, t, [stray, quiet], ["A", "B"])
    rc, out, err = run_cli(["levels", ps, "--channels", "A,B", "--max-abs-v", "0.3"])
    check(rc == 1 and "excursions=1" in out and "violation t=" in out,
          "a stray edge fails levels with one excursion")
    rc, out, err = run_cli(["levels", ps, "--channels", "C", "--max-abs-v", "0.3"])
    check(rc == 2, "unknown channel in levels gives exit 2")
    rc, out, err = run_cli(["levels", os.path.join(tmp, "none.csv"), "--channels", "A",
                            "--max-abs-v", "0.3"])
    check(rc == 2, "unreadable CSV gives exit 2")


def test_pico_channels(tmp):
    """CP1: pico_capture.py block --channels, no scope needed (fake driver, error paths)."""
    check(pc.parse_channels("A,B") == ("A", "B"), "channels A,B parse")
    check(pc.parse_channels("c, d") == ("C", "D"), "channels are upper-cased and trimmed")
    check(pc.parse_channels("D") == ("D",), "a single channel parses")
    for bad in ("E", "A,A", "", "A,,B", "A;B", "1"):
        try:
            pc.parse_channels(bad)
            check(False, "channels %r are rejected" % bad)
        except pc.Fatal as e:
            check(e.code == 2, "channels %r give exit code 2" % bad)

    class Fake(object):
        PICO_CONNECT_PROBE_RANGE = {"PICO_X1_PROBE_5V": 9}
        PS4000A_CHANNEL = {"PS4000A_CHANNEL_" + c: i for i, c in enumerate("ABCD")}
        PS4000A_COUPLING = {"PS4000A_DC": 1}

        def __init__(self):
            self.calls = []

        def ps4000aSetChannel(self, h, ch, en, cpl, rng, off):
            self.calls.append((ch, en, cpl, rng))
            return 0

    f = Fake()
    pc.setup_channels(f, 1, {})
    check([c[0] for c in f.calls] == [0, 1], "default setup enables channels A and B only")
    f = Fake()
    pc.setup_channels(f, 1, {}, pc.parse_channels("C,D"))
    check([c[0] for c in f.calls] == [2, 3] and all(c[1:] == (1, 1, 9) for c in f.calls),
          "C,D setup enables channels C and D only, DC, +/-5 V x1")

    d = os.path.join(tmp, "pc_default.csv")
    pc.write_csv(d, 1e-6, {"A": [0.0, 3.3], "B": [1.0, 2.0]})
    with open(d) as fh:
        txt = fh.read()
    check(txt == "Time,Channel A,Channel B\n(s),(V),(V)\n0.000000000,0.0000,1.0000\n"
                 "0.000001000,3.3000,2.0000\n", "default CSV layout is unchanged")
    cd = os.path.join(tmp, "pc_cd.csv")
    pc.write_csv(cd, 1e-6, {"C": [0.0, 3.3], "D": [1.0, 2.0]}, ("C", "D"))
    with open(cd) as fh:
        lines = fh.read().split("\n")
    check(lines[0] == "Time,Channel C,Channel D" and lines[1] == "(s),(V),(V)"
          and lines[2] == "0.000000000,0.0000,1.0000", "C,D CSV has Channel C / Channel D")
    rc, out, err = run_tool("pico_capture.py", ["block", "--help"])
    check(rc == 0 and "--channels" in out and "default A,B" in out, "block --help shows --channels")
    rc, out, err = run_tool("pico_capture.py", ["block", "--out", os.path.join(tmp, "x.csv"),
                                                 "--channels", "A,E"])
    check(rc == 2 and "not a 4425A channel" in err, "bad --channels exits 2 before any scope access")
    rc, out, err = run_tool("pico_capture.py", ["stream", "--help"])
    check(rc == 0 and "--channels" not in out, "stream does not take --channels")
    ns = pc.build_parser().parse_args(["block", "--out", "x.npz"])
    check(ns.channels == "A,B", "block default channels are A,B")


def main():
    test_soak()
    test_digitiser()
    with tempfile.TemporaryDirectory() as tmp:
        test_files(tmp)
        test_pico_channels(tmp)
    print("test_edge_checks: %d checks, %d failure(s)" % (checks, failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
