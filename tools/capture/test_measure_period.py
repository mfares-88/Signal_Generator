#!/usr/bin/env python3
"""Self-test for measure_period.py (plan 12, section 6.8). Standard library only.

Writes deterministic synthetic CSVs to a temporary directory, runs the tool as a
subprocess with the same interpreter and checks exit code, verdict line and numbers.
Prints "measure-period: <n> checks, 0 failure(s)"; exit 1 on any failure.
"""
import ast
import os
import random
import subprocess
import sys
import tempfile

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "measure_period.py")
TICK = 25e-9

checks = 0
failures = 0


def check(cond, what):
    global checks, failures
    checks += 1
    if not cond:
        failures += 1
        print("FAIL: " + what)


def make_wave(edges, width, dt, span, tr, noise_sigma=0.0, rng=None, amp=3.3):
    """Sampled pulse train. edges = rising-edge times (s). Returns (times, values)."""
    n = int(round(span / dt))
    vals = [0.0] * n
    for te in edges:
        i0 = max(0, int((te - tr) / dt) - 1)
        i1 = min(n - 1, int((te + width + tr) / dt) + 2)
        for i in range(i0, i1 + 1):
            t = i * dt
            if tr > 0:
                up = min(1.0, max(0.0, (t - te) / tr))
                dn = min(1.0, max(0.0, (t - te - width) / tr))
            else:
                up = 1.0 if t >= te else 0.0
                dn = 1.0 if t >= te + width else 0.0
            v = (up - dn) * amp
            if v > vals[i]:
                vals[i] = v
    if noise_sigma > 0:
        s = noise_sigma * amp
        vals = [v + rng.gauss(0.0, s) for v in vals]
    return [i * dt for i in range(n)], vals


def uniform_edges(period, span, start=10e-6):
    out = []
    t = start
    while t < span - period:
        out.append(t)
        t += period
    return out


def fmt(x, dec_comma):
    s = "%.12g" % x
    return s.replace(".", ",") if dec_comma else s


def write_csv(path, times, cols, names=("Channel A",), delim=",", tscale=1e3,
              tunit="(ms)", dec_comma=False, units_row=True, crlf=False, bom=False):
    nl = "\r\n" if crlf else "\n"
    with open(path, "w", encoding="utf-8", newline="") as f:
        if bom:
            f.write("﻿")
        f.write(delim.join(["Time"] + list(names)) + nl)
        if units_row:
            f.write(delim.join([tunit] + ["(V)"] * len(cols)) + nl)
        for k, t in enumerate(times):
            row = [fmt(t * tscale, dec_comma)] + [fmt(c[k], dec_comma) for c in cols]
            f.write(delim.join(row) + nl)


def run(args):
    p = subprocess.run([sys.executable, "-I", "-S", TOOL] + args, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, universal_newlines=True)
    lines = [ln for ln in p.stdout.splitlines() if ln.strip()]
    kv = {}
    for ln in lines:
        if "=" in ln:
            k, v = ln.split("=", 1)
            kv[k] = v
    verdict = lines[-1] if lines and lines[-1].startswith("VERDICT") else None
    return p.returncode, verdict, kv, p.stderr, lines


def expect(name, args, code, verdict, kv_checks=()):
    rc, v, kv, err, lines = run(args)
    check(rc == code, "%s: exit %d expected %d (stderr=%r)" % (name, rc, code, err.strip()))
    if verdict is None:
        check(v is None and not any(l.startswith("VERDICT") for l in lines),
              "%s: no VERDICT line expected, got %r" % (name, v))
        check(err.strip() != "", "%s: message on stderr expected" % name)
    else:
        check(v == verdict, "%s: verdict %r expected %r" % (name, v, verdict))
    for key, target, tol in kv_checks:
        try:
            val = float(kv[key])
            check(abs(val - target) <= tol,
                  "%s: %s=%s expected %s +- %s" % (name, key, kv[key], target, tol))
        except (KeyError, ValueError):
            check(False, "%s: key %s missing or not numeric" % (name, key))
    return kv


def tool_imports():
    """Top-level module names the tool imports, plus any dynamic-import use."""
    with open(TOOL, encoding="utf-8") as f:
        tree = ast.parse(f.read(), TOOL)
    mods, dynamic = set(), []
    for node in ast.walk(tree):
        if isinstance(node, ast.Import):
            mods.update(a.name.split(".")[0] for a in node.names)
        elif isinstance(node, ast.ImportFrom):
            if node.level:
                mods.add("." * node.level + (node.module or ""))  # relative: never stdlib
            else:
                mods.add((node.module or "").split(".")[0])
        elif isinstance(node, ast.Call):
            fn = node.func
            name = fn.id if isinstance(fn, ast.Name) else getattr(fn, "attr", "")
            if name in ("__import__", "import_module"):
                dynamic.append(name)
    return mods, dynamic


def check_stdlib_only():
    if not hasattr(sys, "stdlib_module_names"):  # Python < 3.10
        print("NOTE: sys.stdlib_module_names unavailable (Python < 3.10); "
              "stdlib-only import check skipped, relying on the -I -S child run")
        return
    mods, dynamic = tool_imports()
    extra = sorted(m for m in mods if m not in sys.stdlib_module_names)
    check(not extra, "tool imports non-stdlib module(s): %s" % ", ".join(extra))
    check(not dynamic, "tool uses dynamic import (%s); cannot prove stdlib only"
          % ", ".join(sorted(set(dynamic))))


def main():
    check_stdlib_only()
    rng = random.Random(12345)
    tmp = tempfile.mkdtemp(prefix="measure_period_test_")

    def path(n):
        return os.path.join(tmp, n)

    TM = ["--edges-per-cycle", "1", "--slots-per-cycle", "4", "--require-tick-match"]

    # exact-N: 741 ticks x 4 slots
    per = 4 * 741 * TICK
    t, v = make_wave(uniform_edges(per, 50e-3), per / 2, 0.5e-6, 50e-3, 1e-6)
    write_csv(path("exact.csv"), t, [v])
    expect("exact-N", [path("exact.csv"), "--channel", "A"] + TM + ["--expected-ticks", "741"],
           0, "VERDICT PASS", [("implied_ticks_per_slot", 741, 0.05)])
    expect("measure only", [path("exact.csv"), "--channel", "A", "--edges-per-cycle", "1",
                            "--slots-per-cycle", "4"], 0, "VERDICT MEASURED",
           [("implied_ticks_per_slot", 741, 0.05), ("edge_frequency_hz", 1 / per, 5.0)])
    rc, v_, kv, _, lines = run([path("exact.csv"), "--channel", "A"])
    check(rc == 0 and v_ == "VERDICT MEASURED" and "expected_ticks" not in kv
          and "error_pct" not in kv, "measure only without slots: inapplicable keys omitted")

    # N+1 at 741
    per = 4 * 742 * TICK
    t, v = make_wave(uniform_edges(per, 50e-3), per / 2, 0.5e-6, 50e-3, 1e-6)
    write_csv(path("np1.csv"), t, [v])
    expect("N+1", [path("np1.csv"), "--channel", "A"] + TM + ["--expected-ticks", "741"],
           1, "VERDICT FAIL-N+1", [("implied_ticks_per_slot", 742, 0.05)])

    # N+1 at 1111: inside the 0.1 % window but caught by the tick rule
    per = 2 * 1112 * TICK
    t, v = make_wave(uniform_edges(per, 50e-3), per / 2, 0.5e-6, 50e-3, 1e-6)
    write_csv(path("np1_1111.csv"), t, [v])
    args = ["--channel", "A", "--edges-per-cycle", "1", "--slots-per-cycle", "2",
            "--expected-ticks", "1111"]
    kv = expect("N+1 at 1111", [path("np1_1111.csv")] + args + ["--require-tick-match"],
                1, "VERDICT FAIL-N+1", [("error_pct", 0.09, 0.02)])
    expect("N+1 at 1111 window only", [path("np1_1111.csv")] + args, 0, "VERDICT PASS")

    # noisy
    per = 4 * 741 * TICK
    ed = [e + rng.uniform(-2e-6, 2e-6) for e in uniform_edges(per, 50e-3)]
    t, v = make_wave(ed, per / 2, 0.5e-6, 50e-3, 20e-9, 0.03, rng)
    write_csv(path("noisy.csv"), t, [v])
    expect("noisy", [path("noisy.csv"), "--channel", "A"] + TM + ["--expected-ticks", "741"],
           0, "VERDICT PASS", [("implied_ticks_per_slot", 741, 0.30)])

    # old firmware: 27 us per slot at 1 MHz
    per = 2 * 27e-6
    t, v = make_wave(uniform_edges(per, 50e-3), per / 2, 0.5e-6, 50e-3, 1e-6)
    write_csv(path("old.csv"), t, [v])
    expect("old firmware", [path("old.csv"), "--channel", "A", "--edges-per-cycle", "1",
                            "--slots-per-cycle", "2", "--expected-ticks", "1111"],
           1, "VERDICT FAIL")

    # missing teeth 60-2
    slot = 3333 * TICK
    pitch = 2 * slot
    ed = []
    for rev in range(3):
        for k in range(58):
            ed.append(20e-6 + rev * 60 * pitch + k * pitch)
    t, v = make_wave(ed, slot, 0.5e-6, 32e-3, 1e-6)
    write_csv(path("mt.csv"), t, [v])
    kv = expect("missing teeth", [path("mt.csv"), "--channel", "A", "--edges-per-cycle", "58",
                                  "--slots-per-cycle", "120", "--expected-ticks", "3333"],
                0, "VERDICT PASS")
    try:
        ratio = float(kv["edge_interval_s_max"]) / float(kv["edge_interval_s_min"])
        check(abs(ratio - 3.0) < 0.05, "missing teeth: gap ratio %.3f expected ~3" % ratio)
    except (KeyError, ValueError):
        check(False, "missing teeth: edge interval keys missing")

    # low duty cam: one 1-slot pulse per 240 slots
    slot = 6667 * TICK
    cyc = 240 * slot
    ed = [0.5e-3 + k * cyc for k in range(3)]
    t, v = make_wave(ed, slot, 1e-6, 0.13, 1e-6)
    write_csv(path("cam.csv"), t, [v])
    expect("low duty", [path("cam.csv"), "--channel", "A", "--edges-per-cycle", "1",
                        "--slots-per-cycle", "240", "--expected-ticks", "6667"],
           0, "VERDICT PASS")

    # formats
    per = 4 * 741 * TICK
    t, v = make_wave(uniform_edges(per, 20e-3), per / 2, 0.5e-6, 20e-3, 1e-6)
    decoy_per = per / 2
    _, d = make_wave(uniform_edges(decoy_per, 20e-3), decoy_per / 2, 0.5e-6, 20e-3, 1e-6)
    base = ["--edges-per-cycle", "1", "--slots-per-cycle", "4", "--expected-ticks", "741",
            "--require-tick-match"]
    write_csv(path("f_s.csv"), t, [v], tscale=1.0, tunit="(s)")
    expect("format (s)", [path("f_s.csv"), "--channel", "A"] + base, 0, "VERDICT PASS")
    write_csv(path("f_us.csv"), t, [v], tscale=1e6, tunit="(us)")
    expect("format (us)", [path("f_us.csv"), "--channel", "A"] + base, 0, "VERDICT PASS")
    write_csv(path("f_mu.csv"), t, [v], tscale=1e6, tunit="(µs)")
    expect("format (micro sign)", [path("f_mu.csv"), "--channel", "A"] + base, 0, "VERDICT PASS")
    write_csv(path("f_ns.csv"), t, [v], tscale=1e9, tunit="(ns)")
    expect("format (ns)", [path("f_ns.csv"), "--channel", "A"] + base, 0, "VERDICT PASS")
    write_csv(path("f_semi.csv"), t, [v], delim=";", dec_comma=True)
    expect("format ; decimal comma", [path("f_semi.csv"), "--channel", "A"] + base,
           0, "VERDICT PASS")
    write_csv(path("f_tab.csv"), t, [v], delim="\t", dec_comma=True)
    expect("format TAB decimal comma", [path("f_tab.csv"), "--channel", "A"] + base,
           0, "VERDICT PASS")
    write_csv(path("f_nounit.csv"), t, [v], units_row=False)
    expect("format no units row + --time-unit ms",
           [path("f_nounit.csv"), "--channel", "A", "--time-unit", "ms"] + base,
           0, "VERDICT PASS")
    write_csv(path("f_two.csv"), t, [d, v], names=("Channel A", "Channel B"))
    expect("format second channel by name", [path("f_two.csv"), "--channel", "B"] + base,
           0, "VERDICT PASS")
    expect("format second channel by full name",
           [path("f_two.csv"), "--channel", "channel b"] + base, 0, "VERDICT PASS")
    expect("format second channel by index", [path("f_two.csv"), "--channel", "2"] + base,
           0, "VERDICT PASS")
    expect("format first channel is the decoy", [path("f_two.csv"), "--channel", "A"] + base,
           1, "VERDICT FAIL")
    write_csv(path("f_crlf.csv"), t, [v], crlf=True, bom=True)
    expect("format CRLF + BOM", [path("f_crlf.csv"), "--channel", "A"] + base,
           0, "VERDICT PASS")
    write_csv(path("f_override.csv"), t, [v], tscale=1e6, tunit="(ms)")
    expect("--time-unit overrides units row",
           [path("f_override.csv"), "--channel", "A", "--time-unit", "us"] + base,
           0, "VERDICT PASS")

    # rows that are not numbers are skipped and counted
    with open(path("f_s.csv"), encoding="utf-8") as f:
        rows = f.read().splitlines()
    rows[10] = "∞,∞"
    rows[11] = ",3.3"
    with open(path("f_inf.csv"), "w", encoding="utf-8") as f:
        f.write("\n".join(rows) + "\n")
    kv = expect("skipped rows", [path("f_inf.csv"), "--channel", "A"] + base, 0, "VERDICT PASS",
                [("skipped_rows", 2, 0)])
    bad = rows[:3] + ["∞,∞"] * 1000 + rows[1003:]
    with open(path("f_manybad.csv"), "w", encoding="utf-8") as f:
        f.write("\n".join(bad) + "\n")
    expect("too many skipped rows", [path("f_manybad.csv"), "--channel", "A"] + base, 2, None)

    # time must increase
    rows2 = list(rows)
    rows2[20], rows2[21] = rows2[21], rows2[20]
    with open(path("f_back.csv"), "w", encoding="utf-8") as f:
        f.write("\n".join(rows2) + "\n")
    expect("time not increasing", [path("f_back.csv"), "--channel", "A"] + base, 2, None)

    # input problems
    expect("no units, no option", [path("f_nounit.csv"), "--channel", "A"] + base, 2, None)
    expect("unknown channel", [path("f_two.csv"), "--channel", "C"] + base, 2, None)
    expect("index out of range", [path("f_two.csv"), "--channel", "3"] + base, 2, None)
    expect("missing file", [path("none.csv"), "--channel", "A"], 2, None)
    expect("expected-ticks without slots",
           [path("exact.csv"), "--channel", "A", "--expected-ticks", "741"], 2, None)
    expect("require-tick-match without expected",
           [path("exact.csv"), "--channel", "A", "--slots-per-cycle", "4",
            "--require-tick-match"], 2, None)

    few = [1e-3, 2e-3, 3e-3]
    t, v = make_wave(few, 0.2e-3, 2e-6, 5e-3, 2e-6)
    write_csv(path("few.csv"), t, [v])
    expect("too short", [path("few.csv"), "--channel", "A", "--edges-per-cycle", "58"], 2, None)
    expect("just long enough", [path("few.csv"), "--channel", "A", "--edges-per-cycle", "2"],
           0, "VERDICT MEASURED")

    write_csv(path("flat.csv"), [i * 1e-6 for i in range(1000)], [[1.0] * 1000])
    expect("no signal", [path("flat.csv"), "--channel", "A"], 2, None)

    print("measure-period: %d checks, %d failure(s)" % (checks, failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
