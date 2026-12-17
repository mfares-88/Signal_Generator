#!/usr/bin/env bash
# idf/flash_board.sh <board> [bench|fault] [--first] [--check-only [--chip-id-file <file>]]
# Guarded flash of one ESP-IDF board image (plan 21 §6.7, I13, I17).
#
# Exit 2 and nothing written when any step fails:
#   1. _1.Plans/.cycle21-reports/U-P4-spike-check.ok exists (gate U).
#   2. The port is the one output of idf/tools/p4_port.sh (exactly one tty with USB 1a86:55d3).
#      No port argument is accepted.
#   3. The last IDFBUILD line of the build directory's build_board.log is PASS, build_board.images
#      of that same run holds that line, and every image of flasher_args.json still has the sha256
#      recorded there (an image rebuilt outside build_board.sh is refused); flasher_args.json names
#      exactly the board's OFFSETS; bootloader <= BOOT_MAX bytes; app <= its partition; the
#      FIRST_ERASE ranges equal the nvs and spiffs partitions of the built table.
#   4. The backup BACKUP_FILE passes `sha256sum -c` in ${P4_BACKUP_DIR:-<repo>/captures/p4-backup},
#      and its .sha256 file names exactly that one file.
#   5. The app image header: chip_id = CHIP_ID and min/max_chip_rev_full = REV_MIN_FULL..REV_MAX_FULL
#      of boards/<board>/flash.conf (and equal to the build's CONFIG_ESP_REV_MIN/MAX_FULL); the chip
#      revision esptool reads lies inside that range. Every esptool call carries --chip.
#   6. --first only: erase-region of each FIRST_ERASE range (nvs and the file-system partition).
#   7. One write-flash of the three images; hard reset; the sha256 of the app image is printed.
# --check-only stops after step 5 with "FLASH-CHECK OK ..." and exit 0. With --chip-id-file the
# revision of step 5 is read from a saved esptool chip-id output and no port is opened.
# ESPTOOL overrides the esptool binary (default ~/.venvs/esptool/bin/esptool, v5.7.0).
# SG_BUILD_ROOT overrides idf/build (mutation tests on scratch copies only).
set -u
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
ESPTOOL="${ESPTOOL:-$HOME/.venvs/esptool/bin/esptool}"

die() { echo "FLASH-BOARD STOP: $*" >&2; exit 2; }

board=""; variant=""; first=0; check_only=0; idfile=""
while (( $# )); do
  case "$1" in
    --first) first=1 ;;
    --check-only) check_only=1 ;;
    --chip-id-file) shift; idfile="${1:-}"; [[ -n "$idfile" ]] || die "--chip-id-file needs a file" ;;
    bench|fault) variant="$1" ;;
    -*) die "unknown option $1" ;;
    *) [[ -z "$board" ]] || die "one board only (no port argument is accepted)"; board="$1" ;;
  esac
  shift
done
[[ -n "$board" ]] || die "usage: flash_board.sh <board> [bench|fault] [--first] [--check-only [--chip-id-file <f>]]"
[[ -z "$idfile" || $check_only == 1 ]] || die "--chip-id-file is for --check-only only"
CONF="$REPO/boards/$board/flash.conf"
[[ -f "$CONF" ]] || die "no $CONF"
# shellcheck disable=SC1090
. "$CONF"
BD="${SG_BUILD_ROOT:-$HERE/build}/$board${variant:+-$variant}"

# ---- 1. gate U ----
MARK="$REPO/_1.Plans/.cycle21-reports/U-P4-spike-check.ok"
[[ -f "$MARK" ]] || die "gate U marker missing: $MARK"

# ---- 3. a green build of exactly these images ----
LOG="$BD/build_board.log"
[[ -f "$LOG" ]] || die "no $LOG (run idf/build_board.sh $board $variant)"
last="$(grep -E '^IDFBUILD ' "$LOG" | tail -n 1)"
[[ "$last" == "IDFBUILD $board PASS "* ]] || die "last build is not PASS: ${last:-none}"
[[ -f "$BD/flasher_args.json" ]] || die "no $BD/flasher_args.json"
check="$(python3 -I - "$BD" "$OFFSETS" "$BOOT_MAX" "$CHIP_ID" "$REV_MIN_FULL" "$REV_MAX_FULL" "$last" "$FIRST_ERASE" 2>&1 <<'PY'
import hashlib, json, os, struct, sys
bd, want, boot_max, chip_id, rmin, rmax = sys.argv[1], sys.argv[2], int(sys.argv[3], 0), int(sys.argv[4]), int(sys.argv[5]), int(sys.argv[6])
last, first_erase = sys.argv[7], sys.argv[8]
fa = json.load(open(os.path.join(bd, "flasher_args.json")))
# the images of the gated build (build_board.images, written by build_board.sh on PASS only)
try:
    rec = open(os.path.join(bd, "build_board.images")).read().splitlines()
except OSError:
    sys.exit("no build_board.images (the last build did not pass through build_board.sh)")
if not rec or rec[0] != last:
    sys.exit("build_board.images is not from the last PASS build")
recorded = {}
for ln in rec[1:]:
    parts = ln.split()
    if len(parts) == 4 and parts[0] == "IMAGE":
        recorded[int(parts[1], 16)] = (parts[2], parts[3])
files = {int(k, 16): os.path.join(bd, v) for k, v in fa["flash_files"].items()}
if sorted(files) != sorted(int(x, 16) for x in want.split(",")):
    sys.exit("flasher_args.json offsets %s, want %s" % (",".join(hex(k) for k in sorted(files)), want))
offs = sorted(files)
boot, table, app = (files[o] for o in offs)
for f in (boot, table, app):
    if not os.path.isfile(f):
        sys.exit("missing image " + f)
if sorted(recorded) != offs:
    sys.exit("build_board.images offsets differ from flasher_args.json")
for o in offs:
    h = hashlib.sha256(open(files[o], "rb").read()).hexdigest()
    if h != recorded[o][0]:
        sys.exit("image at 0x%x changed after the PASS build (%s)" % (o, os.path.basename(files[o])))
if os.path.getsize(boot) > boot_max:
    sys.exit("bootloader %d B > %d B" % (os.path.getsize(boot), boot_max))
# app partition size from the built table (factory app, else first app)
t = open(table, "rb").read()
apps = []
for i in range(0, len(t) - 31, 32):
    magic, ptype, sub, off, size = struct.unpack_from("<HBBII", t, i)
    if magic == 0x50AA and ptype == 0:
        apps.append((sub, off, size))
if not apps:
    sys.exit("no app partition in the table")
# FIRST_ERASE must be exactly the nvs and spiffs data partitions of this table, in that order
data = {}
for i in range(0, len(t) - 31, 32):
    magic, ptype, sub, off, size = struct.unpack_from("<HBBII", t, i)
    if magic == 0x50AA and ptype == 1:
        label = t[i + 12:i + 28].split(b"\0", 1)[0].decode("ascii", "replace")
        data[label] = (off, size)
if "nvs" not in data or "spiffs" not in data:
    sys.exit("built table has no nvs or no spiffs partition")
derived = " ".join("0x%x:0x%x" % data[n] for n in ("nvs", "spiffs"))
if " ".join(first_erase.split()) != derived:
    sys.exit("FIRST_ERASE '%s' differs from the built table '%s'" % (first_erase, derived))
fact = [a for a in apps if a[0] == 0] or apps
if fact[0][1] != offs[2]:
    sys.exit("app partition at 0x%x, image at 0x%x" % (fact[0][1], offs[2]))
if os.path.getsize(app) > fact[0][2]:
    sys.exit("app %d B > partition %d B" % (os.path.getsize(app), fact[0][2]))
h = open(app, "rb").read(24)
if h[0] != 0xE9:
    sys.exit("app image magic 0x%02x" % h[0])
cid, = struct.unpack_from("<H", h, 12)
lo, hi = struct.unpack_from("<HH", h, 15)
if cid != chip_id:
    sys.exit("app image chip_id %d, board %d" % (cid, chip_id))
if (lo, hi) != (rmin, rmax):
    sys.exit("app image revision range %d..%d, board %d..%d" % (lo, hi, rmin, rmax))
try:
    c = json.load(open(os.path.join(bd, "config", "sdkconfig.json")))
    if (int(c["ESP_REV_MIN_FULL"]), int(c["ESP_REV_MAX_FULL"])) != (lo, hi):
        sys.exit("sdkconfig revision range differs from the app header")
except (OSError, KeyError, ValueError) as e:
    sys.exit("cannot read sdkconfig.json: %s" % e)
print(" ".join(fa.get("write_flash_args", [])) + "|" + " ".join("0x%x %s" % (o, files[o]) for o in offs) + "|" + app)
PY
)" || die "images: $check"
wf_args="${check%%|*}"; rest="${check#*|}"; images="${rest%%|*}"; app_img="${rest#*|}"

# ---- 4. the factory backup ----
BK="${P4_BACKUP_DIR:-$REPO/captures/p4-backup}"
[[ -f "$BK/$BACKUP_FILE" ]] || die "no backup $BK/$BACKUP_FILE"
SUM="$BK/${BACKUP_FILE%.bin}.sha256"
[[ -f "$SUM" ]] || die "no $SUM"
names="$(sed -E '/^[[:space:]]*$/d; s/^[0-9a-fA-F]{64}[[:space:]]+\*?//' "$SUM")"
[[ "$names" == "$BACKUP_FILE" ]] || die "$SUM must name exactly $BACKUP_FILE (names: $(echo $names))"
(cd "$BK" && sha256sum -c "$(basename "$SUM")" >/dev/null 2>&1) || die "backup hash does not verify in $BK"

# ---- 2. the port (sysfs only; nothing opened) ----
port="$("$HERE/tools/p4_port.sh")" || die "no single P4 port (USB 1a86:55d3)"

# ---- 5. chip revision ----
rev_check() {   # rev_check <esptool chip-id output>
  local rev maj min full
  rev=$(printf '%s\n' "$1" | grep -oE 'revision v[0-9]+\.[0-9]+' | head -n 1 | sed 's/revision v//')
  [[ -n "$rev" ]] || die "no chip revision in the esptool output"
  maj=${rev%%.*}; min=${rev#*.}
  full=$((10#$maj * 100 + 10#$min))
  echo "chip revision v$rev (full $full), image and board accept $REV_MIN_FULL..$REV_MAX_FULL"
  (( full >= REV_MIN_FULL && full <= REV_MAX_FULL )) || die "chip revision v$rev outside $REV_MIN_FULL..$REV_MAX_FULL"
}
if [[ -n "$idfile" ]]; then
  [[ -f "$idfile" ]] || die "no file $idfile"
  rev_check "$(cat "$idfile")"
else
  [[ -x "$ESPTOOL" ]] || die "esptool not found at $ESPTOOL"
  idout=$("$ESPTOOL" --chip "$CHIP" -p "$port" --before default-reset --after hard-reset chip-id 2>&1) \
    || { printf '%s\n' "$idout"; die "chip-id failed"; }
  printf '%s\n' "$idout"
  rev_check "$idout"
fi

if (( check_only )); then
  echo "FLASH-CHECK OK board=$board variant=${variant:-normal} port=$port app=$(sha256sum "$app_img" | cut -d' ' -f1)"
  exit 0
fi
[[ -x "$ESPTOOL" ]] || die "esptool not found at $ESPTOOL"

# ---- 6. first flash: erase the settings and file-system regions once ----
if (( first )); then
  for r in $FIRST_ERASE; do
    "$ESPTOOL" --chip "$CHIP" -p "$port" --before default-reset --after no-reset erase-region "${r%%:*}" "${r#*:}" \
      || die "erase-region $r failed"
  done
fi

# ---- 7. one write of the three images ----
# shellcheck disable=SC2086
"$ESPTOOL" --chip "$CHIP" -p "$port" --before default-reset --after hard-reset write-flash $wf_args $images \
  || die "write-flash failed"
echo "FLASH-BOARD OK board=$board variant=${variant:-normal} port=$port first=$first app_sha256=$(sha256sum "$app_img" | cut -d' ' -f1)"
