#!/bin/bash
# send.sh "<command line>" : forward one text line, print the board's reply.
D=${BENCH_DIR:-/tmp/signalgen-bench}; L=$D/serd.log
n=$(stat -c %s $L); echo "$1" > $D/serd.fifo; sleep ${2:-1.5}; tail -c +$((n+1)) $L | tr -d '\r'
