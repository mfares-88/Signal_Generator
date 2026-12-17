#!/usr/bin/env bash
# idf/tools/p4_port.sh - print the one serial port of the P4 board (plan 21 I17, §6.2, M13).
#
# The P4's console is the board's CH343 USB-UART bridge, USB 1a86:55d3 (F17). Ports are found from
# sysfs only; no port is opened. Exit 0 and the /dev path when exactly one tty matches; exit 2 and a
# message on stderr when none or several do. Never falls back to a fixed path or to
# tools/bench/port.sh (which returns the S3, USB 303a).
# SG_SYSFS_TTY overrides /sys/class/tty (self-test of M13 only).
set -u
VID="1a86"
PID="55d3"
root="${SG_SYSFS_TTY:-/sys/class/tty}"
found=()
for t in "$root"/tty*; do
  [[ -e "$t/device" ]] || continue
  d="$(readlink -f "$t/device")"
  # Walk up to the USB device directory that carries idVendor/idProduct.
  while [[ -n "$d" && "$d" != "/" ]]; do
    if [[ -f "$d/idVendor" && -f "$d/idProduct" ]]; then
      if [[ "$(cat "$d/idVendor")" == "$VID" && "$(cat "$d/idProduct")" == "$PID" ]]; then
        found+=("/dev/$(basename "$t")")
      fi
      break
    fi
    d="$(dirname "$d")"
  done
done
if (( ${#found[@]} != 1 )); then
  echo "p4_port: ${#found[@]} tty with USB $VID:$PID (need exactly 1): ${found[*]:-none}" >&2
  exit 2
fi
echo "${found[0]}"
