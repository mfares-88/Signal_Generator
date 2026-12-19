#!/bin/bash
# Print the ttyACM node whose USB vendor is Espressif (303a); nothing if absent.
for t in /sys/class/tty/ttyACM*; do
  [ -e "$t" ] || continue
  v=$(cat "$t/device/../idVendor" 2>/dev/null)
  [ "$v" = "303a" ] && { echo "/dev/$(basename $t)"; exit 0; }
done
exit 1
