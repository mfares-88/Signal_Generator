#!/usr/bin/env bash
# spikes/flash_spike.sh <s3|p4> <port> - guarded flash of one cycle-19 spike (plan 19 rev 2 5.7, D14).
#
# In one run, and with exit 2 and nothing written when any step fails:
#   1. spikes/.out/<board>.result must begin "SPIKE <board> PASS" (build_spikes.sh).
#   2. build/flasher_args.json must name exactly the offsets {0x0,0x8000,0x10000} (S3) or
#      {0x2000,0x8000,0x10000} (P4), and each image must end before the next region:
#      S3 bootloader <= 0x8000, table <= 0x9000, app <= 0x300000;
#      P4 bootloader <= 0x8000, table <= 0x9000, app <= 0x110000.
#   3. Every esptool call carries --chip, so a wrong board on the port fails before any write.
#   4. S3: in the same download session (every read with --after no-reset, so the application
#      never runs in between, plan F21) the whole 4 MB flash is read to
#      captures/cycle19/s3-reading-<UTC>-4MB.bin (size 4,194,304 B). Before it becomes the
#      pre-spike reference it must hold the MAIN firmware (G9 F2): the app at 0x10000 has the
#      image magic 0xE9, chip_id 9, an esp_app_desc_t (magic 0xABCD5432 at 0x10020) whose
#      project_name (0x10050) is "arduino-lib-builder" (what the Arduino core writes for the main
#      firmware) and not "spike_*", and the boot banner of src/main.cpp lies inside the image
#      extent computed from its segment headers (the partition keeps stale bytes past a shorter
#      image). Otherwise the read is renamed s3-refused-<UTC>-4MB.bin and the run stops.
#      Then it is renamed s3-pre-spike-<UTC>-4MB.bin, its sha256 written beside it, and
#      0x9000+0x7000 (nvs and the boot_app0 gap) and 0x300000+0x100000 (spiffs) are read to
#      ...-nvs.bin and ...-fs.bin; both must equal the same ranges of the 4 MB file.
#      P4: captures/p4-backup/p4-factory-demo-full-32MB.bin must pass `sha256sum -c` inside that
#      directory; the image's revision range is read from build/config/sdkconfig.json
#      (CONFIG_ESP_REV_MIN_FULL / CONFIG_ESP_REV_MAX_FULL) and must equal min/max_chip_rev_full in
#      the app image header (what the bootloader checks); the chip revision esptool reads is
#      printed and a revision outside [min, max] stops here (G9 F3).
#   5. One write-flash of the three images of flasher_args.json, then a hard reset into the spike.
# The script contains no erase command; every file it reads from flash is named *.bin
# (git-ignored under captures/: the nvs region holds WiFi credentials in clear text).
#
# Dry run, never opens a port and never calls esptool (steps 1, 2 and the step-4 check on a file):
#   flash_spike.sh --check-only s3 <4 MB flash image .bin>     e.g. captures/cycle19/s3-cycle-start-4MB.bin
#   flash_spike.sh --check-only p4 <saved esptool chip-id output> e.g. captures/cycle19/C19-B-P4.1-chip-id.log
# Exit 0 "CHECK-ONLY OK ..." when the real run would go on to the write, exit 2 otherwise.
#
# ESPTOOL may override the esptool binary (default: ~/.venvs/esptool/bin/esptool, v5.7.0).
set -u
SP_DIR=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$SP_DIR/.." && pwd)
ESPTOOL=${ESPTOOL:-$HOME/.venvs/esptool/bin/esptool}

die() { echo "FLASH-SPIKE STOP: $*" >&2; exit 2; }

# s3_main_check <4 MB image>: exit 0 and "main firmware: ..." when the app at 0x10000 is the main
# firmware, exit 1 and "not main firmware: <reason>" otherwise. Layout: esp_image_header_t (24 B)
# + first esp_image_segment_header_t (8 B), then esp_app_desc_t (IDF components/esp_app_format/
# include/esp_app_desc.h): magic +0x00, version[32] +0x10, project_name[32] +0x30, idf_ver[32]
# +0x70. Image end: segments, +1 checksum byte padded to 16, +32 when hash_appended (byte 23).
# Keep identical with the copy in verify_s3_regions.sh.
s3_main_check() {
  python3 -I - "$1" <<'PY'
import struct, sys
APP, APP_END, SIZE = 0x10000, 0x300000, 0x400000
MAIN_NAME = b"arduino-lib-builder"
MARK = b"[boot] === ESP32-S3 Signal Generator ==="
def fail(m):
    print("not main firmware: " + m); sys.exit(1)
try:
    d = open(sys.argv[1], "rb").read()
except OSError as e:
    fail("cannot read %s (%s)" % (sys.argv[1], e.strerror))
if len(d) != SIZE: fail("file is %d B, not %d" % (len(d), SIZE))
h = d[APP:APP + 0x120]
if h[0] != 0xE9: fail("no image header (magic 0xE9) at 0x%x: byte 0x%02x" % (APP, h[0]))
chip, = struct.unpack_from("<H", h, 12)
if chip != 9: fail("image chip_id %d, not 9 (ESP32-S3)" % chip)
magic, = struct.unpack_from("<I", h, 0x20)
if magic != 0xABCD5432: fail("no esp_app_desc_t magic at 0x%x (0x%08x)" % (APP + 0x20, magic))
cs = lambda b: b.split(b"\0", 1)[0].decode("ascii", "replace")
name = h[0x50:0x70].split(b"\0", 1)[0]
show = "project_name=%s version=%s idf=%s" % (cs(h[0x50:0x70]), cs(h[0x30:0x50]), cs(h[0x90:0xB0]))
if name.startswith(b"spike_"): fail("a spike image is in the app partition (%s)" % show)
if name != MAIN_NAME: fail("unknown project (%s), main firmware is project_name=%s" % (show, MAIN_NAME.decode()))
if h[1] > 16: fail("segment_count %d > 16" % h[1])
off = APP + 24
for i in range(h[1]):
    _, ln = struct.unpack_from("<II", d, off)
    off += 8 + ln
    if off > APP_END: fail("segment %d ends at 0x%x, beyond the app partition" % (i, off))
end = ((off + 1 + 15) & ~15) + (32 if h[23] == 1 else 0)
if MARK not in d[APP:end]: fail("boot banner of the main firmware not inside the image 0x%x-0x%x (%s)" % (APP, end, show))
print("main firmware: %s image_bytes=%d" % (show, end - APP))
PY
}

# p4_rev_range <build dir> <app image>: prints "<min_full> <max_full>" from the build's generated
# sdkconfig.json; stops when the app image header (esp_image_header_t min_chip_rev_full at byte
# 15, max_chip_rev_full at byte 17, chip_id 18 = ESP32-P4 at byte 12) disagrees.
p4_rev_range() {
  python3 -I - "$1/config/sdkconfig.json" "$2" <<'PY'
import json, struct, sys
try:
    c = json.load(open(sys.argv[1]))
    lo, hi = int(c["ESP_REV_MIN_FULL"]), int(c["ESP_REV_MAX_FULL"])
except (OSError, ValueError, KeyError) as e:
    sys.exit("no ESP_REV_MIN_FULL/ESP_REV_MAX_FULL in %s (%s)" % (sys.argv[1], e))
h = open(sys.argv[2], "rb").read(24)
if len(h) < 24 or h[0] != 0xE9: sys.exit("%s is not an app image" % sys.argv[2])
chip, ilo, ihi = struct.unpack_from("<H", h, 12)[0], *struct.unpack_from("<HH", h, 15)
if chip != 18: sys.exit("app image chip_id %d, not 18 (ESP32-P4)" % chip)
if (ilo, ihi) != (lo, hi):
    sys.exit("sdkconfig range %d..%d differs from the app image header %d..%d" % (lo, hi, ilo, ihi))
print(lo, hi)
PY
}

# p4_rev_check <esptool output> <min_full> <max_full>: the bootloader refuses rev < min and, when
# max is set (not 0xFFFF), rev > max (components/bootloader_support/src/bootloader_common_loader.c).
p4_rev_check() {
  local rev maj min full
  rev=$(printf '%s\n' "$1" | grep -oE 'revision v[0-9]+\.[0-9]+' | head -n 1 | sed 's/revision v//')
  [ -n "$rev" ] || die "no chip revision in the esptool output"
  maj=${rev%%.*}; min=${rev#*.}
  full=$((10#$maj * 100 + 10#$min))
  echo "chip revision: v$rev (full $full), image accepts v$(($2 / 100)).$(($2 % 100))..v$(($3 / 100)).$(($3 % 100)) (full $2..$3)"
  [ "$full" -ge "$2" ] || die "chip revision v$rev is below the image's minimum v$(($2 / 100)).$(($2 % 100))"
  [ "$3" -eq 65535 ] || [ "$full" -le "$3" ] || die "chip revision v$rev is above the image's maximum v$(($3 / 100)).$(($3 % 100))"
}

check_only=0
if [ "${1:-}" = --check-only ]; then
  check_only=1; shift
  [ $# -eq 2 ] || die "usage: flash_spike.sh --check-only <s3|p4> <s3: 4 MB image | p4: saved chip-id output>"
  board=$1; ck_file=$2
  [ -f "$ck_file" ] || die "no file $ck_file"
else
  [ $# -eq 2 ] || die "usage: flash_spike.sh <s3|p4> <port>  |  flash_spike.sh --check-only <s3|p4> <file>"
  board=$1; port=$2
fi
case "$board" in
  s3) chip=esp32s3; dir="$SP_DIR/idf_s3_jc4827w543"; want="0x0,0x8000,0x10000"; limits="0x0:0x8000,0x8000:0x9000,0x10000:0x300000" ;;
  p4) chip=esp32p4; dir="$SP_DIR/idf_p4_waveshare10"; want="0x2000,0x8000,0x10000"; limits="0x2000:0x8000,0x8000:0x9000,0x10000:0x110000" ;;
  *) die "board must be s3 or p4" ;;
esac
if [ $check_only = 0 ]; then
  [ -x "$ESPTOOL" ] || die "esptool not found at $ESPTOOL"
  [ -e "$port" ] || die "port $port does not exist"
fi

# ---- step 1: a green build ----------------------------------------------------------------
res="$SP_DIR/.out/$board.result"
[ -f "$res" ] || die "no build result $res (run spikes/build_spikes.sh $board)"
head -n 1 "$res" | grep -qE "^SPIKE $board PASS( |$)" || die "build result is not PASS: $(head -n 1 "$res")"

# ---- step 2: the three images and their bounds ----------------------------------------------
fa="$dir/build/flasher_args.json"
[ -f "$fa" ] || die "missing $fa"
plan=$(python3 -I - "$fa" "$want" "$limits" <<'PY'
import json, os, sys
fa, want, limits = sys.argv[1], sys.argv[2], sys.argv[3]
d = json.load(open(fa)); base = os.path.dirname(fa)
files = {int(k, 16): os.path.join(base, v) for k, v in d["flash_files"].items()}
offs = ",".join(hex(o) for o in sorted(files))
if offs != want:
    sys.exit("offset set %s, expected %s" % (offs, want))
lim = {int(a, 16): int(b, 16) for a, b in (p.split(":") for p in limits.split(","))}
for o, p in sorted(files.items()):
    if not os.path.isfile(p):
        sys.exit("missing image %s" % p)
    end = o + os.path.getsize(p)
    if end > lim[o]:
        sys.exit("image %s at %s ends at %s, beyond %s" % (os.path.basename(p), hex(o), hex(end), hex(lim[o])))
args = d.get("write_flash_args", [])
print(" ".join(args))
for o, p in sorted(files.items()):
    print("%s %s" % (hex(o), p))
PY
) || die "flasher_args.json check failed"
wf_args=$(printf '%s\n' "$plan" | head -n 1)
images=$(printf '%s\n' "$plan" | tail -n +2 | tr '\n' ' ')
app_img=$(printf '%s\n' "$plan" | grep -E '^0x10000 ' | cut -d ' ' -f 2-)
echo "flash plan: chip=$chip port=${port:-none (check-only)} args=[$wf_args] images=[$images]"

# ---- step 4: backups (S3) or backup and revision check (P4) ----------------------------------
if [ "$board" = s3 ]; then
  if [ $check_only = 1 ]; then
    ck=$(s3_main_check "$ck_file"); rc=$?
    printf '%s\n' "$ck"
    [ $rc = 0 ] || die "$ck_file: the board would not be running the main firmware; no pre-spike reference would be taken"
    echo "CHECK-ONLY OK board=s3 image=$ck_file (the real run would take it as the pre-spike reference and write the spike)"
    exit 0
  fi
  cap="$ROOT/captures/cycle19"
  mkdir -p "$cap" || die "cannot create $cap"
  ts=$(date -u +%Y%m%dT%H%M%SZ)
  reading="$cap/s3-reading-$ts-4MB.bin"
  full="$cap/s3-pre-spike-$ts-4MB.bin"
  nvs="$cap/s3-pre-spike-$ts-nvs.bin"
  fs="$cap/s3-pre-spike-$ts-fs.bin"
  "$ESPTOOL" --chip esp32s3 -p "$port" --before default-reset --after no-reset read-flash 0 0x400000 "$cap/s3-reading-$ts-4MB.bin" || die "4 MB read failed"
  [ "$(stat -c %s "$reading")" = 4194304 ] || die "4 MB image has the wrong size: $(stat -c %s "$reading")"
  ck=$(s3_main_check "$reading"); rc=$?
  printf '%s\n' "$ck"
  if [ $rc != 0 ]; then
    mv -f "$reading" "$cap/s3-refused-$ts-4MB.bin"
    die "the board is not running the main firmware, so this read is no pre-spike reference (kept as $cap/s3-refused-$ts-4MB.bin). Nothing was written; the chip is in download mode. Run spikes/verify_s3_regions.sh $port and the restore of spikes/README.md first"
  fi
  mv "$reading" "$full" || die "cannot rename $reading"
  (cd "$cap" && sha256sum "s3-pre-spike-$ts-4MB.bin" > "s3-pre-spike-$ts-4MB.sha256") || die "sha256 failed"
  echo "backup: $full sha256=$(cut -d ' ' -f 1 "$cap/s3-pre-spike-$ts-4MB.sha256")"
  "$ESPTOOL" --chip esp32s3 -p "$port" --before default-reset --after no-reset read-flash 0x9000 0x7000 "$cap/s3-pre-spike-$ts-nvs.bin" || die "nvs region read failed"
  "$ESPTOOL" --chip esp32s3 -p "$port" --before default-reset --after no-reset read-flash 0x300000 0x100000 "$cap/s3-pre-spike-$ts-fs.bin" || die "fs region read failed"
  cmp -s "$nvs" <(dd if="$full" bs=4096 skip=9 count=7 status=none) || die "nvs region differs from the 4 MB image"
  cmp -s "$fs" <(dd if="$full" bs=4096 skip=768 count=256 status=none) || die "fs region differs from the 4 MB image"
  echo "reference regions: $nvs $fs (equal to the 4 MB image)"
else
  (cd "$ROOT/captures/p4-backup" && sha256sum -c p4-factory-demo-full-32MB.sha256) || die "P4 factory backup hash does not verify"
  range=$(p4_rev_range "$dir/build" "$app_img" 2>&1) || die "image revision range: $range"
  rmin=${range% *}; rmax=${range#* }
  if [ $check_only = 1 ]; then
    idout=$(cat "$ck_file")
  else
    idout=$("$ESPTOOL" --chip esp32p4 -p "$port" --before default-reset --after no-reset chip-id 2>&1) || { printf '%s\n' "$idout"; die "chip-id failed"; }
    printf '%s\n' "$idout"
  fi
  p4_rev_check "$idout" "$rmin" "$rmax"
  if [ $check_only = 1 ]; then
    echo "CHECK-ONLY OK board=p4 output=$ck_file (the real run would write the spike)"
    exit 0
  fi
fi

# ---- step 5: one write of the three images ---------------------------------------------------
# shellcheck disable=SC2086
"$ESPTOOL" --chip "$chip" -p "$port" --before default-reset --after hard-reset write-flash $wf_args $images || die "write-flash failed"
echo "FLASH-SPIKE OK board=$board chip=$chip port=$port"
