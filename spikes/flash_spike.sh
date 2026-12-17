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
#      captures/cycle19/s3-pre-spike-<UTC>-4MB.bin (size 4,194,304 B, sha256 written beside it),
#      then 0x9000+0x7000 (nvs and the boot_app0 gap) and 0x300000+0x100000 (spiffs) are read
#      to ...-nvs.bin and ...-fs.bin; both must equal the same ranges of the 4 MB file.
#      P4: captures/p4-backup/p4-factory-demo-full-32MB.bin must pass `sha256sum -c` inside that
#      directory; the chip revision esptool reads is printed and a revision >= v3.0 stops here.
#   5. One write-flash of the three images of flasher_args.json, then a hard reset into the spike.
# The script contains no erase command; every file it reads from flash is named *.bin
# (git-ignored under captures/: the nvs region holds WiFi credentials in clear text).
#
# ESPTOOL may override the esptool binary (default: ~/.venvs/esptool/bin/esptool, v5.7.0).
set -u
SP_DIR=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$SP_DIR/.." && pwd)
ESPTOOL=${ESPTOOL:-$HOME/.venvs/esptool/bin/esptool}

die() { echo "FLASH-SPIKE STOP: $*" >&2; exit 2; }

[ $# -eq 2 ] || die "usage: flash_spike.sh <s3|p4> <port>"
board=$1; port=$2
case "$board" in
  s3) chip=esp32s3; dir="$SP_DIR/idf_s3_jc4827w543"; want="0x0,0x8000,0x10000"; limits="0x0:0x8000,0x8000:0x9000,0x10000:0x300000" ;;
  p4) chip=esp32p4; dir="$SP_DIR/idf_p4_waveshare10"; want="0x2000,0x8000,0x10000"; limits="0x2000:0x8000,0x8000:0x9000,0x10000:0x110000" ;;
  *) die "board must be s3 or p4" ;;
esac
[ -x "$ESPTOOL" ] || die "esptool not found at $ESPTOOL"
[ -e "$port" ] || die "port $port does not exist"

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
echo "flash plan: chip=$chip port=$port args=[$wf_args] images=[$images]"

# ---- step 4: backups (S3) or backup and revision check (P4) ----------------------------------
if [ "$board" = s3 ]; then
  cap="$ROOT/captures/cycle19"
  mkdir -p "$cap" || die "cannot create $cap"
  ts=$(date -u +%Y%m%dT%H%M%SZ)
  full="$cap/s3-pre-spike-$ts-4MB.bin"
  nvs="$cap/s3-pre-spike-$ts-nvs.bin"
  fs="$cap/s3-pre-spike-$ts-fs.bin"
  "$ESPTOOL" --chip esp32s3 -p "$port" --before default-reset --after no-reset read-flash 0 0x400000 "$cap/s3-pre-spike-$ts-4MB.bin" || die "4 MB read failed"
  [ "$(stat -c %s "$full")" = 4194304 ] || die "4 MB image has the wrong size: $(stat -c %s "$full")"
  (cd "$cap" && sha256sum "s3-pre-spike-$ts-4MB.bin" > "s3-pre-spike-$ts-4MB.sha256") || die "sha256 failed"
  echo "backup: $full sha256=$(cut -d ' ' -f 1 "$cap/s3-pre-spike-$ts-4MB.sha256")"
  "$ESPTOOL" --chip esp32s3 -p "$port" --before default-reset --after no-reset read-flash 0x9000 0x7000 "$cap/s3-pre-spike-$ts-nvs.bin" || die "nvs region read failed"
  "$ESPTOOL" --chip esp32s3 -p "$port" --before default-reset --after no-reset read-flash 0x300000 0x100000 "$cap/s3-pre-spike-$ts-fs.bin" || die "fs region read failed"
  cmp -s "$nvs" <(dd if="$full" bs=4096 skip=9 count=7 status=none) || die "nvs region differs from the 4 MB image"
  cmp -s "$fs" <(dd if="$full" bs=4096 skip=768 count=256 status=none) || die "fs region differs from the 4 MB image"
  echo "reference regions: $nvs $fs (equal to the 4 MB image)"
else
  (cd "$ROOT/captures/p4-backup" && sha256sum -c p4-factory-demo-full-32MB.sha256) || die "P4 factory backup hash does not verify"
  idout=$("$ESPTOOL" --chip esp32p4 -p "$port" --before default-reset --after no-reset chip-id 2>&1) || { printf '%s\n' "$idout"; die "chip-id failed"; }
  printf '%s\n' "$idout"
  rev=$(printf '%s\n' "$idout" | grep -oE 'revision v[0-9]+\.[0-9]+' | head -n 1 | sed 's/revision v//')
  [ -n "$rev" ] || die "no chip revision in the esptool output"
  echo "chip revision: v$rev"
  [ "${rev%%.*}" -lt 3 ] || die "chip revision v$rev >= v3.0: this image is built for revisions below v3.0"
fi

# ---- step 5: one write of the three images ---------------------------------------------------
# shellcheck disable=SC2086
"$ESPTOOL" --chip "$chip" -p "$port" --before default-reset --after hard-reset write-flash $wf_args $images || die "write-flash failed"
echo "FLASH-SPIKE OK board=$board chip=$chip port=$port"
