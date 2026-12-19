#!/bin/bash
# pc.sh <subcommand> <args...> : run tools/capture/pico_capture.py on Windows Python. Paths after --out/--report/--edges-out are converted.
R=$(cd "$(dirname "$0")/../.." && pwd)
PY=${PICO_PY:?set PICO_PY to the Windows python.exe that has picosdk}
export PICO_SDK_DIR="${PICO_SDK_DIR:-C:\Program Files\Pico Technology\PicoScope 7 Automotive Stable}"
args=(); conv=0
for a in "$@"; do
  if [ $conv = 1 ]; then mkdir -p "$(dirname "$a")"; touch "$a"; args+=("$(wslpath -w "$a")"); conv=0; continue; fi
  case "$a" in --out|--report|--edges-out) conv=1;; esac
  args+=("$a")
done
cd $R && WSLENV=PICO_SDK_DIR/w:$WSLENV "$PY" "$(wslpath -w tools/capture/pico_capture.py)" "${args[@]}"
