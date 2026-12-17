#!/usr/bin/env bash
# idf/build_board.sh <board> [bench|fault] - build one ESP-IDF board image (plan 21 §6.2, D16).
# bench = the bench image (D18, build dir <board>-bench); fault = the bench image with the display
# pre-flight made to fail (row B-P4.F, build dir <board>-fault).
#
# Never flashes. Prints exactly one result line, last:
#   IDFBUILD <board> PASS|FAIL app_bytes=<n> app_partition_bytes=<n> bootloader_bytes=<n> diram_used=<n> diram_total=<n> warnings=<n> shared_warnings=<n> idf=<describe> [msg=<reason>]
#   IDFBUILD <board> NOT-RUN msg=no-esp-idf(<dir>)
# Exit 0 PASS, 1 FAIL, 3 NOT-RUN. NOT-RUN has one cause only: ${SG_IDF_DIR}/export.sh does not
# exist. Everything else that goes wrong is FAIL: a failing export.sh, a missing compiler, a failed
# dependency resolution, a build error, an app larger than its partition, an ESP-IDF other than
# v6.0.2, an image older than the start of this run, a warning in new code, or shared warnings that
# differ from idf/shared_warnings.allow in either direction (ruling R21-2).
#
# Warnings (ruling R21-2; unique file:line:col:flag of this run's log):
#   warnings=<n>         new code: idf/, platform/esp/, boards/<board>/          (must be 0)
#   shared_warnings=<n>  shared files: core/, lib/, src/, include/, ports/      (must equal the
#                        allowlist idf/shared_warnings.allow, lines file|flag|count, exactly)
#
# The full build output goes to idf/build/<board>[-bench]/build_board.log.
# Component downloads are cached under ${SG_IDF_CACHE:-$HOME/.cache/sg-c21/idf-component-cache}
# (never /tmp). Before each build the generated sdkconfig, the old app image and the object files
# of this repository's components are removed, so the sdkconfig is always regenerated from the
# defaults files and every compiler warning of a repository file is seen in this run's log.
set -u

REQUIRED_IDF="v6.0.2"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"

board="${1:-}"
variant="${2:-}"
if [[ -z "$board" ]]; then
  echo "usage: idf/build_board.sh <board> [bench|fault]" >&2
  echo "IDFBUILD - FAIL msg=usage"
  exit 1
fi
if [[ -n "$variant" && "$variant" != "bench" && "$variant" != "fault" ]]; then
  echo "IDFBUILD $board FAIL msg=unknown-variant($variant)"
  exit 1
fi

IDF_DIR="${SG_IDF_DIR:-$HOME/esp/esp-idf-v6.0.2}"
if [[ ! -f "$IDF_DIR/export.sh" ]]; then
  echo "IDFBUILD $board NOT-RUN msg=no-esp-idf($IDF_DIR)"
  exit 3
fi

bdir_name="$board"
extra_defs=()
if [[ "$variant" == "bench" ]]; then
  bdir_name="$board-bench"
  extra_defs=(-D SG_BENCH=1)
elif [[ "$variant" == "fault" ]]; then
  bdir_name="$board-fault"
  extra_defs=(-D SG_BENCH=1 -D SG_FAULT=1)
fi
BD="$HERE/build/$bdir_name"
mkdir -p "$BD"
LOG="$BD/build_board.log"
: > "$LOG"

# Fields of the result line; "-" until known.
app_bytes="-"; part_bytes="-"; boot_bytes="-"; diram_used="-"; diram_total="-"; warnings="-"; shared_warnings="-"; idf_desc="-"
ALLOW="$HERE/shared_warnings.allow"

IMAGES="$BD/build_board.images"
rm -f "$IMAGES"

# On PASS, build_board.images records the IDFBUILD line and the sha256 of every image of
# flasher_args.json; idf/flash_board.sh re-hashes them and refuses an image that changed after the
# gated build (gate V finding: the PASS line must be tied to the images it flashes).
write_images() {   # write_images <IDFBUILD line>
  python3 -I - "$BD" "$1" > "$IMAGES.tmp" <<'PY' && mv "$IMAGES.tmp" "$IMAGES"
import hashlib, json, os, sys
bd, line = sys.argv[1], sys.argv[2]
fa = json.load(open(os.path.join(bd, "flasher_args.json")))
print(line)
for off, rel in sorted(fa["flash_files"].items(), key=lambda kv: int(kv[0], 16)):
    h = hashlib.sha256(open(os.path.join(bd, rel), "rb").read()).hexdigest()
    print("IMAGE 0x%x %s %s" % (int(off, 16), h, rel))
PY
}

result() {   # result PASS|FAIL [msg]
  local line="IDFBUILD $board $1 app_bytes=$app_bytes app_partition_bytes=$part_bytes bootloader_bytes=$boot_bytes diram_used=$diram_used diram_total=$diram_total warnings=$warnings shared_warnings=$shared_warnings idf=$idf_desc"
  [[ -n "${2:-}" ]] && line="$line msg=$2"
  if [[ "$1" == "PASS" ]] && ! write_images "$line"; then
    line="${line/ PASS / FAIL } msg=image-record-failed"
    set -- FAIL
  fi
  echo "$line" | tee -a "$LOG"
  [[ "$1" == "PASS" ]] && exit 0
  exit 1
}

# count_warnings: sets warnings and shared_warnings from $LOG (unique file:line:col:flag) and
# sets wmsg to a reason when the shared warnings differ from $ALLOW (empty when they match).
count_warnings() {
  local out
  out="$(python3 - "$LOG" "$REPO" "$board" "$ALLOW" <<'PY'
import re, sys, collections
log, repo, board, allow = sys.argv[1:5]
pat = re.compile(r'^' + re.escape(repo) + r'/([^:]+):(\d+):(\d+): warning: .*\[(-W[^\]=]+)=?[^\]]*\]\s*$')
seen = set()
for raw in open(log, errors="replace"):
    line = re.sub(r'\x1b\[[0-9;]*[mK]', '', raw.rstrip("\n"))
    m = pat.match(line)
    if m:
        seen.add((m.group(1), m.group(2), m.group(3), m.group(4)))
new_prefix = ("idf/", "platform/esp/", "boards/%s/" % board)
shared_prefix = ("core/", "lib/", "src/", "include/", "ports/")
new_n = 0
shared = collections.Counter()
for f, l, c, flag in seen:
    if f.startswith(("idf/managed_components/", "idf/build/")):
        continue
    if f.startswith(new_prefix):
        new_n += 1
    elif f.startswith(shared_prefix):
        shared[(f, flag)] += 1
    else:
        new_n += 1   # any other file of this repository counts as new code
want = collections.Counter()
bad_allow = 0
try:
    for ln in open(allow):
        ln = ln.strip()
        if not ln:
            continue
        parts = ln.split("|")
        if len(parts) != 3 or not parts[2].isdigit():
            bad_allow += 1
            continue
        want[(parts[0], parts[1])] += int(parts[2])
except OSError:
    bad_allow += 1
msgs = []
if bad_allow:
    msgs.append("allowlist-unreadable")
for k in sorted(set(shared) | set(want)):
    if shared[k] > want[k]:
        msgs.append("new-shared-warning(%s|%s|%d>%d)" % (k[0], k[1], shared[k], want[k]))
    elif shared[k] < want[k]:
        msgs.append("stale-entry-remove-it(%s|%s|%d<%d)" % (k[0], k[1], shared[k], want[k]))
print(new_n, sum(shared.values()), ",".join(msgs))
PY
)"
  read -r warnings shared_warnings wmsg <<< "$out"
  wmsg="${wmsg:-}"
}

if [[ ! -f "$REPO/boards/$board/CMakeLists.txt" ]]; then
  result FAIL "no-board-component(boards/$board)"
fi

# ---- environment (in this script's own shell) ----
export IDF_COMPONENT_CACHE_PATH="${SG_IDF_CACHE:-$HOME/.cache/sg-c21/idf-component-cache}"
mkdir -p "$IDF_COMPONENT_CACHE_PATH"
unset IDF_TARGET SDKCONFIG_DEFAULTS
# shellcheck disable=SC1091
if ! . "$IDF_DIR/export.sh" >>"$LOG" 2>&1; then
  result FAIL "export.sh-failed"
fi
if ! command -v idf.py >/dev/null 2>&1; then
  result FAIL "idf.py-missing"
fi
if [[ -n "${IDF_PATH:-}" ]]; then
  idf_desc="$(git -C "$IDF_PATH" describe --tags 2>/dev/null || echo unknown)"
fi
if [[ "$idf_desc" != "$REQUIRED_IDF" ]]; then
  result FAIL "idf-not-$REQUIRED_IDF"
fi

# ---- clean the generated state that must not carry over ----
rm -f "$BD/sdkconfig" "$BD/sdkconfig.old" "$BD/siggen.bin" "$BD/siggen.elf"
for comp in sg_core sg_app sg_platform main "$board"; do
  if [[ -d "$BD/esp-idf/$comp" ]]; then
    find "$BD/esp-idf/$comp" -name '*.obj' -delete
  fi
done

start_marker="$BD/.build_start"
touch "$start_marker"

# ---- build ----
if ! idf.py -C "$HERE" -B "$BD" -D SG_BOARD="$board" "${extra_defs[@]}" build >>"$LOG" 2>&1; then
  count_warnings
  result FAIL "build-failed(see $LOG)"
fi

# ---- warnings (R21-2) ----
count_warnings
if [[ "$warnings" != "0" ]]; then
  result FAIL "new-code-warnings"
fi
if [[ -n "$wmsg" ]]; then
  result FAIL "$wmsg"
fi

APP="$BD/siggen.bin"
BOOT="$BD/bootloader/bootloader.bin"
PT="$BD/partition_table/partition-table.bin"
MAP="$BD/siggen.map"
for f in "$APP" "$BOOT" "$PT" "$MAP"; do
  [[ -f "$f" ]] || result FAIL "missing($(basename "$f"))"
done
if [[ ! "$APP" -nt "$start_marker" && ! "$APP" -ef "$start_marker" ]]; then
  result FAIL "stale-image"
fi
app_bytes="$(stat -c %s "$APP")"
boot_bytes="$(stat -c %s "$BOOT")"

# Size of the first factory app partition (else the first app partition) of the built table.
part_bytes="$(python3 - "$PT" <<'PY'
import struct, sys
data = open(sys.argv[1], "rb").read()
apps = []
for i in range(0, len(data) - 31, 32):
    e = data[i:i + 32]
    magic, ptype, sub, off, size = struct.unpack_from("<HBBII", e)
    if magic != 0x50AA:
        continue
    if ptype == 0:  # app
        apps.append((sub, size))
fact = [s for (sub, s) in apps if sub == 0]
print(fact[0] if fact else (apps[0][1] if apps else "-"))
PY
)"
[[ "$part_bytes" =~ ^[0-9]+$ ]] || result FAIL "no-app-partition"

read -r diram_used diram_total < <(python -m esp_idf_size --format json2 "$MAP" 2>>"$LOG" | python3 -c '
import json, sys
d = json.load(sys.stdin)
for l in d.get("layout", []):
    if l.get("name") == "DIRAM":
        print(l["used"], l["total"]); break
else:
    print("- -")
')
[[ "${diram_used:-}" =~ ^[0-9]+$ ]] || { diram_used="-"; diram_total="-"; result FAIL "esp_idf_size-failed"; }

if (( app_bytes > part_bytes )); then
  result FAIL "app-larger-than-partition"
fi

result PASS
