#!/bin/bash
# Cycle 15 bench script S0 (baseline firmware) and S1 (new firmware): plan §11 rows T1-Q1.
# Needs a running tools/bench/serd.py session (serd.py with the "!hex" raw form).
# Usage: bench_s01.sh <out.log>   — copies the raw serd.log section of this run to <out.log>.
set -u
D=${BENCH_DIR:-/tmp/signalgen-bench}; L=$D/serd.log
out=$1
start=$(stat -c %s "$L")
tx() { echo "$1" > "$D/serd.fifo"; sleep "${2:-0.8}"; }

tx "LIST" 1.5                                              # T1
tx "SELECT sixty_minus_two"; tx "SELECT nope"              # T2
tx "RPM 1500"; tx "R"                                      # T3
tx "RPM -5"; tx "R"; tx "RPM 99999999999"; tx "R"          # N1, N2
tx "RPM +7"; tx "R"; tx "RPM 12abc"; tx "R"                # N3, N4
tx "RPM 1500"; tx "RPM -99999999999"; tx "R"               # N6
tx "RPM 1500"; tx "RPM -4294967295"; tx "R"                # N7
tx "RPM 1500"; tx "RPM 4294967296"; tx "R"                 # N8
tx "RPM"; tx "RPM x"                                       # N5
tx "STOP"; tx "STAT"; tx "START"; tx "STAT"                # T4
tx "STALLTEST" 2.5; tx "STAT"; tx "START" 1.5              # T5
tx "ISRCOST" 2                                             # T6
tx "SWEEP 800 3000 1 2000"; tx "STAT"; tx "SWEEP 1 2"; tx "SWEEP 500 5000 0 1000"   # T7
tx "COMP on"                                               # T8
tx "COMPILE 1,C,S,1/2,2" 1.5; tx "SAVE user/_c15smoke" 1.5 # T9
tx "LOAD user/_c15smoke" 1.5; tx "LOAD user/_nope"
tx "DELETE user/_c15smoke"; tx "DELETE user/_c15smoke"
tx "CAPTURE START"; tx "CAPTURE STOP" 1.5; tx "CAPTURE"    # T10
tx "FOO 1"; tx "start"                                     # T11
tx "n"; tx "N"; tx "p"; tx "P" 1.5; tx "R"; tx "a"         # L1
tx "X"; tx "N"                                             # L2
tx "!hex 53 05"; tx "N"; tx "STAT"                         # L3
tx "!hex 72 01 F4 13 88 03 E8"; tx "STAT"                  # L4
tx "C"                                                     # L5
tx "!hex 63 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00"; tx "N"   # L6
tx "s" 1.5                                                 # L7
tx "STA"; tx "STAT"; tx "SELECT sixty_minus_two"           # Q1 (then restore with T2)

tail -c +$((start+1)) "$L" > "$out"
echo "wrote $out ($(wc -l < "$out") lines)"
