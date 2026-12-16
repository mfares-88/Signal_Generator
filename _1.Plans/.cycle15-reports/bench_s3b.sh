#!/bin/bash
# Cycle 15 bench row S3b (plan §11): `s` inside the 750 ms RPM debounce window must save the
# current value. RPM 2000, wait 2.5 s; RPM 2100 then `s` at once; reopen the port at once
# (reset) and print the boot "[NVS] loaded:" line. Expect rpm=2100.
set -u
D=${BENCH_DIR:-/tmp/signalgen-bench}; L=$D/serd.log
here=$(cd "$(dirname "$0")/../.." && pwd)
serd_pid() { ps -eo pid,args | awk '$2 ~ /python/ && /tools\/bench\/serd[.]py/ {print $1}'; }
start_serd() {
  local p; p=$("$here/tools/bench/port.sh")
  (nohup ~/.platformio/penv/bin/python -I "$here/tools/bench/serd.py" "$p" "$D/serd.fifo" "$L" > "$D/serd.out" 2>&1 &)
  sleep 4
}
[ -n "$(serd_pid)" ] || start_serd
echo "SWEEP 600 6000 0 2000000" > "$D/serd.fifo"; sleep 1
echo "RPM 2000" > "$D/serd.fifo"; sleep 2.5
port=$("$here/tools/bench/port.sh"); pid=$(serd_pid)
t0=$(date +%s.%N)
echo "RPM 2100" > "$D/serd.fifo"; sleep 0.05
[ "${NO_S:-0}" = 1 ] || echo "s" > "$D/serd.fifo"; sleep 0.1   # NO_S=1: control run without s (expect rpm=2000)
kill "$pid"
n=$(stat -c %s "$L")
# Reopen at once (the open resets the board); must land inside the 750 ms debounce window.
(nohup ~/.platformio/penv/bin/python -I "$here/tools/bench/serd.py" "$port" "$D/serd.fifo" "$L" > "$D/serd.out" 2>&1 &)
for i in $(seq 1 40); do grep -aq 'rst:' <(tail -c +$((n+1)) "$L") && break; sleep 0.05; done
t1=$(date +%s.%N); echo "RPM 2100 -> reset seen after $(echo "$t1 - $t0" | bc) s (must be < 0.75)"
sleep 4
tail -c +$((n+1)) "$L" | tr -d '\r' | grep -a 'NVS\] loaded'
