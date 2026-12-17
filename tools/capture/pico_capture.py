#!/usr/bin/env python3
"""PicoScope 4000A acquisition for bench captures (plan 14, section 6.12).

Runs on WINDOWS Python >= 3.9 with picosdk and numpy, called from WSL (see README.md).
Needs exclusive access to the scope: close PicoScope 7 first. Never part of loop C.

  pico_capture.py block  --out <file.npz|file.csv> [--duration-ms 100] [--timebase 7]
                         [--channels A,B] [--sdk-dir DIR]
  pico_capture.py stream --seconds N --report <file.report.txt> [--sample-us 1]
                         [--threshold 1.65] [--hysteresis 0.33] [--edges-out <file.npz>]
                         --max-gap-us N [--channel A] [--teeth N] [--gap-ratio-min 2.0]
                         [--index-channel B --edges-per-index M] [--sdk-dir DIR]

Channels: A = crank (GPIO 17), B = cam (GPIO 9); block --channels picks any of A,B,C,D
(default A,B; e.g. C,D for the P4 probes); stream is fixed to A,B. DC coupling, +/-5 V range, x1 probes.
Exit: 0 captured (stream: and verdict PASS), 1 verdict FAIL, 2 usage / open failure / scope
busy, 3 timeout, 4 over-range on a channel, 5 samples lost in streaming.
"""
import argparse
import ctypes
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import edge_checks as ec  # noqa: E402  (standard library only)

CSV_MAX_SAMPLES = 200000
RANGE_V = 5.0
CHANNELS = ("A", "B")
ALL_CHANNELS = ("A", "B", "C", "D")     # the 4425A has four analogue channels
OPEN_BUSY_STATUS = 3        # seen while PicoScope 7 holds the scope


class Fatal(Exception):
    def __init__(self, msg, code):
        Exception.__init__(self, msg)
        self.code = code


# --------------------------------------------------------------------------- SDK access

def load_sdk(sdk_dir):
    """Import picosdk with the driver DLL folder first on PATH. Returns (np, ps, status_names)."""
    sdk_dir = sdk_dir or os.environ.get("PICO_SDK_DIR")
    if sdk_dir:
        if not os.path.isdir(sdk_dir):
            raise Fatal("SDK directory does not exist: %s" % sdk_dir, 2)
        os.environ["PATH"] = sdk_dir + os.pathsep + os.environ.get("PATH", "")
        if hasattr(os, "add_dll_directory"):
            os.add_dll_directory(sdk_dir)
    try:
        import numpy as np
        from picosdk.ps4000a import ps4000a as ps
        from picosdk.constants import PICO_STATUS
    except (ImportError, OSError) as e:
        raise Fatal("cannot load numpy / picosdk / the PicoScope driver (%s). Run this with "
                    "Windows Python that has picosdk and numpy, and give the driver folder "
                    "with --sdk-dir or PICO_SDK_DIR (the PicoScope 7 install folder)." % e, 2)
    names = {v: k for k, v in PICO_STATUS.items()}
    return np, ps, names


def open_unit(ps, names):
    h = ctypes.c_int16()
    st = ps.ps4000aOpenUnit(ctypes.byref(h), None)
    if st in (282, 286):   # USB power source notices: accept the reduced-power state
        st = ps.ps4000aChangePowerSource(h, st)
    if st != 0 or h.value <= 0:
        if st == OPEN_BUSY_STATUS:
            raise Fatal("could not open the scope (status %d %s). Another program has it: "
                        "close PicoScope 7 and try again." % (st, names.get(st, "?")), 2)
        raise Fatal("could not open the scope (status %d %s). Check the USB cable and that "
                    "PicoScope 7 is closed." % (st, names.get(st, "?")), 2)
    info = {}
    for key, idx in (("variant", 3), ("serial", 4)):
        buf = ctypes.create_string_buffer(64)
        n = ctypes.c_int16()
        ps.ps4000aGetUnitInfo(h, buf, 64, ctypes.byref(n), idx)
        info[key] = buf.value.decode(errors="replace")
    return h, info


def chk(status, names, what):
    if status != 0:
        raise Fatal("%s failed: status %d %s" % (what, status, names.get(status, "?")), 2)


def parse_channels(text):
    """'C,D' -> ('C', 'D'). Upper-cased, order kept, 1..4 distinct names from A-D."""
    chans = tuple(t.strip().upper() for t in str(text).split(","))
    for c in chans:
        if c not in ALL_CHANNELS:
            raise Fatal("--channels: %r is not a 4425A channel (use A, B, C, D, "
                        "comma-separated, e.g. C,D)" % c, 2)
    if len(set(chans)) != len(chans):
        raise Fatal("--channels: duplicate channel in %r" % text, 2)
    return chans


def setup_channels(ps, h, names, channels=CHANNELS):
    rng = ps.PICO_CONNECT_PROBE_RANGE["PICO_X1_PROBE_5V"]
    for ch in channels:
        chk(ps.ps4000aSetChannel(h, ps.PS4000A_CHANNEL["PS4000A_CHANNEL_" + ch], 1,
                                 ps.PS4000A_COUPLING["PS4000A_DC"], rng, 0.0), names,
            "SetChannel " + ch)


# --------------------------------------------------------------------------- block

def write_csv(path, dt, volts, channels=CHANNELS):
    with open(path, "w", newline="\n") as f:
        f.write("Time," + ",".join("Channel " + c for c in channels) + "\n")
        f.write("(s)" + ",(V)" * len(channels) + "\n")
        cols = [volts[c] for c in channels]
        for i in range(len(cols[0])):
            f.write("%.9f," % (i * dt) + ",".join("%.4f" % col[i] for col in cols) + "\n")


def cmd_block(args):
    if args.duration_ms <= 0:
        raise Fatal("--duration-ms must be positive", 2)
    chans = parse_channels(args.channels)
    csv_out = args.out.lower().endswith(".csv")
    if not (csv_out or args.out.lower().endswith(".npz")):
        raise Fatal("--out must end in .npz or .csv", 2)
    np, ps, names = load_sdk(args.sdk_dir)
    h, info = open_unit(ps, names)
    try:
        setup_channels(ps, h, names, chans)
        interval_ns = ctypes.c_float()
        max_samples = ctypes.c_int32()
        chk(ps.ps4000aGetTimebase2(h, args.timebase, 1000, ctypes.byref(interval_ns),
                                   ctypes.byref(max_samples), 0), names, "GetTimebase2")
        dt = interval_ns.value * 1e-9
        n = int(args.duration_ms * 1e-3 / dt)
        if csv_out and n > CSV_MAX_SAMPLES:
            raise Fatal("%d samples (%.1f ms at %.1f ns) is above the %d-sample CSV limit; "
                        "use --duration-ms %.1f, or write .npz" %
                        (n, args.duration_ms, dt * 1e9, CSV_MAX_SAMPLES,
                         CSV_MAX_SAMPLES * dt * 1e3), 2)
        chk(ps.ps4000aGetTimebase2(h, args.timebase, n, ctypes.byref(interval_ns),
                                   ctypes.byref(max_samples), 0), names,
            "GetTimebase2 for %d samples" % n)
        dt = interval_ns.value * 1e-9
        ps.ps4000aSetSimpleTrigger(h, 0, 0, 0, 2, 0, 0)    # trigger off: free-running block
        bufs = {}
        for ch in chans:
            b = (ctypes.c_int16 * n)()
            bufs[ch] = b
            chk(ps.ps4000aSetDataBuffers(h, ps.PS4000A_CHANNEL["PS4000A_CHANNEL_" + ch],
                                         ctypes.byref(b), None, n, 0, 0), names,
                "SetDataBuffers " + ch)
        chk(ps.ps4000aRunBlock(h, 0, n, args.timebase, None, 0, None, None), names, "RunBlock")
        ready = ctypes.c_int16(0)
        t0 = time.time()
        limit = args.duration_ms * 1e-3 * 2 + 10
        while not ready.value:
            ps.ps4000aIsReady(h, ctypes.byref(ready))
            if time.time() - t0 > limit:
                raise Fatal("timeout: block capture not ready after %.0f s" % limit, 3)
            time.sleep(0.001)
        got = ctypes.c_uint32(n)
        ovf = ctypes.c_int16()
        chk(ps.ps4000aGetValues(h, 0, ctypes.byref(got), 1, 0, 0, ctypes.byref(ovf)), names,
            "GetValues")
        maxadc = ctypes.c_int16()
        ps.ps4000aMaximumValue(h, ctypes.byref(maxadc))
    finally:
        ps.ps4000aStop(h)
        ps.ps4000aCloseUnit(h)

    got_n = got.value
    volts = {ch: np.frombuffer(bufs[ch], dtype=np.int16)[:got_n].astype(np.float32)
             * (RANGE_V / maxadc.value) for ch in chans}
    if csv_out:
        write_csv(args.out, dt, volts, chans)
    else:
        np.savez_compressed(args.out, dt=dt, **dict(volts,
                            variant=info["variant"], serial=info["serial"],
                            timebase=args.timebase, overflow_flags=int(ovf.value)))
    print("unit=%s serial=%s timebase=%d sample_interval_ns=%.2f samples=%d duration_ms=%.3f "
          "overflow_flags=0x%x out=%s" % (info["variant"], info["serial"], args.timebase,
                                          dt * 1e9, got_n, got_n * dt * 1e3, ovf.value, args.out))
    for ch in chans:
        v = volts[ch]
        print("channel %s: min=%.3f V max=%.3f V" % (ch, float(v.min()), float(v.max())))
    if ovf.value:
        raise Fatal("over-range on channel flags 0x%x: the signal exceeds +/-%g V; the "
                    "capture is not usable as a pass" % (ovf.value, RANGE_V), 4)
    return 0


# --------------------------------------------------------------------------- stream

class NpDigitiser(object):
    """Vectorised twin of edge_checks.Digitiser working on raw ADC counts; keeps state."""

    def __init__(self, np, hi, lo):
        self.np, self.hi, self.lo, self.state = np, hi, lo, -1

    def feed(self, raw, offset):
        np = self.np
        n = len(raw)
        lvl = np.full(n, -1, dtype=np.int8)
        lvl[raw >= self.hi] = 1
        lvl[raw <= self.lo] = 0
        idx = np.where(lvl >= 0, np.arange(n), -1)
        np.maximum.accumulate(idx, out=idx)
        filled = np.where(idx >= 0, lvl[np.clip(idx, 0, None)], self.state).astype(np.int8)
        prev = np.concatenate((np.array([self.state], dtype=np.int8), filled[:-1]))
        rising = np.flatnonzero((prev == 0) & (filled == 1)) + offset
        self.state = int(filled[-1])
        return rising


def cmd_stream(args):
    ec.validate_soak_args(args)
    if args.seconds <= 0 or args.sample_us < 1:
        raise Fatal("--seconds must be positive and --sample-us at least 1", 2)
    np, ps, names = load_sdk(args.sdk_dir)
    h, info = open_unit(ps, names)
    BUF = 1 << 21
    lost = [0]
    over = [0]
    total = [0]
    chunks = {ch: [] for ch in CHANNELS}
    expect = [0]
    cb_error = []
    last_cb = [time.time()]
    try:
        setup_channels(ps, h, names)
        maxadc = ctypes.c_int16()
        ps.ps4000aMaximumValue(h, ctypes.byref(maxadc))
        scale = maxadc.value / RANGE_V
        hi = int(round((args.threshold + args.hysteresis / 2.0) * scale))
        lo = int(round((args.threshold - args.hysteresis / 2.0) * scale))
        dig = {ch: NpDigitiser(np, hi, lo) for ch in CHANNELS}
        bufs = {}
        for ch in CHANNELS:
            b = (ctypes.c_int16 * BUF)()
            bufs[ch] = b
            chk(ps.ps4000aSetDataBuffer(h, ps.PS4000A_CHANNEL["PS4000A_CHANNEL_" + ch],
                                        ctypes.byref(b), BUF, 0, 0), names,
                "SetDataBuffer " + ch)
        views = {ch: np.frombuffer(bufs[ch], dtype=np.int16) for ch in CHANNELS}
        interval = ctypes.c_uint32(args.sample_us)
        chk(ps.ps4000aRunStreaming(h, ctypes.byref(interval), 3, 0, 0, 0, 1, 0, BUF), names,
            "RunStreaming")
        dt = interval.value * 1e-6
        target = int(args.seconds / dt)

        def on_ready(handle, n_samples, start, overflow, trig_at, trig, auto, param):
            try:
                handle_chunk(n_samples, start, overflow)
            except Exception as e:      # ctypes would swallow it: remember and stop
                cb_error.append(repr(e))

        def handle_chunk(n_samples, start, overflow):
            last_cb[0] = time.time()
            if n_samples <= 0:
                return
            if start != expect[0]:
                lost[0] += (start - expect[0]) % BUF or BUF
            expect[0] = (start + n_samples) % BUF
            if overflow:
                over[0] |= overflow
            for ch in CHANNELS:
                raw = views[ch][start:start + n_samples]
                chunks[ch].append(dig[ch].feed(raw, total[0]))
            total[0] += n_samples

        cb = ps.StreamingReadyType(on_ready)
        t0 = time.time()
        while total[0] < target:
            st = ps.ps4000aGetStreamingLatestValues(h, cb, None)
            if cb_error:
                raise Fatal("error inside the streaming callback: %s" % cb_error[0], 2)
            if st != 0:
                lost[0] += 1
                print("streaming status %d %s" % (st, names.get(st, "?")), file=sys.stderr)
                break
            if time.time() - t0 > args.seconds * 1.5 + 15 or time.time() - last_cb[0] > 10:
                raise Fatal("timeout: %d of %d samples after %.0f s"
                            % (total[0], target, time.time() - t0), 3)
            time.sleep(0.002)
        wall = time.time() - t0
    finally:
        ps.ps4000aStop(h)
        ps.ps4000aCloseUnit(h)

    edges = {}
    for ch in CHANNELS:
        arr = np.concatenate(chunks[ch]) if chunks[ch] else np.zeros(0, dtype=np.int64)
        edges[ch] = arr.astype(np.float64) * dt
    duration = total[0] * dt
    meta = {"dt": dt, "duration_s": duration, "lost_samples": float(lost[0]),
            "overrange": float(1 if over[0] else 0)}
    if args.edges_out:
        np.savez(args.edges_out, A=edges["A"], B=edges["B"], dt=dt, duration_s=duration,
                 lost_samples=int(lost[0]), overrange=int(1 if over[0] else 0))
    ok, lines = ec.soak_check({k: v.tolist() for k, v in edges.items()}, args.channel,
                              args.max_gap_us, args.teeth, args.gap_ratio_min,
                              args.gap_ratio_max, args.index_channel, args.edges_per_index,
                              meta)
    head = ["unit=%s serial=%s" % (info["variant"], info["serial"]),
            "sample_interval_us=%g samples_per_channel=%d duration_s=%.3f wall_s=%.1f"
            % (dt * 1e6, total[0], duration, wall),
            "threshold_v=%g hysteresis_v=%g (counts hi=%d lo=%d) coupling=DC range=+/-%g V x1"
            % (args.threshold, args.hysteresis, hi, lo, RANGE_V),
            "rising_edges A=%d B=%d" % (len(edges["A"]), len(edges["B"])),
            "raw samples are not stored; edge times are stamped with the sample that crossed "
            "the upper threshold"]
    text = "\n".join(head + lines) + "\n"
    with open(args.report, "w", encoding="utf-8") as f:
        f.write(text)
    print(text, end="")
    if lost[0]:
        print("exit 5: samples lost in streaming (%d); this capture is not a pass" % lost[0],
              file=sys.stderr)
        return 5
    if over[0]:
        print("exit 4: over-range on a channel (flags 0x%x)" % over[0], file=sys.stderr)
        return 4
    return 0 if ok else 1


# --------------------------------------------------------------------------- command

def build_parser():
    p = argparse.ArgumentParser(prog="pico_capture.py", description=__doc__.split("\n\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("block", help="one free-running block capture (default channels A and B)")
    b.add_argument("--out", required=True)
    b.add_argument("--duration-ms", type=float, default=100.0)
    b.add_argument("--timebase", type=int, default=7,
                   help="two channels: tb 0,1 invalid; tb 2 = 10 ns; tb >= 3 = (tb - 2) x 20 ns (7 = 100 ns); interval is the driver-reported one")
    b.add_argument("--channels", default="A,B",
                   help="comma-separated channels to capture, any of A,B,C,D (default A,B)")
    b.add_argument("--sdk-dir")
    s = sub.add_parser("stream", help="streaming soak: edges are checked as data arrives")
    s.add_argument("--seconds", type=float, required=True)
    s.add_argument("--report", required=True)
    s.add_argument("--sample-us", type=int, default=1)
    s.add_argument("--threshold", type=float, default=1.65)
    s.add_argument("--hysteresis", type=float, default=0.33)
    s.add_argument("--edges-out")
    s.add_argument("--sdk-dir")
    ec.add_soak_options(s)
    return p


def main(argv=None):
    args = build_parser().parse_args(argv)
    try:
        return cmd_block(args) if args.cmd == "block" else cmd_stream(args)
    except Fatal as e:
        print("error: %s" % e, file=sys.stderr)
        return e.code
    except ec.InputError as e:
        print("error: %s" % e, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
