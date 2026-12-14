#!/usr/bin/env bash
# tools/run_pipeline.sh - single entry point for the automated gates (plan 12, section 6.4).
#   Loop C (--logic)    native tests listed in test/native_tests.manifest
#   Loop D (--firmware) PlatformIO build and app-partition size check
#   Loop A (--sim)      not built yet (NOT-RUN)
#   Loop B (--studio)   not built yet (NOT-RUN)
# Exit codes: 0 every requested loop PASS; 1 a loop FAILED; 3 nothing failed but a loop is
# NOT-RUN; 2 usage error.
set -u
set -o pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)" || exit 2
cd -- "$ROOT" || exit 2

MANIFEST=test/native_tests.manifest
CA_FILE=/root/.ccr/ca-bundle.crt
TRUST_SCRIPT=tools/cloud/pio_trust_proxy.sh
OUT=${PIPELINE_OUT:-.pipeline}
CXX=${CXX:-g++}
PYTHON=${PYTHON:-python3}

# Board list. One entry today; Phase 2 appends the P4 env and its image path.
BOARD_ENVS=(esp32-s3-n4r8)
BOARD_IMAGES=(.pio/build/esp32-s3-n4r8/firmware.bin)

# Lines of a PlatformIO log that name the failure (first match wins).
D_RE='error:|Error|\*\*\* \[|CERTIFICATE_VERIFY_FAILED'

# Reads board_build.partitions for one env from the pio project config JSON. Prints the value.
PY_RESOLVE='
import json, sys
path, env = sys.argv[1], sys.argv[2]
with open(path, encoding="utf-8") as fh:
    data = json.load(fh)
for section, items in data:
    if section == "env:" + env:
        for key, value in items:
            if key == "board_build.partitions":
                print(value)
                sys.exit(0)
sys.exit(1)
'

# Sums the app partition size from a partition CSV. Prints "SIZE <bytes>" or "ERR <message>".
PY_SIZE='
import re, sys
rows = []
with open(sys.argv[1], encoding="utf-8") as fh:
    for raw in fh:
        line = raw.split("#", 1)[0].strip()
        if not line:
            continue
        cols = [c.strip() for c in line.split(",")]
        if len(cols) > 1 and cols[1] == "app":
            rows.append(cols)
if len(rows) != 1:
    print("ERR expected exactly one app partition")
    sys.exit(0)
cols = rows[0]
text = cols[4] if len(cols) > 4 else ""
m = re.fullmatch(r"(0[xX][0-9a-fA-F]+|[0-9]+)([KkMm]?)", text)
if not m:
    print("ERR cannot parse app partition size " + text)
    sys.exit(0)
num, suffix = m.group(1), m.group(2).upper()
value = int(num[2:], 16) if num[:2].lower() == "0x" else int(num, 10)
value *= {"": 1, "K": 1024, "M": 1024 * 1024}[suffix]
if value <= 0:
    print("ERR cannot parse app partition size " + text)
    sys.exit(0)
print("SIZE %d" % value)
'

usage() {
  echo "usage: tools/run_pipeline.sh --logic | --firmware | --sim | --studio | --all" >&2
}

want_c=0; want_d=0; want_a=0; want_b=0
if [ "$#" -eq 0 ]; then
  usage
  exit 2
fi
for arg in "$@"; do
  case $arg in
    --logic) want_c=1 ;;
    --firmware) want_d=1 ;;
    --sim) want_a=1 ;;
    --studio) want_b=1 ;;
    --all) want_c=1; want_d=1; want_a=1; want_b=1 ;;
    *) usage; exit 2 ;;
  esac
done

if [ -z "$OUT" ]; then
  echo "PIPELINE_OUT is empty" >&2
  exit 2
fi
if [ -n "${PIPELINE_SELFTEST_APP_LIMIT+x}" ]; then
  case ${PIPELINE_SELFTEST_APP_LIMIT} in
    ''|*[!0-9]*) echo "PIPELINE_SELFTEST_APP_LIMIT must be a decimal byte count" >&2; exit 2 ;;
  esac
fi

n_pass=0; n_fail=0; n_notrun=0
L_STATUS=""; L_EXIT="-"; L_KEYS=""; L_ARTIFACT="-"; L_MSG=""

# Replaces double quotes, flattens line breaks, cuts to 160 characters.
sanitize() {
  local m=$1
  m=${m//\"/\'}
  m=${m//$'\r'/ }
  m=${m//$'\n'/ }
  printf '%s' "${m:0:160}"
}

trim() {
  local s=$1
  s=${s#"${s%%[![:space:]]*}"}
  s=${s%"${s##*[![:space:]]}"}
  printf '%s' "$s"
}

last_nonempty() {
  local l last=""
  [ -f "$1" ] || { printf ''; return 0; }
  while IFS= read -r l || [ -n "$l" ]; do
    case $l in *[![:space:]]*) last=$l ;; esac
  done < "$1"
  printf '%s' "$last"
}

# first_line_fixed FILE NEEDLE: first line containing NEEDLE (literal).
first_line_fixed() {
  local l
  [ -f "$1" ] || return 0
  while IFS= read -r l || [ -n "$l" ]; do
    case $l in *"$2"*) printf '%s' "$l"; return 0 ;; esac
  done < "$1"
  return 0
}

# first_line_re FILE REGEX: first line matching the extended regex.
first_line_re() {
  local l
  [ -f "$1" ] || return 0
  while IFS= read -r l || [ -n "$l" ]; do
    if [[ $l =~ $2 ]]; then printf '%s' "$l"; return 0; fi
  done < "$1"
  return 0
}

pio_fail_msg() {
  local m
  m=$(first_line_re "$1" "$D_RE")
  [ -n "$m" ] || m=$(last_nonempty "$1")
  printf '%s' "$m"
}

emit_loop() {  # id name
  local msg
  if [ "$L_STATUS" = PASS ]; then msg=-; else msg="\"$L_MSG\""; fi
  printf 'LOOP %s %s %s exit=%s%s artifact=%s msg=%s\n' \
    "$1" "$2" "$L_STATUS" "$L_EXIT" "$L_KEYS" "$L_ARTIFACT" "$msg"
  case $L_STATUS in
    PASS) n_pass=$((n_pass+1)) ;;
    FAIL) n_fail=$((n_fail+1)) ;;
    NOT-RUN) n_notrun=$((n_notrun+1)) ;;
  esac
}

# ---------------------------------------------------------------- loop C
C_TOTAL=0; C_PASS=0

c_stop() {  # exit message: the loop fails before anything is compiled, or a check fails
  L_STATUS=FAIL; L_EXIT=$1; L_MSG=$(sanitize "$2"); L_KEYS=" tests=$C_PASS/$C_TOTAL"
}

run_loop_c() {
  local dir="$OUT/logic" lineno=0 raw line nm kd sr ar i s n
  local -a f tok fl aa e_name=() e_kind=() e_flags=() e_srcs=() e_args=()
  local -A seen=() listed=()
  local f2 m last fexit ok bres rres first_msg="" first_exit=""

  rm -rf -- "$dir"
  mkdir -p -- "$dir"
  L_ARTIFACT=$dir
  C_TOTAL=0; C_PASS=0
  L_KEYS=" tests=0/0"

  # 1. manifest present
  if [ ! -f "$MANIFEST" ]; then
    c_stop 1 "manifest not found: $MANIFEST"; return
  fi

  # 2. parse
  while IFS= read -r raw || [ -n "$raw" ]; do
    lineno=$((lineno+1))
    raw=${raw%$'\r'}
    line=${raw%%#*}
    line=$(trim "$line")
    [ -z "$line" ] && continue
    IFS='|' read -r -a f <<< "$line"
    if [ "${#f[@]}" -lt 3 ] || [ "${#f[@]}" -gt 4 ]; then
      c_stop 1 "manifest line $lineno: expected 3 or 4 fields"; return
    fi
    nm=$(trim "${f[0]}"); kd=$(trim "${f[1]}"); sr=$(trim "${f[2]}")
    ar=""
    if [ "${#f[@]}" -eq 4 ]; then ar=$(trim "${f[3]}"); fi
    if [ -z "$nm" ]; then
      c_stop 1 "manifest line $lineno: empty name"; return
    fi
    e_name+=("$nm")
    if [ "$kd" = python ]; then
      e_kind+=(python); e_flags+=("")
    else
      e_kind+=(cxx); e_flags+=("$kd")
    fi
    e_srcs+=("$sr"); e_args+=("$ar")
  done < "$MANIFEST"
  C_TOTAL=${#e_name[@]}
  L_KEYS=" tests=0/$C_TOTAL"

  # 2. no entries
  if [ "$C_TOTAL" -eq 0 ]; then
    c_stop 1 "manifest has no entries"; return
  fi

  # 3. duplicate names
  for nm in "${e_name[@]}"; do
    if [ -n "${seen[$nm]+x}" ]; then
      c_stop 1 "duplicate manifest entry: $nm"; return
    fi
    seen[$nm]=1
  done

  # 4. every test file in the tree is listed
  for i in "${!e_name[@]}"; do
    read -r -a tok <<< "${e_srcs[$i]}"
    for s in "${tok[@]}"; do listed[$s]=1; done
  done
  for f2 in test/test_*.cpp tools/capture/test_*.py; do
    [ -f "$f2" ] || continue
    if [ -z "${listed[$f2]+x}" ]; then
      c_stop 1 "$f2 is not listed in $MANIFEST"; return
    fi
  done

  # 5. every named source or script exists
  for i in "${!e_name[@]}"; do
    read -r -a tok <<< "${e_srcs[$i]}"
    for s in "${tok[@]}"; do
      if [ ! -f "$s" ]; then
        c_stop 1 "${e_name[$i]}: missing file $s"; return
      fi
    done
  done

  # 6. tools
  if ! command -v "$CXX" >/dev/null 2>&1; then
    L_STATUS=NOT-RUN; L_EXIT=-; L_MSG="no C++ compiler (set CXX)"; return
  fi
  for i in "${!e_name[@]}"; do
    if [ "${e_kind[$i]}" = python ] && ! command -v "$PYTHON" >/dev/null 2>&1; then
      L_STATUS=NOT-RUN; L_EXIT=-; L_MSG="no python3 (set PYTHON)"; return
    fi
  done

  # 7. build and run every entry; all are attempted
  : > "$dir/summary.txt"
  for i in "${!e_name[@]}"; do
    nm=${e_name[$i]}
    read -r -a tok <<< "${e_srcs[$i]}"
    read -r -a aa <<< "${e_args[$i]}"
    bres="-"; rres="-"
    if [ "${e_kind[$i]}" = python ]; then
      "$PYTHON" -I -S "${tok[0]}" "${aa[@]}" > "$dir/$nm.run.log" 2>&1
      rres=$?
    else
      read -r -a fl <<< "${e_flags[$i]}"
      "$CXX" -std=c++17 -Wall -Wextra "${fl[@]}" "${tok[@]}" -o "$dir/$nm" > "$dir/$nm.build.log" 2>&1
      bres=$?
      if [ "$bres" -eq 0 ]; then
        "$dir/$nm" "${aa[@]}" > "$dir/$nm.run.log" 2>&1
        rres=$?
      fi
    fi

    ok=0
    if [ "$bres" != "-" ] && [ "$bres" -ne 0 ]; then
      m=$(first_line_fixed "$dir/$nm.build.log" error)
      [ -n "$m" ] || m=$(last_nonempty "$dir/$nm.build.log")
      fexit=$bres
      msg="$nm: $m"
      last=$(last_nonempty "$dir/$nm.build.log")
    elif [ "$rres" != "-" ] && [ "$rres" -ne 0 ]; then
      m=$(first_line_fixed "$dir/$nm.run.log" FAIL)
      [ -n "$m" ] || m=$(last_nonempty "$dir/$nm.run.log")
      fexit=$rres
      msg="$nm: $m"
      last=$(last_nonempty "$dir/$nm.run.log")
    else
      ok=1
      last=$(last_nonempty "$dir/$nm.run.log")
    fi
    printf '%s %s build=%s run=%s last=%s\n' "$nm" "${e_kind[$i]}" "$bres" "$rres" "$last" >> "$dir/summary.txt"

    if [ "$ok" -eq 1 ]; then
      C_PASS=$((C_PASS+1))
    elif [ -z "$first_msg" ]; then
      first_msg=$msg; first_exit=$fexit
    fi
  done

  L_KEYS=" tests=$C_PASS/$C_TOTAL"
  if [ -n "$first_msg" ]; then
    L_STATUS=FAIL; L_EXIT=$first_exit; L_MSG=$(sanitize "$first_msg")
  else
    L_STATUS=PASS; L_EXIT=0; L_MSG=""
  fi
}

# ---------------------------------------------------------------- loop D
# Results of the last board_build call.
B_STATUS=""; B_EXIT=1; B_IMG="-"; B_LIM="-"; B_RAM="-"; B_FLASH="-"; B_MSG=""

board_build() {  # env image dir
  local env=$1 img=$2 dir=$3 rc csv_val msg marker final ram_line flash_line
  local ram="" flash="" sz csv_size limit img_bytes warnings headroom pct10 attempts=1
  local re_used='used ([0-9]+) bytes'
  local res_msg="cannot resolve board_build.partitions for $env"

  B_STATUS=FAIL; B_EXIT=1; B_IMG="-"; B_LIM="-"; B_RAM="-"; B_FLASH="-"; B_MSG=""

  # 2. partition file named by PlatformIO
  pio project config --json-output > "$dir/config.json" 2> "$dir/config.err"
  rc=$?
  if [ "$rc" -ne 0 ]; then
    B_EXIT=$rc; B_MSG=$res_msg; return
  fi
  csv_val=$("$PYTHON" -I -S -c "$PY_RESOLVE" "$dir/config.json" "$env" 2> "$dir/resolve.err")
  rc=$?
  if [ "$rc" -ne 0 ] || [ -z "$csv_val" ] || [ ! -f "$csv_val" ]; then
    B_EXIT=1; B_MSG=$res_msg; return
  fi

  # 3. trust the cloud proxy CA for PlatformIO's certificate bundle
  if [ -f "$CA_FILE" ]; then
    "$TRUST_SCRIPT" > "$dir/trust.log" 2>&1
  fi

  # 4. optional clean, start marker, delete the old image
  if [ "${PIPELINE_CLEAN:-0}" = 1 ]; then
    pio run -e "$env" -t clean > "$dir/$env.clean.log" 2>&1
    rc=$?
    if [ "$rc" -ne 0 ]; then
      B_EXIT=$rc; B_MSG=$(sanitize "$(pio_fail_msg "$dir/$env.clean.log")"); return
    fi
  fi
  marker="$dir/$env.start"
  : > "$marker"
  sleep 1
  rm -f -- "$img"

  # 5. build, one retry only for a certificate failure
  final="$dir/$env.build.log"
  pio run -e "$env" > "$final" 2>&1
  rc=$?
  if [ "$rc" -ne 0 ] && grep -q -F CERTIFICATE_VERIFY_FAILED "$final" && [ -f "$CA_FILE" ]; then
    "$TRUST_SCRIPT" > "$dir/trust.retry.log" 2>&1
    rm -f -- "$img"
    final="$dir/$env.build.retry.log"
    pio run -e "$env" > "$final" 2>&1
    rc=$?
    attempts=2
  fi

  # 6. final status
  if [ "$rc" -ne 0 ]; then
    B_EXIT=$rc; B_MSG=$(sanitize "$(pio_fail_msg "$final")"); return
  fi

  # 7. image must exist and be newer than the start marker
  if ! { [ -f "$img" ] && [ "$img" -nt "$marker" ]; }; then
    B_EXIT=1; B_MSG="image missing or not produced by this build"; return
  fi

  # 8. RAM and flash figures from the final log (reported, not gated)
  ram_line=$(first_line_re "$final" '(^|[[:space:]])RAM:')
  flash_line=$(first_line_re "$final" '(^|[[:space:]])Flash:')
  if [[ $ram_line =~ $re_used ]]; then ram=${BASH_REMATCH[1]}; fi
  if [[ $flash_line =~ $re_used ]]; then flash=${BASH_REMATCH[1]}; fi
  if [ -z "$ram" ] || [ -z "$flash" ]; then
    B_EXIT=1; B_MSG="size lines not found in build log"; return
  fi
  B_RAM=$ram; B_FLASH=$flash

  # 9. app partition size from the partition CSV, optionally tightened by the self-test variable
  sz=$("$PYTHON" -I -S -c "$PY_SIZE" "$csv_val" 2> "$dir/partition_parse.err")
  if [[ $sz =~ ^SIZE\ ([0-9]+)$ ]]; then
    csv_size=${BASH_REMATCH[1]}
  else
    case $sz in
      ERR\ *) msg=${sz#ERR } ;;
      *) msg="cannot read partition file $csv_val" ;;
    esac
    B_EXIT=1; B_MSG=$(sanitize "$msg"); return
  fi
  limit=$csv_size
  if [ -n "${PIPELINE_SELFTEST_APP_LIMIT+x}" ] && [ "$PIPELINE_SELFTEST_APP_LIMIT" -lt "$limit" ]; then
    limit=$PIPELINE_SELFTEST_APP_LIMIT
  fi
  img_bytes=$(wc -c < "$img")
  img_bytes=${img_bytes//[[:space:]]/}
  B_IMG=$img_bytes; B_LIM=$limit

  # 10. size summary
  warnings=$(grep -c -F 'warning:' "$final")
  warnings=${warnings:-0}
  headroom=$((limit - img_bytes))
  pct10=$((img_bytes * 1000 / limit))
  {
    printf 'ram_used=%s\n' "$ram"
    printf 'flash_used=%s\n' "$flash"
    printf 'image_bytes=%s\n' "$img_bytes"
    printf 'app_partition_bytes=%s\n' "$limit"
    printf 'partition_file=%s\n' "$csv_val"
    printf 'headroom_bytes=%s\n' "$headroom"
    printf 'percent_of_partition=%s.%s\n' "$((pct10 / 10))" "$((pct10 % 10))"
    printf 'warnings=%s\n' "$warnings"
    printf 'attempts=%s\n' "$attempts"
  } > "$dir/$env.size.txt"

  if [ "$img_bytes" -gt "$limit" ]; then
    B_EXIT=1; B_MSG="image $img_bytes B exceeds app partition $limit B"; return
  fi
  B_STATUS=PASS; B_EXIT=0; B_MSG=""
}

run_loop_d() {
  local dir="$OUT/firmware" i j_env="" j_img="" j_lim="" j_ram="" j_flash=""
  local first_msg="" first_exit=""
  local -a b_env=() b_img=() b_lim=() b_ram=() b_flash=()

  rm -rf -- "$dir"
  mkdir -p -- "$dir"
  L_ARTIFACT=$dir
  L_KEYS=""

  if ! command -v pio >/dev/null 2>&1; then
    L_STATUS=NOT-RUN; L_EXIT=-; L_MSG="pio not installed (pip install -r requirements.txt)"; return
  fi

  # 2. project config, once for the loop
  pio project config --json-output > "$dir/config.json" 2> "$dir/config.err"
  if [ "$?" -ne 0 ]; then
    L_STATUS=FAIL; L_EXIT=1; L_MSG=$(sanitize "cannot resolve board_build.partitions for ${BOARD_ENVS[0]}")
    return
  fi

  for i in "${!BOARD_ENVS[@]}"; do
    board_build "${BOARD_ENVS[$i]}" "${BOARD_IMAGES[$i]}" "$dir"
    b_env+=("${BOARD_ENVS[$i]}"); b_img+=("$B_IMG"); b_lim+=("$B_LIM")
    b_ram+=("$B_RAM"); b_flash+=("$B_FLASH")
    if [ "$B_STATUS" != PASS ] && [ -z "$first_msg" ]; then
      first_msg=$B_MSG; first_exit=$B_EXIT
    fi
  done

  for i in "${!b_env[@]}"; do
    j_env+="${j_env:+,}${b_env[$i]}"
    j_img+="${j_img:+,}${b_img[$i]}"
    j_lim+="${j_lim:+,}${b_lim[$i]}"
    j_ram+="${j_ram:+,}${b_ram[$i]}"
    j_flash+="${j_flash:+,}${b_flash[$i]}"
  done
  L_KEYS=" board=$j_env image=$j_img limit=$j_lim ram=$j_ram flash=$j_flash"
  if [ -n "$first_msg" ]; then
    L_STATUS=FAIL; L_EXIT=$first_exit; L_MSG=$(sanitize "$first_msg")
  else
    L_STATUS=PASS; L_EXIT=0; L_MSG=""
  fi
}

# ---------------------------------------------------------------- main
if [ "$want_c" -eq 1 ]; then
  run_loop_c; emit_loop C logic
fi
if [ "$want_d" -eq 1 ]; then
  run_loop_d; emit_loop D firmware
fi
if [ "$want_a" -eq 1 ]; then
  L_STATUS=NOT-RUN; L_EXIT=-; L_KEYS=""; L_ARTIFACT=-; L_MSG="loop not built (Phase 2)"
  emit_loop A sim
fi
if [ "$want_b" -eq 1 ]; then
  L_STATUS=NOT-RUN; L_EXIT=-; L_KEYS=""; L_ARTIFACT=-; L_MSG="loop not built (Phases 5-6)"
  emit_loop B studio
fi

if [ "$n_fail" -gt 0 ]; then
  overall=FAIL; final_rc=1
elif [ "$n_notrun" -gt 0 ]; then
  overall=NOT-PASS; final_rc=3
else
  overall=PASS; final_rc=0
fi
printf 'PIPELINE %s pass=%s fail=%s not-run=%s\n' "$overall" "$n_pass" "$n_fail" "$n_notrun"
exit "$final_rc"
