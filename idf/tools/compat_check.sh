#!/usr/bin/env bash
# idf/tools/compat_check.sh [build_dir] - row D.8 of plan 21: the Arduino compatibility table is
# closed and reaches the shared files of sg_app only.
#
# Prints one line:
#   COMPAT names=<n> expected=<n> unknown=<n> includes=<n> outside_sg_app=<n> direct=<n>
#     names           tagged names ("// COMPAT:<file>") declared in arduino_compat/{Arduino,LittleFS}.h
#     expected        names of the plan 21 §6.4 table at this gate (TABLE below)
#     unknown         tagged names that are not in the table, plus table names not declared
#     includes        #include lines of the two headers (each must be in ALLOWED_INCLUDES)
#     outside_sg_app  compile_commands.json entries naming arduino_compat whose file is not an sg_app file
#     direct          #include of Arduino.h / LittleFS.h (either form) in idf/main, idf/components,
#                     platform/esp/sg_platform, boards/waveshare_p4_10in
# It also checks that compat.cpp repeats each compatibility class (and the GPIO constants) token for token (comments and
# blank space removed); a difference is printed on stderr.
# Exit 0 when names == expected, unknown 0, every include allowed, outside_sg_app 0, direct 0 and
# the classes match; otherwise 1.
set -u
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
BD="${1:-$REPO/idf/build/waveshare_p4_10in}"
COMPAT="$REPO/platform/esp/arduino_compat"
BODIES="$REPO/platform/esp/sg_platform/compat.cpp"

# The table of plan 21 §6.4: nine names, sixteen from gate B4 (a name is added only by a ruling that
# adds a table row).
TABLE=(micros millis delay Serial.write Serial.printf Serial.flush
       LittleFS.mountpoint LittleFS.totalBytes LittleFS.usedBytes
       pinMode INPUT digitalRead attachInterrupt CHANGE detachInterrupt digitalPinToInterrupt)
ALLOWED_INCLUDES=("<stddef.h>" "<stdint.h>" '"esp_attr.h"' '"esp_timer.h"'
                  '"freertos/FreeRTOS.h"' '"freertos/task.h"')

rc=0

# ---- tagged names ----
names_list="$(awk '
  /^class SgCompatSerial/   { obj = "Serial." }
  /^class SgCompatLittleFS/ { obj = "LittleFS." }
  /^};/                     { obj = "" }
  /\/\/ COMPAT:/ {
    line = $0; sub(/\/\/.*/, "", line)
    if (match(line, /[A-Za-z_][A-Za-z_0-9]*[ \t]*\(/)) {
      n = substr(line, RSTART, RLENGTH); sub(/[ \t]*\($/, "", n); print obj n
    } else if (match(line, /[A-Za-z_][A-Za-z_0-9]*[ \t]*[;=]/)) {
      n = substr(line, RSTART, RLENGTH); sub(/[ \t]*[;=]$/, "", n); print obj n
    } else { print "?UNPARSED" }
  }' "$COMPAT/Arduino.h" "$COMPAT/LittleFS.h")"
names=0; unknown=0
while IFS= read -r n; do
  [[ -z "$n" ]] && continue
  names=$((names + 1))
  hit=0; for t in "${TABLE[@]}"; do [[ "$t" == "$n" ]] && hit=1; done
  if (( !hit )); then unknown=$((unknown + 1)); echo "compat_check: unknown name $n" >&2; fi
done <<< "$names_list"
for t in "${TABLE[@]}"; do
  if ! grep -qxF "$t" <<< "$names_list"; then
    unknown=$((unknown + 1)); echo "compat_check: table name $t not declared" >&2
  fi
done
expected=${#TABLE[@]}

# ---- includes of the two headers ----
includes=0; bad_inc=0
while IFS= read -r inc; do
  includes=$((includes + 1))
  arg="$(sed -E 's/^[[:space:]]*#[[:space:]]*include[[:space:]]+//; s/[[:space:]]*(\/\/.*)?$//' <<< "$inc")"
  ok=0
  if [[ "$(basename "$(grep -lF "$inc" "$COMPAT/Arduino.h" "$COMPAT/LittleFS.h" | head -1)")" == "LittleFS.h" ]]; then
    [[ "$arg" == "<stddef.h>" ]] && ok=1
  else
    for a in "${ALLOWED_INCLUDES[@]}"; do [[ "$a" == "$arg" ]] && ok=1; done
  fi
  if (( !ok )); then bad_inc=$((bad_inc + 1)); echo "compat_check: include not allowed: $inc" >&2; fi
done < <(grep -hE '^[[:space:]]*#[[:space:]]*include' "$COMPAT/Arduino.h" "$COMPAT/LittleFS.h")
(( includes == 7 )) || { echo "compat_check: includes=$includes, the table has 7" >&2; rc=1; }

# ---- who gets the include directory ----
outside=0
if [[ -f "$BD/compile_commands.json" ]]; then
  outside="$(python3 - "$BD/compile_commands.json" "$REPO/idf/components/sg_app/CMakeLists.txt" "$REPO" <<'PY'
import json, re, sys
cc = json.load(open(sys.argv[1]))
cm = open(sys.argv[2]).read()
repo = sys.argv[3]
files = set(repo + "/" + m for m in re.findall(r'"\$\{SG_REPO\}/([^"]+\.cpp)"', cm))
n = 0
for e in cc:
    cmd = e.get("command") or " ".join(e.get("arguments", []))
    if "arduino_compat" in cmd and e["file"] not in files:
        n += 1
        print("compat_check: arduino_compat given to " + e["file"], file=sys.stderr)
print(n)
PY
)"
else
  echo "compat_check: no $BD/compile_commands.json (build first)" >&2
  outside="?"; rc=1
fi

# ---- direct includes in new code ----
direct="$(grep -rnE '#[[:space:]]*include[[:space:]]*[<"](Arduino|LittleFS)\.h[>"]' \
  "$REPO/idf/main" "$REPO/idf/components" "$REPO/platform/esp/sg_platform" "$REPO/boards/waveshare_p4_10in" \
  2>/dev/null | tee /dev/stderr | wc -l)"

# ---- class blocks: headers against compat.cpp ----
block() {   # block <file> <class>
  awk -v c="$2" '$0 ~ "// BEGIN " c {f=1; next} $0 ~ "// END " c {f=0} f' "$1" \
    | sed -E 's|//.*$||' | tr -s ' \t\n' ' ' | sed -E 's/^ //; s/ $//'
}
for pair in "Arduino.h:SgCompatSerial" "Arduino.h:SgCompatGpioConst" "LittleFS.h:SgCompatLittleFS"; do
  h="${pair%%:*}"; c="${pair##*:}"
  a="$(block "$COMPAT/$h" "$c")"; b="$(block "$BODIES" "$c")"
  if [[ -z "$a" || "$a" != "$b" ]]; then
    echo "compat_check: class $c differs between $h and compat.cpp" >&2; rc=1
  fi
done

echo "COMPAT names=$names expected=$expected unknown=$unknown includes=$includes outside_sg_app=$outside direct=$direct"
if (( names != expected || unknown != 0 || bad_inc != 0 )) || [[ "$outside" != "0" || "$direct" != "0" ]]; then
  rc=1
fi
exit $rc
