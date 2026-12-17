#!/usr/bin/env bash
# Loop A runner (plan 17 §5.10). Usage: sim/lvgl/run_sim.sh <artifact-dir>
# Builds the headless LVGL simulator with cmake + ninja, runs 480x272 and 1280x800, both gating
# (each against its own audit baseline; plan 21 6.6), writes <artifact-dir>/summary.txt and prints the SIM line as the last line.
# Exit 0 PASS, 1 FAIL, 3 NOT-RUN.
set -u
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
ART="${1:-$REPO/.pipeline/sim}"
mkdir -p "$ART" || exit 3
ART="$(cd "$ART" && pwd)"
LVGL="${SIM_LVGL_DIR:-$REPO/.pio/libdeps/esp32-s3-n4r8/lvgl}"   # read only

notrun() { echo "SIM NOT-RUN scenarios=0 failed=0 xfail=0 findings=0 waived=0 stale_waivers=0 pool_peak_pct=0 untouched=0 expanded=notrun expanded_findings=0 expanded_waived=0 expanded_pool_pct=0 touched_pio=0 msg=$1"; exit 3; }

for t in cmake ninja c++ cc pkg-config; do command -v "$t" >/dev/null 2>&1 || notrun "$t missing"; done
pkg-config --exists libpng || notrun "libpng missing (pkg-config libpng)"
[ -f "$LVGL/lvgl.h" ] || notrun "$LVGL/lvgl.h missing"
grep -q 'LVGL_VERSION_MAJOR 9\|define LVGL_VERSION_MAJOR *9' "$LVGL/lv_version.h" 2>/dev/null || \
  grep -q 'LVGL_VERSION_MAJOR[[:space:]]*9' "$LVGL/lv_version.h" || notrun "LVGL is not version 9 ($LVGL)"
VER="$(sed -n 's/^#define LVGL_VERSION_\(MAJOR\|MINOR\|PATCH\)[[:space:]]*\([0-9]*\).*/\2/p' "$LVGL/lv_version.h" | head -3 | paste -sd.)"
[ "$VER" = "9.2.2" ] || notrun "LVGL version $VER, expected 9.2.2"

date +%s >"$ART/start.stamp"; touch "$ART/start.stamp"
BUILD="$ART/build"
mkdir -p "$BUILD"
if ! cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DLVGL_DIR="$LVGL" -S "$HERE" -B "$BUILD" >"$ART/cmake.log" 2>&1; then
  tail -5 "$ART/cmake.log"; notrun "cmake configure failed (see $ART/cmake.log)"
fi
if ! ninja -C "$BUILD" >"$ART/build.log" 2>&1; then
  grep -E 'error|Error' "$ART/build.log" | head -5
  echo "SIM FAIL scenarios=0 failed=0 xfail=0 findings=0 waived=0 stale_waivers=0 pool_peak_pct=0 untouched=0 expanded=notrun expanded_findings=0 expanded_waived=0 expanded_pool_pct=0 touched_pio=0 msg=build failed (see $ART/build.log)"
  exit 1
fi
BIN="$BUILD/sim_lvgl"
"$BIN" --size 480x272 --diag 109 --out "$ART" --cfg "$HERE" | tee "$ART/run_480x272.log"
"$BIN" --size 1280x800 --diag 257 --out "$ART" --cfg "$HERE" | tee "$ART/run_1280x800.log"

val() { sed -n "s/^$2=//p" "$ART/$1/summary.txt" | head -1; }
TOUCHED="$(find "$LVGL" -newer "$ART/start.stamp" -type f 2>/dev/null | wc -l)"
G=480x272; S=1280x800
gstat="$(val $G status)"; sstat="$(val $S status)"
expanded=ok; [ "$sstat" = PASS ] || expanded=fail
status=PASS
{ [ "$gstat" = PASS ] && [ "$expanded" = ok ] && [ "$TOUCHED" = 0 ]; } || status=FAIL
msg="$(val $G msg)"; [ "$msg" = "-" ] && msg="$(val $S msg)"
[ "$TOUCHED" = 0 ] || msg="files under the LVGL directory changed during the run"
msg="$(printf '%s' "$msg" | tr '\n' ' ')"
{
  echo "status=$status"; echo "scenarios=$(val $G scenarios)"; echo "failed=$(val $G failed)"
  echo "xfail=$(val $G xfail)"; echo "findings=$(val $G findings)"; echo "waived=$(val $G waived)"
  echo "stale_waivers=$(val $G stale_waivers)"; echo "pool_peak_pct=$(val $G pool_peak_pct)"
  echo "untouched=$(val $G untouched)"; echo "expanded=$expanded"; echo "expanded_findings=$(val $S findings)"; echo "expanded_waived=$(val $S waived)"; echo "expanded_pool_pct=$(val $S pool_peak_pct)"
  echo "touched_pio=$TOUCHED"; echo "msg=$msg"
} >"$ART/summary.txt"
LINE="SIM $status scenarios=$(val $G scenarios) failed=$(val $G failed) xfail=$(val $G xfail) findings=$(val $G findings) waived=$(val $G waived) stale_waivers=$(val $G stale_waivers) pool_peak_pct=$(val $G pool_peak_pct) untouched=$(val $G untouched) expanded=$expanded expanded_findings=$(val $S findings) expanded_waived=$(val $S waived) expanded_pool_pct=$(val $S pool_peak_pct) touched_pio=$TOUCHED msg=${msg:--}"
echo "$LINE"
[ "$status" = PASS ] && exit 0 || exit 1
