#!/usr/bin/env bash
# tools/run_pipeline.sh - single entry point for the automated gates (plan 12, section 6.4).
#   Loop C (--logic)    native tests listed in test/native_tests.manifest
#   Loop D (--firmware) PlatformIO build (S3) + ESP-IDF build (P4, idf/build_board.sh);
#                       app size from the BUILT partition table; PARTIAL when SG_IDF_DIR has no export.sh
#   Loop A (--sim)      sim/lvgl/run_sim.sh (plan 17 §5.10); exit 0 PASS, 1 FAIL, 3 NOT-RUN
#   Loop B (--studio)   editor + device link (sim/device); PARTIAL only while the link scope is not built
# Exit codes: 0 every requested loop PASS; 1 a loop FAILED; 3 nothing failed but a loop is
# NOT-RUN; 2 usage error. Each loop runs in a subshell; an unexpected exit becomes a FAIL line.
# Exit code 4: nothing failed, nothing is NOT-RUN, but a loop is PARTIAL (part of its contract is not built).
set -u
set -o pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)" || exit 2
cd -- "$ROOT" || exit 2

MANIFEST=test/native_tests.manifest
CA_FILE=/root/.ccr/ca-bundle.crt
TRUST_SCRIPT=tools/cloud/pio_trust_proxy.sh
OUT=${PIPELINE_OUT:-.pipeline}
CXX=${CXX:-g++}
PY=python3

# PlatformIO board list (S3). Image path is relative to the repository root.
BOARD_ENVS=(esp32-s3-n4r8)
BOARD_IMAGES=(.pio/build/esp32-s3-n4r8/firmware.bin)

# ESP-IDF board list (plan 21 section 6.6). Each is built by idf/build_board.sh; the image it leaves
# is idf/build/<board>/siggen.bin. The ESP-IDF directory is SG_IDF_DIR when set (an empty value counts
# as set), else $HOME/esp/esp-idf-v6.0.2. A missing ${SG_IDF_DIR}/export.sh makes loop D PARTIAL
# (D16/N5) and the builder is not run; a failing export.sh is FAIL (builder exit 1).
IDF_BOARDS=(waveshare_p4_10in)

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

# Reads the BUILT ESP partition table (32-byte entries, magic AA 50, type 00 = app, size LE u32
# at offset 8). Stops at the first entry without the magic (0xFF fill or the 0xEB MD5 entry).
# Prefers app0 (subtype 0x10); otherwise the largest app entry. Prints "SIZE <bytes>" or "ERR <message>".
PY_BUILT='
import sys
with open(sys.argv[1], "rb") as fh:
    data = fh.read()
apps = []
for off in range(0, len(data) - 31, 32):
    ent = data[off:off + 32]
    if ent[0] != 0xAA or ent[1] != 0x50:
        break
    if ent[2] == 0x00:
        apps.append((ent[3], int.from_bytes(ent[8:12], "little")))
if not apps:
    print("ERR no app partition in built table")
    sys.exit(0)
app0 = [a for a in apps if a[0] == 0x10]
size = app0[0][1] if app0 else max(a[1] for a in apps)
if size <= 0:
    print("ERR built app partition has size 0")
    sys.exit(0)
print("SIZE %d" % size)
'

# Interpreter check for loop C. Prints a fixed token only on Python 3.8 or newer.
PY_CHECK='
import sys
if sys.version_info[:2] >= (3, 8):
    print("PY38_OK")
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
  if ! [[ ${PIPELINE_SELFTEST_APP_LIMIT} =~ ^[1-9][0-9]*$ ]] || [ "${#PIPELINE_SELFTEST_APP_LIMIT}" -gt 15 ]; then
    echo "PIPELINE_SELFTEST_APP_LIMIT must be a decimal byte count without leading zeros" >&2
    exit 2
  fi
fi

n_req=0; n_lines=0; n_pass=0; n_fail=0; n_notrun=0
n_partial=0
L_STATUS=FAIL; L_EXIT=1; L_KEYS=""; L_ARTIFACT="-"; L_MSG=""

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

# Prints one LOOP line from the current L_* values (no trailing newline when captured).
emit_line() {  # id name
  local msg
  if [ "$L_STATUS" = PASS ]; then msg=-; else msg="\"$(sanitize "$L_MSG")\""; fi
  printf 'LOOP %s %s %s exit=%s%s artifact=%s msg=%s\n' \
    "$1" "$2" "$L_STATUS" "$L_EXIT" "$L_KEYS" "$L_ARTIFACT" "$msg"
}

# Prints a LOOP line produced by the parent and tallies its status.
report() {  # line
  local st
  printf '%s\n' "$1"
  n_lines=$((10#$n_lines + 1))
  read -r _ _ _ st _ <<< "$1"
  case $st in
    PASS) n_pass=$((10#$n_pass + 1)) ;;
    FAIL) n_fail=$((10#$n_fail + 1)) ;;
    NOT-RUN) n_notrun=$((10#$n_notrun + 1)) ;;
    PARTIAL) n_partial=$((10#$n_partial + 1)) ;;
  esac
}

# Runs one loop in a subshell. The parent prints exactly one LOOP line for it: the loop's own line
# when it printed exactly one well-formed line and exited 0; otherwise a FAIL line.
run_loop() {  # id name function artifact-dir
  local id=$1 name=$2 fn=$3 dir=$4 out rc=0 count line w1 w2 st
  out="$OUT/.loop-$id.out"
  L_STATUS=FAIL; L_EXIT=1; L_KEYS=""; L_ARTIFACT=$dir; L_MSG=""
  if ! mkdir -p -- "$OUT" 2>/dev/null; then
    L_MSG="cannot create artifact directory $OUT"
    report "$(emit_line "$id" "$name")"; return 0
  fi
  ( "$fn"; emit_line "$id" "$name" ) > "$out" 2> "$out.err" || rc=$?
  if [ "$rc" -ne 0 ]; then
    L_MSG="loop $name aborted unexpectedly (rc=$rc): $(last_nonempty "$out.err")"
    report "$(emit_line "$id" "$name")"; return 0
  fi
  count=$(grep -c '^LOOP ' "$out")
  if [ "$count" -ne 1 ]; then
    L_MSG="loop $name printed $count LOOP lines (expected 1)"
    report "$(emit_line "$id" "$name")"; return 0
  fi
  line=$(grep '^LOOP ' "$out")
  read -r w1 w2 _ st _ <<< "$line"
  if [ "$w1" != LOOP ] || [ "$w2" != "$id" ]; then
    L_MSG="loop $name printed a malformed LOOP line"
    report "$(emit_line "$id" "$name")"; return 0
  fi
  case $st in
    PARTIAL) report "$line" ;;
    PASS|FAIL|NOT-RUN) report "$line" ;;
    *) L_MSG="loop $name printed an unknown status"; report "$(emit_line "$id" "$name")" ;;
  esac
}

# Hash of the tracked-file state (status plus diffs). Empty marker outside a git work tree.
hash_stream() {
  if command -v sha256sum >/dev/null 2>&1; then sha256sum | cut -d' ' -f1; else cksum; fi
}
tracked_snapshot() {
  if ! git rev-parse --is-inside-work-tree >/dev/null 2>&1; then printf 'no-git'; return 0; fi
  {
    git status --porcelain --untracked-files=no
    git diff --no-ext-diff --binary
    git diff --cached --no-ext-diff --binary
  } 2>/dev/null | hash_stream
}

# ---------------------------------------------------------------- loop C
C_TOTAL=0; C_PASS=0

c_stop() {  # exit message: the loop fails before anything is compiled, or a check fails
  L_STATUS=FAIL; L_EXIT=$1; L_MSG=$(sanitize "$2"); L_KEYS=" tests=$C_PASS/$C_TOTAL"
}

run_loop_c() {
  local dir="$OUT/logic" lineno=0 raw line nm kd sr ar i s n rest py_needed=0 py_out py_rc
  local -a f tok fl aa e_name=() e_kind=() e_flags=() e_srcs=() e_args=() pt
  local -A seen=() listed=()
  local f2 m last fexit ok bres rres first_msg="" first_exit=1 msg snap_before snap_after

  rm -rf -- "$dir"
  mkdir -p -- "$dir"
  L_ARTIFACT=$dir; L_STATUS=FAIL; L_EXIT=1; L_MSG=""
  C_TOTAL=0; C_PASS=0
  L_KEYS=" tests=0/0"

  # 1. manifest present
  if [ ! -f "$MANIFEST" ]; then
    c_stop 1 "manifest not found: $MANIFEST"; return 0
  fi

  # 2. parse. Fields are split on every '|', so empty and extra fields are counted exactly.
  while IFS= read -r raw || [ -n "$raw" ]; do
    lineno=$((10#$lineno + 1))
    raw=${raw%$'\r'}
    line=${raw%%#*}
    line=$(trim "$line")
    [ -z "$line" ] && continue
    f=(); rest=$line
    while :; do
      case $rest in
        *'|'*) f+=("${rest%%|*}"); rest=${rest#*|} ;;
        *) f+=("$rest"); break ;;
      esac
    done
    if [ "${#f[@]}" -lt 3 ] || [ "${#f[@]}" -gt 4 ]; then
      c_stop 1 "manifest line $lineno: expected 3 or 4 fields"; return 0
    fi
    nm=$(trim "${f[0]}"); kd=$(trim "${f[1]}"); sr=$(trim "${f[2]}")
    ar=""
    if [ "${#f[@]}" -eq 4 ]; then ar=$(trim "${f[3]}"); fi
    if [ -z "$nm" ]; then
      c_stop 1 "manifest line $lineno: empty name"; return 0
    fi
    read -r -a pt <<< "$sr"
    if [ "$kd" = python ]; then
      if [ "${#pt[@]}" -ne 1 ] || [[ ${pt[0]} != *.py ]]; then
        c_stop 1 "$nm: python entry must list exactly one script"; return 0
      fi
      py_needed=1
      e_kind+=(python); e_flags+=("")
    else
      if [ "${#pt[@]}" -eq 0 ]; then
        c_stop 1 "$nm: no source files listed"; return 0
      fi
      e_kind+=(cxx); e_flags+=("$kd")
    fi
    read -r -a aa <<< "$ar"
    for s in "${aa[@]}"; do
      case $s in
        --write*) c_stop 1 "$nm: --write is not allowed in run arguments"; return 0 ;;
      esac
    done
    e_name+=("$nm"); e_srcs+=("$sr"); e_args+=("$ar")
  done < "$MANIFEST"
  C_TOTAL=${#e_name[@]}
  L_KEYS=" tests=0/$C_TOTAL"

  # 2. no entries
  if [ "$C_TOTAL" -eq 0 ]; then
    c_stop 1 "manifest has no entries"; return 0
  fi

  # 3. duplicate names
  for nm in "${e_name[@]}"; do
    if [ -n "${seen[$nm]+x}" ]; then
      c_stop 1 "duplicate manifest entry: $nm"; return 0
    fi
    seen[$nm]=1
  done

  # 4. every test file in the tree is listed
  for i in "${!e_name[@]}"; do
    read -r -a tok <<< "${e_srcs[$i]}"
    for s in "${tok[@]}"; do listed[$s]=1; done
  done
  for f2 in test/test_*.cpp tools/capture/test_*.py test/*.py $(find contracts -name '*.py' 2>/dev/null | sort); do
    [ -f "$f2" ] || continue
    if [ -z "${listed[$f2]+x}" ]; then
      c_stop 1 "$f2 is not listed in $MANIFEST"; return 0
    fi
  done

  # 5. every named source or script exists
  for i in "${!e_name[@]}"; do
    read -r -a tok <<< "${e_srcs[$i]}"
    for s in "${tok[@]}"; do
      if [ ! -f "$s" ]; then
        c_stop 1 "${e_name[$i]}: missing file $s"; return 0
      fi
    done
  done

  # 6. tools
  if ! command -v "$CXX" >/dev/null 2>&1; then
    L_STATUS=NOT-RUN; L_EXIT=-; L_MSG="no C++ compiler (set CXX)"; return 0
  fi
  if [ "$py_needed" = 1 ]; then
    if ! command -v "$PY" >/dev/null 2>&1; then
      L_STATUS=NOT-RUN; L_EXIT=-; L_MSG="no python3 on PATH (Python 3.8 or newer)"; return 0
    fi
    py_out=$("$PY" -I -S -c "$PY_CHECK" 2>/dev/null); py_rc=$?
    if [ "$py_rc" -ne 0 ] || [ "$py_out" != PY38_OK ]; then
      L_STATUS=NOT-RUN; L_EXIT=-; L_MSG="python3 is older than 3.8 or does not run"; return 0
    fi
  fi

  # 7. build and run every entry; all are attempted
  snap_before=$(tracked_snapshot)
  : > "$dir/summary.txt"
  for i in "${!e_name[@]}"; do
    nm=${e_name[$i]}
    read -r -a tok <<< "${e_srcs[$i]}"
    read -r -a aa <<< "${e_args[$i]}"
    bres="-"; rres="-"
    if [ "${e_kind[$i]}" = python ]; then
      "$PY" -I -S "${tok[0]}" "${aa[@]}" > "$dir/$nm.run.log" 2>&1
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
      C_PASS=$((10#$C_PASS + 1))
    elif [ -z "$first_msg" ]; then
      first_msg=$msg; first_exit=$fexit
    fi
  done

  # 8. tracked files must not be changed by the tests (no test may rewrite a golden fixture)
  snap_after=$(tracked_snapshot)
  if [ "$snap_before" != "$snap_after" ]; then
    git status --porcelain --untracked-files=no > "$dir/tracked-changed.txt" 2>/dev/null
    c_stop 1 "loop C modified tracked files"; return 0
  fi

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
  local env=$1 img=$2 dir=$3 rc csv_val msg marker final ram_line flash_line built_tbl
  local ram="" flash="" sz csv_size bsz built_sz limit img_bytes warnings headroom pct10 attempts=1
  local re_used='used ([0-9]+) bytes'
  local res_msg="cannot resolve board_build.partitions for $env"

  B_STATUS=FAIL; B_EXIT=1; B_IMG="-"; B_LIM="-"; B_RAM="-"; B_FLASH="-"; B_MSG=""
  built_tbl="$(dirname -- "$img")/partitions.bin"

  # 2. partition file named by PlatformIO (used only for the cross-check)
  pio project config --json-output > "$dir/config.json" 2> "$dir/config.err"
  rc=$?
  if [ "$rc" -ne 0 ]; then
    B_EXIT=$rc; B_MSG=$res_msg; return 0
  fi
  csv_val=$("$PY" -I -S -c "$PY_RESOLVE" "$dir/config.json" "$env" 2> "$dir/resolve.err")
  rc=$?
  if [ "$rc" -ne 0 ] || [ -z "$csv_val" ] || [ ! -f "$csv_val" ]; then
    B_EXIT=1; B_MSG=$res_msg; return 0
  fi

  # 3. trust the cloud proxy CA for PlatformIO's certificate bundle
  if [ -f "$CA_FILE" ]; then
    "$TRUST_SCRIPT" > "$dir/trust.log" 2>&1
  fi

  # 4. optional clean, start marker, delete the old image and the old built partition table
  if [ "${PIPELINE_CLEAN:-0}" = 1 ]; then
    pio run -e "$env" -t clean > "$dir/$env.clean.log" 2>&1
    rc=$?
    if [ "$rc" -ne 0 ]; then
      B_EXIT=$rc; B_MSG=$(sanitize "$(pio_fail_msg "$dir/$env.clean.log")"); return 0
    fi
  fi
  marker="$dir/$env.start"
  : > "$marker"
  sleep 1
  rm -f -- "$img" "$built_tbl"

  # 5. build, one retry only for a certificate failure
  final="$dir/$env.build.log"
  pio run -e "$env" > "$final" 2>&1
  rc=$?
  if [ "$rc" -ne 0 ] && grep -q -F CERTIFICATE_VERIFY_FAILED "$final" && [ -f "$CA_FILE" ]; then
    "$TRUST_SCRIPT" > "$dir/trust.retry.log" 2>&1
    rm -f -- "$img" "$built_tbl"
    final="$dir/$env.build.retry.log"
    pio run -e "$env" > "$final" 2>&1
    rc=$?
    attempts=2
  fi

  # 6. final status
  if [ "$rc" -ne 0 ]; then
    B_EXIT=$rc; B_MSG=$(sanitize "$(pio_fail_msg "$final")"); return 0
  fi

  # 7. image must exist and be newer than the start marker
  if ! { [ -f "$img" ] && [ "$img" -nt "$marker" ]; }; then
    B_EXIT=1; B_MSG="image missing or not produced by this build"; return 0
  fi

  # 8. RAM and flash figures from the final log (reported, not gated)
  ram_line=$(first_line_re "$final" '(^|[[:space:]])RAM:')
  flash_line=$(first_line_re "$final" '(^|[[:space:]])Flash:')
  if [[ $ram_line =~ $re_used ]]; then ram=${BASH_REMATCH[1]}; fi
  if [[ $flash_line =~ $re_used ]]; then flash=${BASH_REMATCH[1]}; fi
  if [ -z "$ram" ] || [ -z "$flash" ]; then
    B_EXIT=1; B_MSG="size lines not found in build log"; return 0
  fi
  B_RAM=$ram; B_FLASH=$flash

  # 9. app partition size named by the CSV (cross-check only)
  sz=$("$PY" -I -S -c "$PY_SIZE" "$csv_val" 2> "$dir/partition_parse.err")
  if [[ $sz =~ ^SIZE\ ([0-9]+)$ ]]; then
    csv_size=${BASH_REMATCH[1]}
  else
    case $sz in
      ERR\ *) msg=${sz#ERR } ;;
      *) msg="cannot read partition file $csv_val" ;;
    esac
    B_EXIT=1; B_MSG=$(sanitize "$msg"); return 0
  fi

  # 10. app partition size from the BUILT partition table; it must equal the CSV value
  bsz=$("$PY" -I -S -c "$PY_BUILT" "$built_tbl" 2> "$dir/built_table.err")
  if [ ! -f "$built_tbl" ] || ! [ "$built_tbl" -nt "$marker" ]; then
    B_EXIT=1; B_MSG="built partition table not produced by this build"; return 0
  fi
  if [[ $bsz =~ ^SIZE\ ([0-9]+)$ ]]; then
    built_sz=${BASH_REMATCH[1]}
  else
    B_EXIT=1; B_MSG=$(sanitize "cannot read built partition table $built_tbl: ${bsz#ERR }"); return 0
  fi
  if [ "$((10#$built_sz))" -ne "$((10#$csv_size))" ]; then
    B_EXIT=1; B_MSG=$(sanitize "built partition table differs from $csv_val"); return 0
  fi
  limit=$((10#$built_sz))
  # The self-test variable can only tighten the limit: effective = min(built, value).
  if [ -n "${PIPELINE_SELFTEST_APP_LIMIT+x}" ] && [ "$((10#$PIPELINE_SELFTEST_APP_LIMIT))" -lt "$limit" ]; then
    limit=$((10#$PIPELINE_SELFTEST_APP_LIMIT))
  fi

  img_bytes=$(wc -c < "$img")
  img_bytes=${img_bytes//[[:space:]]/}
  if [ "$((10#$img_bytes))" -eq 0 ]; then
    B_EXIT=1; B_MSG="image is empty"; return 0
  fi
  B_IMG=$((10#$img_bytes)); B_LIM=$limit

  # 11. size summary
  warnings=$(grep -c -F 'warning:' "$final")
  warnings=${warnings:-0}
  headroom=$((limit - 10#$img_bytes))
  pct10=$((10#$img_bytes * 1000 / limit))
  {
    printf 'ram_used=%s\n' "$ram"
    printf 'flash_used=%s\n' "$flash"
    printf 'image_bytes=%s\n' "$img_bytes"
    printf 'app_partition_bytes=%s\n' "$limit"
    printf 'partition_file=%s\n' "$csv_val"
    printf 'built_partition_table=%s\n' "$built_tbl"
    printf 'headroom_bytes=%s\n' "$headroom"
    printf 'percent_of_partition=%s.%s\n' "$((pct10 / 10))" "$((pct10 % 10))"
    printf 'warnings=%s\n' "$warnings"
    printf 'attempts=%s\n' "$attempts"
  } > "$dir/$env.size.txt"

  if [ "$((10#$img_bytes))" -gt "$limit" ]; then
    B_EXIT=1; B_MSG="image $((10#$img_bytes)) B exceeds app partition $limit B"; return 0
  fi
  B_STATUS=PASS; B_EXIT=0; B_MSG=""
}

# idf_board <board> <artifact-dir>: runs idf/build_board.sh and reads its last IDFBUILD line.
# Sets I_STATUS (PASS|FAIL), I_MSG, I_IMG (image bytes), I_LIM (app partition bytes), I_RAM
# (diram_used) and I_FLASH (app image bytes). The builder never prints NOT-RUN here: the caller
# has already checked ${SG_IDF_DIR}/export.sh. Any other outcome is FAIL.
idf_board() {
  local b=$1 dir=$2 out rc=0 line st kv_app kv_part
  out="$dir/idf-$1.out"
  I_STATUS=FAIL; I_MSG=""; I_IMG=-; I_LIM=-; I_RAM=-; I_FLASH=-
  bash "$ROOT/idf/build_board.sh" "$b" > "$out" 2> "$out.err" || rc=$?
  line=$(grep '^IDFBUILD ' "$out" | tail -n 1)
  if [ -z "$line" ]; then
    I_MSG="idf/build_board.sh $b printed no IDFBUILD line (rc=$rc): $(last_nonempty "$out.err")"; return 0
  fi
  st=$(printf '%s\n' "$line" | awk '{print $3}')
  kv() { printf '%s\n' "$line" | tr ' ' '\n' | sed -n "s/^$1=//p" | head -n 1; }
  kv_app=$(kv app_bytes); kv_part=$(kv app_partition_bytes)
  case $st in
    PASS)
      if [ "$rc" -ne 0 ]; then I_MSG="idf $b PASS line with exit $rc"; return 0; fi
      case $kv_app in ''|*[!0-9]*) I_MSG="idf $b PASS line lacks app_bytes"; return 0 ;; esac
      case $kv_part in ''|*[!0-9]*) I_MSG="idf $b PASS line lacks app_partition_bytes"; return 0 ;; esac
      if [ "$kv_app" -gt "$kv_part" ]; then
        I_MSG="idf $b image $kv_app B exceeds app partition $kv_part B"; return 0
      fi
      I_STATUS=PASS; I_IMG=$kv_app; I_LIM=$kv_part
      I_RAM=$(kv diram_used); I_FLASH=$kv_app
      ;;
    *)
      I_MSG="idf $b ${st:-unknown}: $(printf '%s\n' "$line" | sed -n 's/.* msg=//p')"
      [ "$rc" -eq 0 ] && I_MSG="$I_MSG (exit 0 with non-PASS line)"
      ;;
  esac
}

run_loop_d() {
  local dir="$OUT/firmware" i b j_env="" j_img="" j_lim="" j_ram="" j_flash=""
  local first_msg="" first_exit=1
  local -a b_env=() b_img=() b_lim=() b_ram=() b_flash=()

  rm -rf -- "$dir"
  mkdir -p -- "$dir"
  L_ARTIFACT=$dir; L_KEYS=""; L_STATUS=FAIL; L_EXIT=1; L_MSG=""

  if ! command -v pio >/dev/null 2>&1; then
    L_STATUS=NOT-RUN; L_EXIT=-; L_MSG="pio not installed (pip install -r requirements.txt)"; return 0
  fi

  # 2. project config, once for the loop
  pio project config --json-output > "$dir/config.json" 2> "$dir/config.err"
  if [ "$?" -ne 0 ]; then
    L_STATUS=FAIL; L_EXIT=1; L_MSG=$(sanitize "cannot resolve board_build.partitions for ${BOARD_ENVS[0]}")
    return 0
  fi

  for i in "${!BOARD_ENVS[@]}"; do
    board_build "${BOARD_ENVS[$i]}" "${BOARD_IMAGES[$i]}" "$dir"
    b_env+=("${BOARD_ENVS[$i]}"); b_img+=("$B_IMG"); b_lim+=("$B_LIM")
    b_ram+=("$B_RAM"); b_flash+=("$B_FLASH")
    if [ "$B_STATUS" != PASS ] && [ -z "$first_msg" ]; then
      first_msg=$B_MSG; first_exit=$B_EXIT
      [ "$first_exit" -eq 0 ] 2>/dev/null && first_exit=1
    fi
  done

  # ESP-IDF boards (plan 21 section 6.6, D16/N5). Export absent -> PARTIAL, builder not run.
  local idf_dir="${SG_IDF_DIR-$HOME/esp/esp-idf-v6.0.2}" idf_partial_msg=""
  for b in "${IDF_BOARDS[@]}"; do
    if [ ! -f "$idf_dir/export.sh" ]; then
      idf_partial_msg="ESP-IDF not present: $idf_dir/export.sh absent (SG_IDF_DIR)"
      continue
    fi
    idf_board "$b" "$dir"
    b_env+=("$b"); b_img+=("$I_IMG"); b_lim+=("$I_LIM")
    b_ram+=("$I_RAM"); b_flash+=("$I_FLASH")
    if [ "$I_STATUS" != PASS ] && [ -z "$first_msg" ]; then
      first_msg=$I_MSG; first_exit=1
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
  elif [ -n "$idf_partial_msg" ]; then
    L_STATUS=PARTIAL; L_EXIT=0; L_MSG=$(sanitize "$idf_partial_msg")
  else
    L_STATUS=PASS; L_EXIT=0; L_MSG=""
  fi
}

# ---------------------------------------------------------------- loop A
# Runs the simulator runner. Its last stdout line is the "SIM <status> key=value ... msg=<text>"
# summary; the keys become the LOOP line's keys and msg its message. Exit 0/1/3 map to
# PASS/FAIL/NOT-RUN; any other exit, or a SIM status that disagrees with the exit, is FAIL.
run_loop_a() {
  local dir="$OUT/sim" runner="$ROOT/sim/lvgl/run_sim.sh" rc=0 last="" body st rest keys msg want
  L_ARTIFACT=$dir; L_KEYS=""; L_STATUS=FAIL; L_EXIT=1; L_MSG=""
  if [ ! -f "$runner" ]; then
    L_STATUS=NOT-RUN; L_EXIT=-; L_MSG="loop not built"; return 0
  fi
  rm -rf -- "$dir"
  mkdir -p -- "$dir"
  "$runner" "$dir" > "$dir/runner.stdout" 2> "$dir/runner.stderr" || rc=$?
  last=$(grep '^SIM ' "$dir/runner.stdout" | tail -n 1)
  case $rc in
    0) want=PASS ;; 1) want=FAIL ;; 3) want=NOT-RUN ;; *) want= ;;
  esac
  if [ -z "$want" ]; then
    L_MSG="sim/lvgl/run_sim.sh exited $rc (see $dir/runner.stderr)"; return 0
  fi
  if [ -z "$last" ]; then
    L_STATUS=$want; L_EXIT=$rc; L_MSG="run_sim.sh printed no SIM line (see $dir/runner.stdout)"
    [ "$want" = NOT-RUN ] && L_EXIT=-
    [ "$want" = PASS ] && { L_STATUS=FAIL; L_EXIT=1; }
    return 0
  fi
  body=${last#SIM }; st=${body%% *}; rest=${body#"$st"}
  keys=${rest%% msg=*}; keys=${keys%% }; msg=${rest#*msg=}
  [ "$msg" = "-" ] && msg=""
  if [ "$st" != "$want" ]; then
    L_STATUS=FAIL; L_EXIT=1; L_KEYS=" ${keys# }"
    L_MSG="SIM status $st disagrees with run_sim.sh exit $rc"; return 0
  fi
  L_KEYS=" ${keys# }"
  if [ "$want" = PASS ]; then
    L_STATUS=PASS; L_EXIT=0; L_MSG=""
  else
    L_STATUS=$want; L_MSG=${msg:-run_sim.sh gave no message}
    if [ "$want" = NOT-RUN ]; then L_EXIT=-; else L_EXIT=$rc; fi
  fi
}

# ---------------------------------------------------------------- loop B
# The runner (studio/tools/loop_b.sh) decides the verdict: PASS needs the editor and the link scope
# (plan 20 section 6.9). This function accepts PASS, PARTIAL, FAIL or NOT-RUN only from summary.txt.
run_loop_b() {
  local dir="$OUT/studio" abs rc=0 st
  rm -rf -- "$dir"
  mkdir -p -- "$dir"
  L_ARTIFACT=$dir; L_STATUS=FAIL; L_EXIT=1; L_MSG=""; L_KEYS=""
  if [ ! -f studio/tools/loop_b.sh ]; then
    L_STATUS=NOT-RUN; L_EXIT=-; L_MSG="loop not built (studio/tools/loop_b.sh missing)"; return 0
  fi
  abs=$(cd -- "$dir" && pwd) || { L_MSG="cannot resolve $dir"; return 0; }
  if ! command -v emcc >/dev/null 2>&1 && [ -f "$HOME/emsdk/emsdk_env.sh" ]; then
    . "$HOME/emsdk/emsdk_env.sh" >/dev/null 2>&1 || true
  fi
  bash studio/tools/loop_b.sh "$abs" > "$dir/runner.log" 2>&1 || rc=$?
  if [ "$rc" -ne 0 ] || [ ! -f "$dir/summary.txt" ]; then
    [ "$rc" -ne 0 ] && L_EXIT=$rc
    L_MSG="studio runner aborted: $(last_nonempty "$dir/runner.log")"; return 0
  fi
  st=$(sed -n 's/^status=//p' "$dir/summary.txt" | head -n 1)
  L_KEYS=$(sed -n 's/^keys=/ /p' "$dir/summary.txt" | head -n 1)
  L_MSG=$(sed -n 's/^msg=//p' "$dir/summary.txt" | head -n 1)
  case $st in
    PASS) L_STATUS=PASS; L_EXIT=0 ;;
    PARTIAL) L_STATUS=PARTIAL; L_EXIT=0; L_MSG="device link not built" ;;
    NOT-RUN) L_STATUS=NOT-RUN; L_EXIT=- ;;
    FAIL) L_EXIT=$(sed -n 's/^exit=//p' "$dir/summary.txt" | head -n 1)
          case $L_EXIT in ''|0|*[!0-9]*) L_EXIT=1 ;; esac ;;
    *) L_MSG="studio runner wrote an unknown status" ;;
  esac
}

# ---------------------------------------------------------------- main
if [ "$want_c" -eq 1 ]; then n_req=$((n_req + 1)); fi
if [ "$want_d" -eq 1 ]; then n_req=$((n_req + 1)); fi
if [ "$want_a" -eq 1 ]; then n_req=$((n_req + 1)); fi
if [ "$want_b" -eq 1 ]; then n_req=$((n_req + 1)); fi

if [ "$want_c" -eq 1 ]; then
  run_loop C logic run_loop_c "$OUT/logic"
fi
if [ "$want_d" -eq 1 ]; then
  run_loop D firmware run_loop_d "$OUT/firmware"
fi
if [ "$want_a" -eq 1 ]; then
  run_loop A sim run_loop_a "$OUT/sim"
fi
if [ "$want_b" -eq 1 ]; then
  run_loop B studio run_loop_b "$OUT/studio"
fi

# Exactly one LOOP line per requested loop; any other count is a failure.
if [ "$n_lines" -ne "$n_req" ]; then
  echo "pipeline: expected $n_req LOOP lines, printed $n_lines" >&2
  n_fail=$((n_fail + 1))
fi

if [ "$n_fail" -gt 0 ]; then
  overall=FAIL; final_rc=1
elif [ "$n_notrun" -gt 0 ]; then
  overall=NOT-PASS; final_rc=3
elif [ "$n_partial" -gt 0 ]; then
  overall=PARTIAL; final_rc=4
else
  overall=PASS; final_rc=0
fi
printf 'PIPELINE %s pass=%s fail=%s not-run=%s\n' "$overall" "$n_pass" "$n_fail" "$n_notrun"
exit "$final_rc"
