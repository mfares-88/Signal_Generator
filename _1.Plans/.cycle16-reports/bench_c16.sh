#!/bin/bash
# Cycle 16 bench rows S2, S3, S5, S7 (plan 16 §11.2). Needs a running serd session.
# Usage: bench_c16.sh <row> <out.log>
set -u
D=${BENCH_DIR:-/tmp/signalgen-bench}; L=$D/serd.log
here=$(cd "$(dirname "$0")/../.." && pwd)
row=$1; out=$2
tx() { echo "$1" > "$D/serd.fifo"; sleep "${2:-0.8}"; }
serd_pid() { ps -eo pid,args | awk '$2 ~ /python/ && /tools\/bench\/serd[.]py/ {print $1}'; }
reopen() {  # opening the port resets the board
  kill "$(serd_pid)"; sleep 1
  (nohup ~/.platformio/penv/bin/python -I "$here/tools/bench/serd.py" "$("$here/tools/bench/port.sh")" "$D/serd.fifo" "$L" > "$D/serd.out" 2>&1 &)
  sleep 9
}
start=$(stat -c %s "$L")
case $row in
  S2) tx '{"t":"rpm","v":1200,"id":1}'; tx R; tx '{"t":"rpm"}'; tx '{"t":"invert","v":1}'; tx STAT
      tx '{"t":"invert","v":0}'; tx STAT; tx '{"t":"selNamed","key":"nope"}'; tx '{"t":"comp"}'
      tx '{"t":"hello"}'; tx '{"t":"\start","id":2}'; tx STAT ;;
  S3) tx "SELECT audi_135_with_cam"; tx "RPM 2300"; tx "SWEEP 700 4000 0 1500000"; sleep 2.5; reopen; tx STAT ;;
  S5) tx "COMPILE 1,C,S,1/2,2" 1.5
      for i in $(seq 1 20); do tx "SELECT sixty_minus_two" 0.5; tx "SELECT scratch_dsl" 0.5; done; tx STAT ;;
  S7) tx "SELECT scratch_dsl"; sleep 2; reopen; tx STAT ;;
  RESTORE) tx "SELECT four_minus_one_with_cam"; tx "RPM 1000"; tx "SWEEP 600 6000 0 2000000"
      tx '{"t":"invert","v":1}'; tx START; sleep 2; reopen; tx STAT ;;
esac
tail -c +$((start+1)) "$L" | tr -d '\000' | sed -E 's/pass="[^"]*"/pass="<redacted>"/g' > "$out"
echo "wrote $out ($(wc -l < "$out") lines)"
