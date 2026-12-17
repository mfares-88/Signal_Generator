#!/usr/bin/env bash
# spikes/verify_s3_regions.sh <port> - after the S3 spike has run, read the nvs region (with the
# boot_app0 gap, 0x9000+0x7000) and the spiffs region (0x300000+0x100000) again and compare them
# with the newest pre-spike pair written by flash_spike.sh (plan 19 rev 2 5.7, I10, D26).
#
# Prints:  REGIONS nvs=<same|DIFF> fs=<same|DIFF> ref=<pre-spike nvs file>
# Exit 0 only for "same same". On DIFF it prints the full-image restore command (plan 19 11,
# bench row B-S3.4x) and exits 1. Every read uses --after no-reset, so the chip stays in download
# mode and the main firmware never sees a changed region. Exit 2: usage or read error.
#
# ESPTOOL may override the esptool binary (default: ~/.venvs/esptool/bin/esptool, v5.7.0).
set -u
SP_DIR=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$SP_DIR/.." && pwd)
ESPTOOL=${ESPTOOL:-$HOME/.venvs/esptool/bin/esptool}
CAP="$ROOT/captures/cycle19"

die() { echo "VERIFY-REGIONS STOP: $*" >&2; exit 2; }

[ $# -eq 1 ] || die "usage: verify_s3_regions.sh <port>"
port=$1
[ -x "$ESPTOOL" ] || die "esptool not found at $ESPTOOL"
[ -e "$port" ] || die "port $port does not exist"

ref_nvs=$(ls -1 "$CAP"/s3-pre-spike-*-nvs.bin 2>/dev/null | sort | tail -n 1)
[ -n "$ref_nvs" ] || die "no pre-spike reference in $CAP (flash_spike.sh s3 writes it)"
ref_ts=$(basename "$ref_nvs" | sed -E 's/^s3-pre-spike-(.+)-nvs\.bin$/\1/')
ref_fs="$CAP/s3-pre-spike-$ref_ts-fs.bin"
ref_full="$CAP/s3-pre-spike-$ref_ts-4MB.bin"
[ -f "$ref_fs" ] || die "missing $ref_fs"

ts=$(date -u +%Y%m%dT%H%M%SZ)
"$ESPTOOL" --chip esp32s3 -p "$port" --before default-reset --after no-reset read-flash 0x9000 0x7000 "$CAP/s3-post-spike-$ts-nvs.bin" || die "nvs region read failed"
"$ESPTOOL" --chip esp32s3 -p "$port" --before default-reset --after no-reset read-flash 0x300000 0x100000 "$CAP/s3-post-spike-$ts-fs.bin" || die "fs region read failed"

if cmp -s "$ref_nvs" "$CAP/s3-post-spike-$ts-nvs.bin"; then nvs=same; else nvs=DIFF; fi
if cmp -s "$ref_fs" "$CAP/s3-post-spike-$ts-fs.bin"; then fs=same; else fs=DIFF; fi
echo "REGIONS nvs=$nvs fs=$fs ref=$ref_nvs"

if [ "$nvs" = same ] && [ "$fs" = same ]; then
  exit 0
fi
echo "Do NOT upload or boot the main firmware. Restore the whole pre-spike image first (chip is still in download mode):"
echo "  $ESPTOOL --chip esp32s3 -p $port --after no-reset write-flash 0 $ref_full"
echo "then run spikes/verify_s3_regions.sh $port again; only 'same same' allows a reset."
exit 1
