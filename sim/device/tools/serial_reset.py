#!/usr/bin/env python3
"""Reset a board by opening its serial port and print what it says (cycle 20 gate L4, helper of board_powercut.mjs).

    serial_reset.py --port /dev/ttyACM0 [--read-secs 12] [--pulse]

On the boards of this project (native USB serial) opening the port resets the chip (Linux asserts DTR/RTS on open),
which is the "reset line pulled" of plan row B-FW.8. --pulse also drives RTS low for 100 ms, for a port that does not.
Every line the board prints in --read-secs is written to standard output, prefixed "T+<seconds> ". Exit 0 when the
port opened, 2 when it did not.
"""
import argparse
import sys
import time

try:
    import serial  # pyserial
except ImportError:
    print("serial_reset: pyserial is not installed", file=sys.stderr)
    sys.exit(2)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True)
    ap.add_argument("--read-secs", type=float, default=12.0)
    ap.add_argument("--pulse", action="store_true")
    a = ap.parse_args()
    try:
        s = serial.Serial(a.port, 115200, timeout=0.2)
    except (OSError, serial.SerialException) as e:
        print("serial_reset: cannot open %s: %s" % (a.port, e), file=sys.stderr)
        return 2
    t0 = time.time()
    if a.pulse:
        s.rts = True
        time.sleep(0.1)
        s.rts = False
    buf = b""
    while time.time() - t0 < a.read_secs:
        try:
            chunk = s.read(512)
        except (OSError, serial.SerialException):
            time.sleep(0.2)
            continue
        if not chunk:
            continue
        buf += chunk
        while b"\n" in buf:
            line, buf = buf.split(b"\n", 1)
            print("T+%.1f %s" % (time.time() - t0, line.decode("utf-8", "replace").rstrip("\r")), flush=True)
    s.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
