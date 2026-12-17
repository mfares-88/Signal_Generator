#!/usr/bin/env bash
# idf/tools/lv_conf_parity.sh [build_dir] - row D.10 of plan 21: the LVGL configuration the P4 image
# is built with equals the simulator's (loop A), macro by macro.
#
# Method: lvgl/src/lv_conf_internal.h (which includes the configuration named by LV_CONF_PATH and
# resolves every LV_* option, Kconfig values included on the device) is preprocessed twice with -dM:
#   P4   with the exact command of an LVGL source of the P4 build (compile_commands.json; compiler,
#        defines incl. LV_CONF_PATH=boards/<board>/lv_conf_board.h, ESP_PLATFORM, sdkconfig.h)
#   SIM  with the host compiler and the simulator's define LV_CONF_PATH=sim/lvgl/lv_conf_sim.h
#        (sim/lvgl/CMakeLists.txt:17), over the same LVGL tree (F5: the trees are identical)
# and every macro whose name begins with LV_ is compared by name and value.
#
# Prints: LVPARITY diff=<n> allowed=<n> [names=<the differing names>]
#   allowed  differing names in ALLOWED (plan 21 D.10: the assert handler, the pool hook and the
#            path of the configuration file) whose two values are still the expected ones below
#   diff     every other differing name, plus every ALLOWED name whose P4 or SIM value is not its
#            expected value (an allowed name may differ only in the known way; gate V)
# Expected values of the ALLOWED names (P4 | SIM; "-" = not defined):
#   LV_ASSERT_HANDLER          while(1);                           | abort();
#   LV_ASSERT_HANDLER_INCLUDE  <stdint.h>                          | <stdlib.h>
#   LV_MEM_POOL_INCLUDE        "lv_pool_alloc.h"                   | -
#   LV_MEM_POOL_ALLOC          sg_lv_pool_alloc                    | -
#   LV_CONF_PATH               <repo>/boards/<board>/lv_conf_board.h | <repo>/sim/lvgl/lv_conf_sim.h
#   <board> is the build directory's name without its -bench / -fault suffix.
# Values are compared after expansion: a device value that names a Kconfig symbol (CONFIG_*) is
# replaced by that symbol's value from the same preprocessor run, and character constants are
# compared as numbers ('\0' = 0), as the preprocessor and compiler see them.
# Not compared (they select WHICH file is the configuration, they are not configuration values, and
# both are inert once LV_CONF_PATH is defined, lv_conf_internal.h:50-57):
#   LV_CONF_BOARD_H, LV_CONF_SIM_H     include guards of the two wrapper files
#   LV_CONF_INCLUDE_SIMPLE             defined by LVGL's ESP-IDF CMake (env_support/cmake/esp.cmake)
#   LV_CONF_SKIP                       from the LVGL Kconfig default CONFIG_LV_CONF_SKIP=y
# Exit 0 when diff=0, else 1.
set -u
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
BD="${1:-$REPO/idf/build/waveshare_p4_10in}"
[[ -d "$BD" ]] && BD="$(cd "$BD" && pwd)"   # absolute: the P4 command runs in another directory
LVGL="$REPO/idf/managed_components/lvgl__lvgl"
CC="${HOST_CC:-gcc}"
ALLOWED="LV_ASSERT_HANDLER LV_ASSERT_HANDLER_INCLUDE LV_MEM_POOL_INCLUDE LV_MEM_POOL_ALLOC LV_CONF_PATH"
GUARDS="LV_CONF_BOARD_H LV_CONF_SIM_H LV_CONF_INCLUDE_SIMPLE LV_CONF_SKIP"
BOARD="$(basename "$BD")"
BOARD="${BOARD%-bench}"
BOARD="${BOARD%-fault}"

[[ -f "$BD/compile_commands.json" ]] || { echo "LVPARITY diff=? allowed=? msg=no-compile_commands"; exit 1; }
[[ -f "$LVGL/src/lv_conf_internal.h" ]] || { echo "LVPARITY diff=? allowed=? msg=no-lvgl"; exit 1; }
WORK="$BD/lv_conf_parity"
mkdir -p "$WORK"
printf '#include "%s/src/lv_conf_internal.h"\n' "$LVGL" > "$WORK/probe.c"

# P4: the command of lv_obj.c with its output and input replaced.
python3 - "$BD/compile_commands.json" "$WORK/probe.c" "$WORK/p4.cmd" <<'PY' || { echo "LVPARITY diff=? allowed=? msg=no-lvgl-command"; exit 1; }
import json, shlex, sys
cc = json.load(open(sys.argv[1]))
e = next(x for x in cc if x["file"].endswith("lvgl__lvgl/src/core/lv_obj.c"))
args = shlex.split(e["command"])
out, skip = [], False
for a in args:
    if skip:
        skip = False
        continue
    if a in ("-o", "-c", "-MF", "-MT"):
        skip = True
        continue
    if a in ("-MD", "-MMD") or a == e["file"]:
        continue
    out.append(a)
out += ["-dM", "-E", sys.argv[2]]
open(sys.argv[3], "w").write(e["directory"] + "\n" + shlex.join(out) + "\n")
PY
( cd "$(head -1 "$WORK/p4.cmd")" && eval "$(tail -1 "$WORK/p4.cmd")" ) > "$WORK/p4.macros" 2>"$WORK/p4.err" \
  || { echo "LVPARITY diff=? allowed=? msg=p4-preprocess-failed"; exit 1; }
grep -q '^#define LV_' "$WORK/p4.macros" || { echo "LVPARITY diff=? allowed=? msg=p4-preprocess-empty"; exit 1; }

"$CC" -dM -E -std=gnu11 -I"$LVGL" "-DLV_CONF_PATH=$REPO/sim/lvgl/lv_conf_sim.h" \
  "$WORK/probe.c" > "$WORK/sim.macros" 2>"$WORK/sim.err" \
  || { echo "LVPARITY diff=? allowed=? msg=sim-preprocess-failed"; exit 1; }

python3 - "$WORK/p4.macros" "$WORK/sim.macros" "$ALLOWED" "$GUARDS" "$REPO" "$BOARD" <<'PY'
import re, sys
def load(p):
    d = {}
    for ln in open(p):
        m = re.match(r'#define (LV_[A-Za-z0-9_]*)(\([^)]*\))?(?: (.*))?$', ln.rstrip("\n"))
        if m:
            d[m.group(1)] = ((m.group(2) or "") + " " + (m.group(3) or "")).strip()
    return d
def loadall(p):
    d = {}
    for ln in open(p):
        m = re.match(r'#define ([A-Za-z_][A-Za-z0-9_]*) (.*)$', ln.rstrip("\n"))
        if m:
            d[m.group(1)] = m.group(2)
    return d
p4, sim = load(sys.argv[1]), load(sys.argv[2])
p4all = loadall(sys.argv[1])
def norm(v, table):
    if v is None:
        return None
    for _ in range(8):
        m = re.fullmatch(r'\(?(CONFIG_[A-Za-z0-9_]+)\)?', v.strip())
        if not m or m.group(1) not in table:
            break
        v = table[m.group(1)]
    v = v.strip()
    c = re.fullmatch(r"'(\\0|\\x[0-9a-fA-F]+|[^'\\])'", v)
    if c:
        t = c.group(1)
        v = "0" if t == "\\0" else (str(int(t[2:], 16)) if t.startswith("\\x") else str(ord(t)))
    n = re.fullmatch(r'\(?(-?)(0x[0-9a-fA-F]+|[0-9]+)[uUlL]*\)?', v)
    if n:
        v = str(int(n.group(1) + n.group(2), 0))
    return v
p4 = {k: norm(v, p4all) for k, v in p4.items()}
sim = {k: norm(v, {}) for k, v in sim.items()}
allowed, guards = set(sys.argv[3].split()), set(sys.argv[4].split())
repo, board = sys.argv[5], sys.argv[6]
EXPECTED = {   # name: (P4 value, SIM value); None = not defined
    "LV_ASSERT_HANDLER": ("while(1);", "abort();"),
    "LV_ASSERT_HANDLER_INCLUDE": ("<stdint.h>", "<stdlib.h>"),
    "LV_MEM_POOL_INCLUDE": ('"lv_pool_alloc.h"', None),
    "LV_MEM_POOL_ALLOC": ("sg_lv_pool_alloc", None),
    "LV_CONF_PATH": (repo + "/boards/" + board + "/lv_conf_board.h", repo + "/sim/lvgl/lv_conf_sim.h"),
}
assert set(EXPECTED) == allowed, "ALLOWED and EXPECTED name different macros"
names = sorted(n for n in set(p4) | set(sim) if n not in guards and p4.get(n) != sim.get(n))
unexpected = sorted(n for n in allowed if (p4.get(n), sim.get(n)) != EXPECTED[n])
bad = sorted(set(n for n in names if n not in allowed) | set(unexpected))
ok = [n for n in names if n in allowed and n not in unexpected]
line = "LVPARITY diff=%d allowed=%d compared=%d" % (len(bad), len(ok), len(set(p4) | set(sim)))
if bad:
    line += " names=" + ",".join(bad)
print(line)
for n in bad:
    exp = (" expected p4=%r sim=%r" % EXPECTED[n]) if n in EXPECTED else ""
    print("  %s: p4=%r sim=%r%s" % (n, p4.get(n), sim.get(n), exp), file=sys.stderr)
sys.exit(1 if bad else 0)
PY
