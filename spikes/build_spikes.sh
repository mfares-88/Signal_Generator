#!/usr/bin/env bash
# spikes/build_spikes.sh [s3|p4] - build one or both cycle-19 ESP-IDF spikes (plan 19 rev 2 5.8).
#
# Writes one line per board to stdout and to spikes/.out/<board>.result:
#   SPIKE <board> PASS|FAIL app_bytes=<n> bootloader_bytes=<n> warnings=<n> idf=<describe>
#   SPIKE <board> NOT-RUN msg=<reason>
# The full build log is spikes/.out/<board>.build.log.
#
# Every build is from scratch (build/ and the generated sdkconfig are removed first), so the
# generated sdkconfig always reflects sdkconfig.defaults and the warning count covers every
# compiled file. `warnings` counts compiler warnings reported for files under spikes/ (the
# spike's own sources and its managed_components), not for files of the ESP-IDF tree.
# Exit: 0 every requested board PASS, 1 a FAIL, 2 NOT-RUN or usage error.
# This script builds only; it never flashes, erases or opens a serial port.
set -u
SP_DIR=$(cd "$(dirname "$0")" && pwd)
OUT_DIR="$SP_DIR/.out"
IDF_DEFAULT="$HOME/esp/esp-idf-v6.0.2"
mkdir -p "$OUT_DIR"

case "${1:-all}" in
  s3) boards="s3" ;;
  p4) boards="p4" ;;
  all) boards="s3 p4" ;;
  *) echo "usage: build_spikes.sh [s3|p4]" >&2; exit 2 ;;
esac

project_dir() { case "$1" in s3) echo "$SP_DIR/idf_s3_jc4827w543" ;; p4) echo "$SP_DIR/idf_p4_waveshare10" ;; esac; }

result() { # <board> <line>
  printf '%s\n' "$2" | tee "$OUT_DIR/$1.result"; }

idf_ready=1
if ! command -v idf.py >/dev/null 2>&1; then
  idf_root="${IDF_PATH:-$IDF_DEFAULT}"
  if [ -f "$idf_root/export.sh" ]; then
    # shellcheck disable=SC1091
    . "$idf_root/export.sh" >/dev/null 2>&1 || idf_ready=0
    command -v idf.py >/dev/null 2>&1 || idf_ready=0
  else
    idf_ready=0
  fi
fi

rc=0
for b in $boards; do
  dir=$(project_dir "$b")
  log="$OUT_DIR/$b.build.log"
  if [ "$idf_ready" != 1 ]; then
    result "$b" "SPIKE $b NOT-RUN msg=ESP-IDF-not-found(${IDF_PATH:-$IDF_DEFAULT})"; rc=2; continue
  fi
  if [ ! -f "$dir/CMakeLists.txt" ]; then
    result "$b" "SPIKE $b NOT-RUN msg=no-project($dir)"; rc=2; continue
  fi
  idf_desc=$(git -C "$IDF_PATH" describe --tags 2>/dev/null || echo unknown)
  rm -rf "$dir/build" "$dir/sdkconfig"
  if idf.py -C "$dir" build >"$log" 2>&1; then status=PASS; else status=FAIL; fi
  app=0; boot=0
  fa="$dir/build/flasher_args.json"
  if [ -f "$fa" ]; then
    app_rel=$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["app"]["file"])' "$fa" 2>/dev/null)
    boot_rel=$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["bootloader"]["file"])' "$fa" 2>/dev/null)
    [ -n "$app_rel" ] && [ -f "$dir/build/$app_rel" ] && app=$(stat -c %s "$dir/build/$app_rel")
    [ -n "$boot_rel" ] && [ -f "$dir/build/$boot_rel" ] && boot=$(stat -c %s "$dir/build/$boot_rel")
  fi
  [ "$status" = PASS ] && { [ "$app" -gt 0 ] && [ "$boot" -gt 0 ]; } || status=FAIL
  warn=$(grep -E "^$SP_DIR/[^:]+:[0-9]+(:[0-9]+)?: warning:" "$log" | sort -u | wc -l)
  result "$b" "SPIKE $b $status app_bytes=$app bootloader_bytes=$boot warnings=$warn idf=$idf_desc"
  [ "$status" = PASS ] || rc=1
done
exit $rc
