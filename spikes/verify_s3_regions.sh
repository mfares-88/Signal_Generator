#!/usr/bin/env bash
# spikes/verify_s3_regions.sh <port> - after the S3 spike has run, read the nvs region (with the
# boot_app0 gap, 0x9000+0x7000) and the spiffs region (0x300000+0x100000) again and compare them
# with the newest pre-spike pair written by flash_spike.sh (plan 19 rev 2 5.7, I10, D26).
#
# Prints:  REGIONS nvs=<same|DIFF> fs=<same|DIFF> ref=<pre-spike nvs file>
#          REF 4MB=<file> valid=<yes|no> <reason>
#          CYCLE-START nvs=<same|DIFF> fs=<same|DIFF> ...   (informational, see below)
# The reference is valid only when its -4MB.bin exists, is 4,194,304 B, matches its .sha256
# (which names that file), holds the main firmware (same check as flash_spike.sh, G9 F2) and
# its nvs/fs files equal the same ranges of it (G9 F5).
# Exit 0 only for "same same" with a valid reference. On DIFF with a valid reference it prints
# the full-image restore command (plan 19 11, bench row B-S3.4x) and exits 1. With an invalid
# reference it prints a STOP: the pre-spike image must not be written back (it may be missing,
# damaged or a spike), restore captures/cycle19/s3-cycle-start-4MB.bin instead (command printed
# only when that file verifies the same way); exit 1.
# CYCLE-START compares the regions just read with the same ranges of s3-cycle-start-4MB.bin
# (when it verifies). It is informational only: the main firmware legitimately writes NVS.
# Every read uses --after no-reset, so the chip stays in download mode and the main firmware
# never sees a changed region. Exit 2: usage or read error.
#
# Dry run, never opens a port and never calls esptool (the two "read" files are given instead):
#   verify_s3_regions.sh --check-only <post nvs .bin> <post fs .bin> [<capture dir>]
#
# ESPTOOL may override the esptool binary (default: ~/.venvs/esptool/bin/esptool, v5.7.0).
set -u
SP_DIR=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$SP_DIR/.." && pwd)
ESPTOOL=${ESPTOOL:-$HOME/.venvs/esptool/bin/esptool}
CAP="$ROOT/captures/cycle19"

die() { echo "VERIFY-REGIONS STOP: $*" >&2; exit 2; }

# s3_main_check <4 MB image>: copy of the function in flash_spike.sh (keep identical).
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

# image_ok <4 MB image>: exit 0 when the file exists, is 4,194,304 B, its <name>.sha256 (beside
# it, a bare file name) names exactly this file and verifies, and it holds the main firmware.
# Prints the reason either way.
image_ok() {
  local f=$1 d b h ck
  d=$(dirname "$f"); b=$(basename "$f"); h="$d/${b%.bin}.sha256"
  [ -f "$f" ] || { echo "missing $f"; return 1; }
  [ "$(stat -L -c %s "$f")" = 4194304 ] || { echo "$b is $(stat -L -c %s "$f") B, not 4194304"; return 1; }
  [ -f "$h" ] || { echo "missing $h"; return 1; }
  [ "$(wc -l < "$h")" = 1 ] && [ "$(sed -E 's/^[0-9a-f]{64}  //' "$h")" = "$b" ] || { echo "$h does not name exactly $b"; return 1; }
  (cd "$d" && sha256sum -c --status "$(basename "$h")") || { echo "$b does not match $(basename "$h")"; return 1; }
  ck=$(s3_main_check "$f") || { echo "$ck"; return 1; }
  echo "sha256 ok, $ck"
}

# same <file> <4 MB image> <skip 4 KiB blocks> <count>
same() { if cmp -s "$1" <(dd if="$2" bs=4096 skip="$3" count="$4" status=none); then echo same; else echo DIFF; fi; }

check_only=0
if [ "${1:-}" = --check-only ]; then
  check_only=1; shift
  [ $# -eq 2 ] || [ $# -eq 3 ] || die "usage: verify_s3_regions.sh --check-only <post nvs .bin> <post fs .bin> [<capture dir>]"
  post_nvs=$1; post_fs=$2; [ $# -eq 3 ] && CAP=$3
  [ -f "$post_nvs" ] || die "no file $post_nvs"
  [ -f "$post_fs" ] || die "no file $post_fs"
  port="<port>"
else
  [ $# -eq 1 ] || die "usage: verify_s3_regions.sh <port>  |  verify_s3_regions.sh --check-only <nvs.bin> <fs.bin> [<capture dir>]"
  port=$1
  [ -x "$ESPTOOL" ] || die "esptool not found at $ESPTOOL"
  [ -e "$port" ] || die "port $port does not exist"
fi
START="$CAP/s3-cycle-start-4MB.bin"

ref_nvs=$(ls -1 "$CAP"/s3-pre-spike-*-nvs.bin 2>/dev/null | sort | tail -n 1)
[ -n "$ref_nvs" ] || die "no pre-spike reference in $CAP (flash_spike.sh s3 writes it)"
ref_ts=$(basename "$ref_nvs" | sed -E 's/^s3-pre-spike-(.+)-nvs\.bin$/\1/')
ref_fs="$CAP/s3-pre-spike-$ref_ts-fs.bin"
ref_full="$CAP/s3-pre-spike-$ref_ts-4MB.bin"
[ -f "$ref_fs" ] || die "missing $ref_fs"

# The reference: the 4 MB image is proven, and the region files are its ranges.
ref_why=$(image_ok "$ref_full"); ref_valid=$?
if [ $ref_valid = 0 ]; then
  if [ "$(same "$ref_nvs" "$ref_full" 9 7)" != same ] || [ "$(same "$ref_fs" "$ref_full" 768 256)" != same ]; then
    ref_valid=1; ref_why="the nvs/fs reference files are not the ranges of $(basename "$ref_full")"
  fi
fi

if [ $check_only = 0 ]; then
  ts=$(date -u +%Y%m%dT%H%M%SZ)
  post_nvs="$CAP/s3-post-spike-$ts-nvs.bin"; post_fs="$CAP/s3-post-spike-$ts-fs.bin"
  "$ESPTOOL" --chip esp32s3 -p "$port" --before default-reset --after no-reset read-flash 0x9000 0x7000 "$CAP/s3-post-spike-$ts-nvs.bin" || die "nvs region read failed"
  "$ESPTOOL" --chip esp32s3 -p "$port" --before default-reset --after no-reset read-flash 0x300000 0x100000 "$CAP/s3-post-spike-$ts-fs.bin" || die "fs region read failed"
fi

if cmp -s "$ref_nvs" "$post_nvs"; then nvs=same; else nvs=DIFF; fi
if cmp -s "$ref_fs" "$post_fs"; then fs=same; else fs=DIFF; fi
echo "REGIONS nvs=$nvs fs=$fs ref=$ref_nvs"
if [ $ref_valid = 0 ]; then echo "REF 4MB=$ref_full valid=yes $ref_why"; else echo "REF 4MB=$ref_full valid=no $ref_why"; fi

start_why=$(image_ok "$START"); start_valid=$?
if [ $start_valid = 0 ]; then
  echo "CYCLE-START nvs=$(same "$post_nvs" "$START" 9 7) fs=$(same "$post_fs" "$START" 768 256) ref=$START (informational: the main firmware writes NVS during normal use)"
else
  echo "CYCLE-START not compared: $start_why"
fi

if [ "$nvs" = same ] && [ "$fs" = same ] && [ $ref_valid = 0 ]; then
  exit 0
fi
if [ $ref_valid = 0 ]; then
  echo "Do NOT upload or boot the main firmware. Restore the whole pre-spike image first (chip is still in download mode):"
  echo "  $ESPTOOL --chip esp32s3 -p $port --after no-reset write-flash 0 $ref_full"
  echo "then run spikes/verify_s3_regions.sh $port again; only 'same same' allows a reset."
  exit 1
fi
echo "VERIFY-REGIONS STOP: the pre-spike reference is not usable ($ref_why)."
echo "Do NOT write $ref_full back, do NOT reset, do NOT upload or boot the main firmware (chip is still in download mode)."
if [ $start_valid = 0 ]; then
  echo "Restore from the cycle-start image instead (firmware, settings, patterns and WiFi as before cycle 19):"
  echo "  $ESPTOOL --chip esp32s3 -p $port --after no-reset write-flash 0 $START"
  echo "then the normal upload of the main firmware and STAT against B-PRE.2 (spikes/README.md)."
else
  echo "VERIFY-REGIONS STOP: $START does not verify either ($start_why): no proven restore image. Leave the board in download mode and report."
fi
exit 1
