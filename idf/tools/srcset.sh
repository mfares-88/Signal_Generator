#!/usr/bin/env bash
# idf/tools/srcset.sh [build_dir] - row D.11 of plan 21: which files of the S3 image are not
# compiled into the P4 image, and which stubs stand in for them.
#
# S3 source set (plan 21 §6.2): the .cpp files under the directories of platformio.ini's
# build_src_filter (src/ via +<*>, the core/ directories and boards/jc4827w543/ named there) and
# under every directory of lib/ (PlatformIO compiles those as libraries). Compared with the files
# of <build_dir>/compile_commands.json.
#
# Prints: SRCSET s3=<n> missing=<n> expected=<n> unexpected=<n> extra_missing=<n> stubs=<file:awaiting <gate>|cut <id>,...>
#   missing         S3 files not compiled for the P4
#   expected        the not-compiled list of plan 21 §6.2 at this gate (NOT_COMPILED below)
#   unexpected      listed files that ARE compiled (the list is stale)
#   extra_missing   missing files that are not in the list (a new shared file not yet in sg_app)
# Exit 0 when missing == expected and unexpected == extra_missing == 0, else 1.
set -u
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
BD="${1:-$REPO/idf/build/waveshare_p4_10in}"

# Plan 21 §6.2 / D.11: nine files, plus CaptureRecorder.cpp until gate B4.
NOT_COMPILED=(
  src/main.cpp
  boards/jc4827w543/board_jc4827w543.cpp
  boards/jc4827w543/display_jc4827w543.cpp
  lib/wifi_link/cmd_dispatch.cpp
  lib/wifi_link/wifi_creds.cpp
  lib/wifi_link/wifi_link.cpp
  lib/ui_lvgl/serial_cli.cpp
  lib/storage/LittleFSInit.cpp
  lib/ckp_capture/EdgePulseCapture.cpp
  lib/ckp_capture/CaptureRecorder.cpp      # until gate B4 (capture_none.cpp stands in)
)
# Stub files of the P4 build and why they are there.
STUBS=(
  "platform/esp/sg_platform/capture_none.cpp|awaiting B4"
  "platform/esp/sg_platform/fs_none.cpp|cut C-FS"
)

[[ -f "$BD/compile_commands.json" ]] || { echo "SRCSET s3=? missing=? msg=no-compile_commands"; exit 1; }

python3 - "$REPO" "$BD/compile_commands.json" "${#NOT_COMPILED[@]}" "${NOT_COMPILED[@]}" -- "${STUBS[@]}" <<'PY'
import json, os, re, sys
repo, cc_path, n = sys.argv[1], sys.argv[2], int(sys.argv[3])
listed = sys.argv[4:4 + n]
stubs = [s.split("|", 1) for s in sys.argv[4 + n + 1:]]

ini = open(os.path.join(repo, "platformio.ini")).read()
m = re.search(r'^build_src_filter\s*=\s*(.*)$', ini, re.M)
dirs = []
for tok in re.findall(r'\+<([^>]*)>', m.group(1) if m else ""):
    if tok == "*":
        dirs.append("src")
    else:
        dirs.append(os.path.normpath(os.path.join("src", tok)))
dirs.append("lib")

s3 = set()
for d in dirs:
    root = os.path.join(repo, d)
    for dp, dn, fn in os.walk(root):
        for f in fn:
            if f.endswith(".cpp"):
                s3.add(os.path.relpath(os.path.join(dp, f), repo))

built = set()
for e in json.load(open(cc_path)):
    f = os.path.normpath(e["file"])
    if f.startswith(repo + "/"):
        built.add(os.path.relpath(f, repo))

missing = sorted(s3 - built)
unexpected = sorted(x for x in listed if x in built)
extra = sorted(x for x in missing if x not in listed)
not_found = sorted(x for x in listed if x not in s3)
stub_txt = ",".join("%s:%s" % (os.path.basename(p), why) for p, why in stubs if p in built)
print("SRCSET s3=%d missing=%d expected=%d unexpected=%d extra_missing=%d stubs=%s"
      % (len(s3), len(missing), len(listed), len(unexpected), len(extra), stub_txt or "-"))
for x in missing:
    print("  missing: " + x + ("" if x in listed else "   <- NOT IN THE LIST"), file=sys.stderr)
for x in unexpected:
    print("  listed but compiled: " + x, file=sys.stderr)
for x in not_found:
    print("  listed but not in the S3 set: " + x, file=sys.stderr)
ok = len(missing) == len(listed) and not unexpected and not extra and not not_found
sys.exit(0 if ok else 1)
PY
