#!/usr/bin/env bash
# Cycle 18 acceptance checks (plan 18 rev 2, section 8). The commands live here so that nothing
# is copied out of a markdown table.
#
#   acceptance.sh <ID>       run one check; prints its output lines (and "count=<n>" where the
#                            plan states a count)
#   acceptance.sh list       print the IDs
#   acceptance.sh selftest   positive and negative controls for the patterns and filters below
#
# The tree that is checked is the one THIS FILE lives in (two directories up), whatever the
# current directory is. Call the copy inside the cycle-18 worktree to check the worktree.
#
# A check never decides PASS/FAIL itself: the expected output is stated in the plan.
# A check whose subject is not built yet prints "missing: <path>" and exits 3. That is a
# NOT-RUN, never a pass.
#
# Environment: C18_BASE the cycle baseline (default: tag c18-base, else the merge base with
# claude/loving-bell-nf5984, else 9b705e9); EMSDK (default $HOME/emsdk); PIPELINE_OUT.
set -u
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd) || exit 2
cd -- "$ROOT" || exit 2
git rev-parse --is-inside-work-tree >/dev/null 2>&1 || { echo "not a git work tree: $ROOT" >&2; exit 2; }
if [ -n "${C18_BASE:-}" ]; then BASE=$C18_BASE
elif git rev-parse -q --verify 'c18-base^{commit}' >/dev/null 2>&1; then BASE=c18-base
else BASE=$(git merge-base HEAD claude/loving-bell-nf5984 2>/dev/null) || BASE=9b705e9
fi
EMSDK_DIR=${EMSDK:-$HOME/emsdk}
EMXX=$EMSDK_DIR/upstream/emscripten/em++
EM_PIN=7.0.5
PW_PIN=1.66.0
ELF=.pio/build/esp32-s3-n4r8/firmware.elf
OUT=${PIPELINE_OUT:-.pipeline}
ABI=contracts/editor/wasm_abi.json
WASM=studio/wasm/siggen_core.wasm
PURITY=test/check_core_purity.py
export PATH="$ROOT/.venv/bin:$HOME/.platformio/packages/toolchain-xtensa-esp-elf/bin:$PATH"

# Files cycle 18 may create or edit (plan 18, section 5). Everything else is out of territory:
# cycle 17's plan and reports, plan 18.a, the master plan, AGENTS.md, graphify-out, .claude/agents
# and .claude/settings* included. Shared files are also checked line by line (K.6 to K.10).
RE_ALLOW='^(contracts/editor/|contracts/profile_json/|contracts/fixtures/edit_ops/|contracts/fixtures/profile_json/|contracts/signal_model/README\.md$|contracts/signal_model/reference_model\.py$|core/sig_model/Status\.h$|core/sig_codec/ProfileJson\.(h|cpp)$|core/sig_edit/|adapters/wasm/|tools/wasm/|tools/run_pipeline\.sh$|studio/|test/test_sig_json\.cpp$|test/test_sig_edit_[a-z_]+\.cpp$|test/test_wasm_surface\.cpp$|test/sig_(edit|json)_fixture\.h$|test/test_sig_model\.cpp$|test/check_core_purity\.py$|test/native_tests\.manifest$|\.gitignore$|\.gitattributes$|\.graphifyignore$|\.claude/skills/(studio-verify|run-pipeline)/SKILL\.md$|_1\.Plans/18\.EditorCore-WASM-Studio_plan\.md$|_1\.Plans/\.cycle18-reports/|_2\.Outcomes/18\.[A-Za-z0-9._-]+$|_3\.User-Verification-Instructions/18\.[A-Za-z0-9._-]+$)'
# The source set of the S3 image (platformio.ini build_src_filter and lib discovery).
S3_SET=(platformio.ini partitions_signalgen.csv src lib boards ports include core/app_core)
# Editor, JSON codec and WASM surface symbols: none may be in the S3 image.
RE_S3SYM=' (sig::edit::|sig::profileToJson|sig::profileFromJson|sg_[a-z0-9_]+)'
# tools/run_pipeline.sh: the lines cycle 18 may add or replace (besides the loop B function).
RE_PIPE18='PARTIAL|n_partial|Loop B \(--studio\)|loop not built \(Phases 5-6\)|emit_line B studio|run_loop B studio'
PURITY_OLD='-ALLOWED_DIRS = {"sig_model", "sig_compile", "sig_codec", "app_core"}'
PURITY_NEW='+ALLOWED_DIRS = {"sig_model", "sig_compile", "sig_codec", "app_core", "sig_edit"}'
C18_TESTS='test_edit_reference test_sig_edit_ops test_sig_edit_session test_sig_json test_wasm_surface'
# Profile knowledge that must not appear in the Studio's own JavaScript (plan 18, I6). Perl
# regular expressions, applied to the code with comments removed (strings are kept).
RE_JS_JSON='\bJSON\b|\.json\s*\('
RE_JS_WORD='(?i)0x3fff|0x4000|\b1638[34]\b|>>>?\s*14\b|<<\s*14\b'
RE_JS_STATUS='\b(BadArgument|BadTable|TooManyEvents|BadEvents|NoChannel|BadKey|BadText|BadMode|BadSensor|BadTeeth|BadDuty|TooFine|BadRuns|BadEdges|PoolOverflow|NotCanonical|VrToothTooNarrow|VrOverlap|Rec(TooShort|BadMagic|BadVersion|BadCrc|BadLayout|TooLong)|Json(Syntax|Shape|Version|TooLong))\b|["\x27\x60]Ok["\x27\x60]'
RE_JS_STNUM='\b(st|status|rc|code|err)\w*\s*[!=]==?\s*[1-9]|\b[1-9][0-9]*\s*[!=]==?\s*(st|status|rc|code|err)\w*|\bcase\s+[0-9]+\s*:'
RE_JS_UNITS='(?i)\b65535\b|0xffff\b|\b3276[78]\b|0x8000\b|<<\s*1[56]\b|\b(360|720)\b'
RE_JS_UNITS_VIEW='(?i)\b65536\b|0x10000\b'
RE_JS_URL='https?://'
RE_JS_OUTSIDE='(from|import)\s*\(?\s*["\x27\x60]\.\./'
RE_HTML_SCRIPT_OK='^<script( type="module")? src="(\./)?src/[A-Za-z0-9_./-]+"( type="module")?>$'
RE_HTML_INLINE='[[:space:]]on[a-z]+[[:space:]]*=|javascript:'
RE_PW_SKIP='\.(skip|fixme|only)\(|test\.describe\.(skip|only|fixme)'
RE_ADAPTER_PP='^[[:space:]]*#[[:space:]]*(if|ifdef|ifndef|elif|else|endif|define)\b|emscripten|EMSCRIPTEN'

FROZEN=(
  "contracts/fixtures/builtin_events/builtin_events.json bb161406bd02a0c47f74831e79557d34742cb9f3e6400991366346230bcfc768"
  "contracts/fixtures/builtin_tables/builtin_tables.json d881886aec39c63cffa85caf4dc51dca39856eaf6b479d582a9abfb8c90c36bc"
  "contracts/fixtures/profile_records/profile_records.json dcc5c4be0fd555c0211a5a89002e180491f77bd3202978123659b092a254f5e2"
)
CORE_HDRS=(core/sig_codec/ProfileJson.h core/sig_edit/Ops.h core/sig_edit/Session.h core/sig_edit/View.h core/sig_edit/Tool.h)
CORE_SRCS=(core/sig_model/Profile.cpp core/sig_codec/Crc32.cpp core/sig_codec/Record.cpp core/sig_compile/Events.cpp core/sig_compile/Compile.cpp)
EDIT_SRCS=(core/sig_edit/Ops.cpp core/sig_edit/Session.cpp core/sig_edit/View.cpp core/sig_edit/Tool.cpp)
SAN=(-std=c++17 -Wall -Wextra -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Icore -Itest)

# stdin: lines. Prints them, then "count=<n>". No tee: output order is kept when stdout is a file.
count() { local n=0 l; while IFS= read -r l || [ -n "$l" ]; do printf '%s\n' "$l"; n=$((n + 1)); done; printf 'count=%s\n' "$n"; }
# need <path>...: exits 3 with "missing: <path>" for the first path that does not exist.
need() { local f; for f in "$@"; do [ -e "$f" ] || { echo "missing: $f"; exit 3; }; done; }
sha() { sha256sum "$1" | cut -d' ' -f1; }
changed_paths() { { git diff --name-only "$BASE"; git ls-files --others --exclude-standard; } | sort -u; }
# stdin: a `git diff -U0`. Prints the changed lines (headers removed).
diff_lines() { grep -E '^[-+]' | grep -vE '^(--- |\+\+\+ )'; }
# stdin: diff_lines of the purity checker. Prints every changed line except the one allowed pair.
purity_extra() { grep -vxF -e "$PURITY_OLD" -e "$PURITY_NEW"; }
# stdin: tools/run_pipeline.sh. Prints it without the loop B function and without cycle 18's lines.
pipe_filter() { sed -E '/^# -{20,} loop B$/,/^# -{20,} main$/{/^# -{20,} main$/!d}' | grep -vE "$RE_PIPE18"; }
js_src() { find studio/src -type f \( -name '*.js' -o -name '*.mjs' \) 2>/dev/null | sort; }
# js_code <file>...: "file:line:code" for every code line; // and /* */ comments are removed,
# string and template literals are kept. A continuation line such as "* 65536" stays code.
js_code() {
  python3 -I -S -c '
import sys
def strip(t):
    out, i, n, q = [], 0, len(t), None
    while i < n:
        c = t[i]; d = t[i + 1] if i + 1 < n else ""
        if q:
            out.append(c)
            if c == "\\" and i + 1 < n:
                out.append(d); i += 2; continue
            if c == q: q = None
            i += 1
        elif c in "\"\x27`":
            q = c; out.append(c); i += 1
        elif c == "/" and d == "/":
            while i < n and t[i] != "\n": i += 1
        elif c == "/" and d == "*":
            i += 2
            while i < n and not (t[i] == "*" and i + 1 < n and t[i + 1] == "/"):
                if t[i] == "\n": out.append("\n")
                i += 1
            i += 2
        else:
            out.append(c); i += 1
    return "".join(out)
for f in sys.argv[1:]:
    with open(f, encoding="utf-8", errors="replace") as fh:
        for k, l in enumerate(strip(fh.read()).split("\n"), 1):
            if l.strip(): print("%s:%d:%s" % (f, k, l))
' "$@"
}
# js_hits <perl-regex>: code lines of studio/src whose code part matches.
js_hits() { local s; s=$(js_src); [ -n "$s" ] || return 0; js_code $s | RE="$1" perl -ne '($f,$l,$c)=split(/:/,$_,3); print if $c =~ /$ENV{RE}/'; }
pm() { RE="$1" perl -e 'exit(($ARGV[0] =~ /$ENV{RE}/) ? 0 : 1)' -- "$2"; }
html_scripts() { grep -oE '<script[^>]*>' "$1"; }

id=${1:-}
case $id in
  list) grep -oE '^  [A-Za-z0-9.]+\)' "$0" | tr -d ' )' | tr '\n' ' '; echo ;;
  where) echo "root=$ROOT"; echo "base=$BASE $(git rev-parse --short "$BASE" 2>/dev/null)"; echo "branch=$(git branch --show-current)" ;;

  # ---- T0: toolchain (gate G0) ------------------------------------------------------------
  T0.1) need "$EMXX"; "$EMXX" --version | head -1 | grep -oE '[0-9]+\.[0-9]+\.[0-9]+' | head -1 | sed 's/^/emcc=/'
        echo "pin=$EM_PIN" ;;
  T0.2) node --version | sed 's/^/node=/'; node -e 'process.exit(Number(process.versions.node.split(".")[0]) >= 20 ? 0 : 1)' && echo node_ok=1 || echo node_ok=0 ;;
  T0.3) # core/ builds unchanged to a standalone WASM with no import; the 13 golden records decode and compile
        need "$EMXX"
        t=$(mktemp -d) || exit 2
        cat > "$t/trial.cpp" <<'EOF'
#include <stddef.h>
#include <stdint.h>
#include "sig_codec/Record.h"
#include "sig_compile/Compile.h"
#include "sig_model/Profile.h"
namespace { uint8_t g_io[8192]; sig::Profile g_p; sig::EdgeEvent g_ev[4096]; size_t g_n; }
extern "C" {
uint8_t* t_io() { return g_io; }
int t_decode(uint32_t len) { return int(sig::decodeProfile(g_io, len, &g_p)); }
int t_compile() { sig::CompileInfo i{}; sig::Status s = sig::compileProfile(g_p, sig::CompileOptions{}, g_ev, 4096, &i); g_n = i.count; return int(s); }
uint32_t t_count() { return uint32_t(g_n); }
}
EOF
        cat > "$t/run.mjs" <<'EOF'
import { readFileSync } from 'node:fs';
const m = new WebAssembly.Module(readFileSync(process.argv[2]));
const x = new WebAssembly.Instance(m, {}).exports;
if (x._initialize) x._initialize();
const fx = JSON.parse(readFileSync(process.argv[3], 'utf8'));
let ok = 0;
for (const r of fx.records) {
  const b = Buffer.from(r.record_hex, 'hex');
  new Uint8Array(x.memory.buffer).set(b, x.t_io());
  if (x.t_decode(b.length) === 0 && x.t_compile() === 0 && x.t_count() >= 1) ok++;
}
console.log(`imports=${WebAssembly.Module.imports(m).length} bytes=${readFileSync(process.argv[2]).length} goldens_ok=${ok}/${fx.records.length} pages=${x.memory.buffer.byteLength / 65536}`);
EOF
        if "$EMXX" -std=c++17 -O2 -fno-exceptions -fno-rtti -Wall -Wextra -Werror -Icore "$t/trial.cpp" "${CORE_SRCS[@]}" \
             --no-entry -sSTANDALONE_WASM=1 -sINITIAL_MEMORY=2097152 -sSTACK_SIZE=65536 -sALLOW_MEMORY_GROWTH=0 \
             -sEXPORTED_FUNCTIONS=_t_io,_t_decode,_t_compile,_t_count -o "$t/trial.wasm" > "$t/build.log" 2>&1; then
          node "$t/run.mjs" "$t/trial.wasm" contracts/fixtures/profile_records/profile_records.json
        else
          echo "build failed: $(grep -m1 -E 'error' "$t/build.log")"
        fi
        rm -rf -- "$t" ;;
  T0.4) # Playwright and its Chromium are installed for the Studio (after G4a)
        need studio/package.json studio/node_modules/@playwright/test/package.json
        node -e 'console.log("playwright=" + require("./studio/node_modules/@playwright/test/package.json").version)'
        echo "pin=$PW_PIN"
        ( cd studio && node -e 'const { chromium } = require("@playwright/test"); const p = chromium.executablePath(); console.log("chromium=" + (require("fs").existsSync(p) ? "present" : "absent"))' ) ;;
  T0.5) command -v pio >/dev/null 2>&1 && pio --version | sed 's/^/pio=/' || echo "pio=absent" ;;

  # ---- K: territory and frozen things ------------------------------------------------------
  K.1) # paths changed since BASE (tracked or new) outside the cycle-18 territory
       changed_paths | grep -vE "$RE_ALLOW" | count ;;
  K.2) # no editor, JSON codec or WASM surface symbol in the S3 image (valid after loop D)
       need "$ELF"; xtensa-esp-elf-nm -C "$ELF" | grep -E "$RE_S3SYM" | count ;;
  K.3) # the source set of the S3 image is untouched (cycle-18 worktree only)
       git diff --numstat "$BASE" -- "${S3_SET[@]}" | count ;;
  K.4) # the three fixtures of cycles 12-13 are byte-identical
       for row in "${FROZEN[@]}"; do set -- $row; [ "$(sha "$1")" = "$2" ] && echo "ok $1" || echo "CHANGED $1"; done | count ;;
  K.5) grep -cvE '^[[:space:]]*(#|$)' test/native_tests.manifest | sed 's/^/manifest_entries=/' ;;
  K.6) # the purity checker: the one ALLOWED_DIRS line and nothing else (FRAME_LIMIT, include list, rules)
       git diff -U0 "$BASE" -- "$PURITY" | diff_lines | wc -l | sed 's/^ */changed_lines=/'
       git diff -U0 "$BASE" -- "$PURITY" | diff_lines | purity_extra | count ;;
  K.7) # tools/run_pipeline.sh: outside the loop B function and cycle 18's own lines nothing differs
       diff <(git show "$BASE:tools/run_pipeline.sh" | pipe_filter) <(pipe_filter < tools/run_pipeline.sh) | grep -E '^[<>]' | count ;;
  K.8) # append-only files: no line removed; the manifest gains cycle 18's five entries only
       for f in test/native_tests.manifest .gitignore .gitattributes .graphifyignore; do
         git diff -U0 "$BASE" -- "$f" | diff_lines | grep -E '^-' | sed "s|^|$f: |"
       done | count
       echo "added_tests=$(git diff -U0 "$BASE" -- test/native_tests.manifest | diff_lines | grep -E '^\+[[:space:]]*[A-Za-z_]' | cut -d'|' -f1 | tr -d '+ \t' | sort | tr '\n' ' ' | sed 's/ $//')"
       echo "want_tests=$C18_TESTS" ;;
  K.9) # files where only the four Json statuses may appear in changed lines
       for f in core/sig_model/Status.h contracts/signal_model/reference_model.py contracts/signal_model/README.md test/test_sig_model.cpp; do
         git diff -U0 "$BASE" -- "$f" | diff_lines | grep -v 'Json' | sed "s|^|$f: |"
       done | count ;;
  K.10) # the run-pipeline skill: row A (cycle 17) is not touched
        git diff -U0 "$BASE" -- .claude/skills/run-pipeline/SKILL.md | diff_lines | grep -E '^[-+]\| A - ' | count ;;

  # ---- C1: contract gate (G1) --------------------------------------------------------------
  C1.1) need core/sig_model/Status.h
        grep -cE 'Json(Syntax = 50|Shape = 51|Version = 52|TooLong = 53)' core/sig_model/Status.h | sed 's/^/enumerators=/'
        grep -cE 'case Status::Json(Syntax|Shape|Version|TooLong): return "Json(Syntax|Shape|Version|TooLong)";' core/sig_model/Status.h | sed 's/^/names=/' ;;
  C1.2) need contracts/editor/reference_edit.py
        python3 -I -S contracts/signal_model/reference_model.py --check-fixtures | tail -1
        python3 -I -S contracts/editor/reference_edit.py --selfcheck | tail -1
        python3 -I -S contracts/editor/reference_edit.py --check-fixtures | tail -1 ;;
  C1.3) # each new fixture equals the SHA-256 printed in its README
        need contracts/fixtures/edit_ops/edit_ops.json contracts/fixtures/edit_ops/README.md \
             contracts/fixtures/profile_json/profile_json.json contracts/fixtures/profile_json/README.md
        for d in edit_ops profile_json; do
          want=$(grep -oE '[0-9a-f]{64}' "contracts/fixtures/$d/README.md" | head -1)
          [ -n "$want" ] && [ "$(sha "contracts/fixtures/$d/$d.json")" = "$want" ] && echo "ok $d" || echo "MISMATCH $d"
        done | count ;;
  C1.4) # every new core header compiles on its own
        need "${CORE_HDRS[@]}"
        for h in "${CORE_HDRS[@]}"; do
          if printf '#include "%s"\n' "${h#core/}" | g++ -std=c++17 -x c++ -fsyntax-only -Wall -Wextra -Werror -Icore - 2>/dev/null; then echo "ok $h"; else echo "FAIL $h"; fi
        done | count ;;
  C1.5) python3 -I -S "$PURITY" | tail -2 ;;
  C1.6) need "$ABI"
        python3 -I -S -c 'import json,sys; d=json.load(open(sys.argv[1])); n=[e["name"] for e in d["exports"]]; print("abi_version=%d exports=%d unique=%d imports=%d" % (d["abi_version"], len(n), len(set(n)), len(d["imports"])))' "$ABI" ;;
  C1.7) need contracts/fixtures/profile_json/golden
        ls contracts/fixtures/profile_json/golden/*.json 2>/dev/null | count ;;
  C1.8) # the fixture sections the plan requires, with their row counts
        need contracts/fixtures/edit_ops/edit_ops.json contracts/fixtures/profile_json/profile_json.json
        for s in ops drags sessions views pre range; do printf '%s=%s ' "$s" "$(grep -cE "^[[:space:]]*\{\"section\": \"$s\"" contracts/fixtures/edit_ops/edit_ops.json)"; done; echo
        for s in golden accept reject; do printf '%s=%s ' "$s" "$(grep -cE "^[[:space:]]*\{\"section\": \"$s\"" contracts/fixtures/profile_json/profile_json.json)"; done; echo ;;

  # ---- U: unit runs of one agent (parallel phase: no pipeline, no whole-tree purity) --------
  U2a) need core/sig_codec/ProfileJson.cpp test/test_sig_json.cpp
       t=$(mktemp -d) || exit 2
       if g++ "${SAN[@]}" test/test_sig_json.cpp core/sig_model/Profile.cpp core/sig_codec/Crc32.cpp core/sig_codec/Record.cpp core/sig_codec/ProfileJson.cpp -o "$t/t" > "$t/b.log" 2>&1; then
         "$t/t" | tail -1; echo "rc=${PIPESTATUS[0]}"
       else echo "build failed: $(grep -m1 error "$t/b.log")"; fi
       mkdir -p "$t/core" && cp -r core/sig_model core/sig_codec "$t/core/" && python3 -I -S "$PURITY" --root "$t/core" | tail -1
       rm -rf -- "$t" ;;
  U2b) need "${EDIT_SRCS[@]}" test/test_sig_edit_ops.cpp test/test_sig_edit_session.cpp
       t=$(mktemp -d) || exit 2
       for n in test_sig_edit_ops test_sig_edit_session; do
         if g++ "${SAN[@]}" "test/$n.cpp" "${CORE_SRCS[@]}" "${EDIT_SRCS[@]}" -o "$t/$n" > "$t/b.log" 2>&1; then
           "$t/$n" | tail -1; echo "rc=${PIPESTATUS[0]}"
         else echo "build failed: $(grep -m1 error "$t/b.log")"; fi
       done
       mkdir -p "$t/core/sig_codec" && cp -r core/sig_model core/sig_compile core/sig_edit "$t/core/" &&
         cp core/sig_codec/Crc32.* core/sig_codec/Record.* "$t/core/sig_codec/" && python3 -I -S "$PURITY" --root "$t/core" | tail -1
       rm -rf -- "$t" ;;

  # ---- E2: core (barrier B2) ---------------------------------------------------------------
  E2.1) tools/run_pipeline.sh --logic | grep -E '^(LOOP|PIPELINE) ' ;;
  E2.2) # summary lines of the three new native tests (valid after E2.1), and the plan's thresholds
        for n in test_sig_json test_sig_edit_ops test_sig_edit_session; do need "$OUT/logic/$n.run.log"; tail -1 "$OUT/logic/$n.run.log"; done
        { tail -q -n 1 "$OUT/logic/test_sig_json.run.log" "$OUT/logic/test_sig_edit_ops.run.log" "$OUT/logic/test_sig_edit_session.run.log"; } | tr ' ' '\n' |
          awk -F= '$1=="failures"{f+=$2; nf++} $1=="refused"{r=$2} $1=="unchanged_on_refusal"{u=$2} $1=="conversions"{c=$2} $1=="roundtrip"{rt=$2}
                   END{printf "failures_zero=%d refused_ge_1000=%d refused_eq_unchanged=%d conversions_ge_8=%d roundtrip_ge_2000=%d\n", (nf==3&&f==0), (r>=1000), (r!=""&&r==u), (c>=8), (rt>=2000)}' ;;
  E2.3) python3 -I -S "$PURITY" | tail -1
        ls "${EDIT_SRCS[@]}" core/sig_codec/ProfileJson.cpp 2>/dev/null | count ;;
  E2.4) # no long / unsigned long in the new core code (wasm32 is ILP32): fixed-width types only
        need "${EDIT_SRCS[@]}" core/sig_codec/ProfileJson.cpp
        for f in core/sig_edit/*.h core/sig_edit/*.cpp core/sig_codec/ProfileJson.h core/sig_codec/ProfileJson.cpp; do
          sed 's://.*$::' "$f" | grep -nwE 'long|ssize_t|ptrdiff_t' | sed "s|^|$f:|"
        done | count ;;

  # ---- W3: WASM (G3) -----------------------------------------------------------------------
  W3.1) need tools/wasm/build.sh "$WASM" studio/wasm/siggen_core.inputs.sha256
        tools/wasm/build.sh --verify | tail -1; echo "rc=${PIPESTATUS[0]}"
        grep -cE '^(inputs|wasm) [0-9a-f]{64}$' studio/wasm/siggen_core.inputs.sha256 | sed 's/^/hash_lines=/' ;;
  W3.2) need "$WASM" "$ABI"
        node -e '
const fs = require("fs");
const m = new WebAssembly.Module(fs.readFileSync(process.argv[1]));
const abi = JSON.parse(fs.readFileSync(process.argv[2], "utf8"));
const have = new Set(WebAssembly.Module.exports(m).filter(e => e.kind === "function").map(e => e.name));
const missing = abi.exports.map(e => e.name).filter(n => !have.has(n));
const x = new WebAssembly.Instance(m, {}).exports;
if (x._initialize) x._initialize();
console.log("imports=" + WebAssembly.Module.imports(m).length + " missing_exports=" + missing.length +
  " abi=" + x.sg_abi_version() + " pages=" + x.memory.buffer.byteLength / 65536 +
  " bytes=" + fs.statSync(process.argv[1]).size);
for (const n of missing) console.log("missing " + n);' "$WASM" "$ABI" ;;
  W3.3) need tools/wasm/run_fixtures.mjs "$WASM"
        node tools/wasm/run_fixtures.mjs | tail -1; echo "rc=${PIPESTATUS[0]}" ;;
  W3.4) need adapters/wasm/siggen_core.cpp
        grep -hE '^[[:space:]]*#[[:space:]]*include' adapters/wasm/*.cpp adapters/wasm/*.h 2>/dev/null |
          sed -E 's/.*include *[<"]([^>"]+)[>"].*/\1/' | sort -u |
          grep -vE '^(stdint\.h|stddef\.h|string\.h|sig_(model|codec|compile|edit)/[A-Za-z0-9]+\.h)$' | count ;;
  W3.5) need adapters/wasm/siggen_core.cpp
        grep -nHE "$RE_ADAPTER_PP" adapters/wasm/*.cpp adapters/wasm/*.h 2>/dev/null | grep -vE ':[[:space:]]*#[[:space:]]*pragma once' | count ;;
  W3.6) need "$OUT/logic/test_wasm_surface.run.log"; tail -1 "$OUT/logic/test_wasm_surface.run.log" ;;
  W3.7) # hash-only branch: without em++ the committed module is checked by its two hashes
        need tools/wasm/build.sh "$WASM"
        EMSDK=/nonexistent-emsdk tools/wasm/build.sh --verify | tail -1; echo "rc=${PIPESTATUS[0]}" ;;

  # ---- S4: Studio (G4) ---------------------------------------------------------------------
  S4.1) need studio/package.json studio/package-lock.json
        node -e 'const p = require("./studio/package.json"); const d = Object.assign({}, p.dependencies, p.devDependencies); console.log("deps=" + Object.keys(d).length + " " + Object.entries(d).map(e => e.join("@")).join(" "))' ;;
  S4.2a) need studio/src; js_hits "$RE_JS_JSON" | count ;;
  S4.2b) need studio/src; js_hits "$RE_JS_WORD" | count ;;
  S4.2c) need studio/src; js_hits "$RE_JS_STATUS" | count ;;
  S4.2d) need studio/src; js_hits "$RE_JS_STNUM" | count ;;
  S4.2e) need studio/src; js_hits "$RE_JS_UNITS" | count ;;
  S4.2f) need studio/src; js_hits "$RE_JS_UNITS_VIEW" | grep -vE '^studio/src/view\.js:' | count ;;
  S4.2g) # the page runs code from studio/src only: no inline script, no inline handler, no import from outside
         need studio/index.html studio/src
         { html_scripts studio/index.html | grep -vE "$RE_HTML_SCRIPT_OK"; grep -nHE "$RE_HTML_INLINE" studio/index.html; js_hits "$RE_JS_OUTSIDE"; } | count
         echo "script_tags=$(html_scripts studio/index.html | wc -l | tr -d ' ')" ;;
  S4.3) # every control id of the contract is in the page, as a quoted string (not as part of another word)
        need contracts/editor/README.md studio/index.html studio/src
        python3 -I -S -c '
import re, sys, glob
t = open("contracts/editor/README.md", encoding="utf-8").read()
m = re.search(r"<!-- control-ids:begin -->(.*?)<!-- control-ids:end -->", t, re.S)
ids = sorted(set(re.findall(r"`([a-z][a-z0-9{}-]*)`", m.group(1)))) if m else []
src = "".join(open(f, encoding="utf-8", errors="replace").read() for f in ["studio/index.html"] + sorted(glob.glob("studio/src/*.js")))
print("ids=%d" % len(ids)); miss = 0
for i in ids:
    p = re.escape(i).replace(r"\{c\}", r"(?:\$\{[A-Za-z_]+\}|[0-2])").replace(r"\{i\}", r"(?:\$\{[A-Za-z_]+\}|[0-9]+)")
    if not re.search("[\"\x27`]" + p + "[\"\x27`]", src):
        print("missing " + i); miss += 1
print("count=%d" % miss)' ;;
  S4.4) need studio/index.html; { grep -nHE "$RE_JS_URL" studio/index.html studio/src/*.css 2>/dev/null; js_hits "$RE_JS_URL"; } | count ;;
  S4.5) need studio/tests; grep -rnHE "$RE_PW_SKIP" studio/tests studio/playwright.config.mjs 2>/dev/null | count ;;
  S4.6) need studio/node_modules/@playwright/test/package.json studio/playwright.config.mjs
        r=$(mktemp) || exit 2
        ( cd studio && PLAYWRIGHT_JSON_OUTPUT_NAME="$r" npx playwright test --reporter=json > /dev/null 2>&1 ); echo "rc=$?"
        node -e 'const s = JSON.parse(require("fs").readFileSync(process.argv[1], "utf8")).stats; console.log("expected=" + s.expected + " unexpected=" + s.unexpected + " skipped=" + s.skipped + " flaky=" + s.flaky)' "$r"
        rm -f -- "$r" ;;
  S4.7) grep -cE '^[[:space:]]*retries:[[:space:]]*0[[:space:]]*,' studio/playwright.config.mjs 2>/dev/null | sed 's/^/retries_zero=/' ;;

  # ---- B5: pipeline (G5) -------------------------------------------------------------------
  B5.1) tools/run_pipeline.sh --studio; echo "rc=$?" ;;
  B5.2) # negative control: a changed core source makes the committed WASM stale (scratch copy)
        need tools/wasm/build.sh "$WASM" core/sig_edit/Ops.cpp
        t=$(mktemp -d) || exit 2
        cp -r core adapters tools contracts "$t/" && mkdir -p "$t/studio" && cp -r studio/wasm "$t/studio/"
        printf '\n// stale-control\n' >> "$t/core/sig_edit/Ops.cpp"
        ( cd "$t" && tools/wasm/build.sh --verify | tail -1; echo "rc=${PIPESTATUS[0]}" )
        rm -rf -- "$t" ;;
  B5.3) # negative control: without the Studio's dependencies loop B is NOT-RUN (scratch copy).
        # P-F9: the two parity steps of loop B (plan 6.9, steps 2-3: WASM verify, fixture run) need
        # the module and its runner only. They run first and are not behind the Studio package test.
        need tools/wasm/build.sh tools/wasm/run_fixtures.mjs "$WASM"
        t=$(mktemp -d) || exit 2
        cp -r core adapters tools contracts "$t/" && mkdir -p "$t/studio" &&
          ( cd studio && tar cf - --exclude=node_modules --exclude=test-results --exclude=playwright-report . ) | ( cd "$t/studio" && tar xf - )
        ( cd "$t" && tools/wasm/build.sh --verify | tail -1; echo "verify_rc=${PIPESTATUS[0]}" )
        ( cd "$t" && node tools/wasm/run_fixtures.mjs | tail -1; echo "fixtures_rc=${PIPESTATUS[0]}" )
        if [ -e studio/package.json ]; then
          ( cd "$t" && PIPELINE_OUT="$t/.pipeline" tools/run_pipeline.sh --studio; echo "rc=$?" ); rc=0
        else
          echo "missing: studio/package.json"; rc=3
        fi
        rm -rf -- "$t"; exit "$rc" ;;
  B5.4) tools/run_pipeline.sh --all; echo "rc=$?" ;;
  B5.5) # the pipeline can never print PASS for loop B or for a run that holds it
        grep -cE 'L_STATUS=PASS' <(sed -n '/^# -\{20,\} loop B$/,/^# -\{20,\} main$/p' tools/run_pipeline.sh) | sed 's/^/loop_b_pass_assignments=/'
        grep -cE 'overall=PARTIAL; final_rc=4' tools/run_pipeline.sh | sed 's/^/partial_verdict_lines=/' ;;

  selftest)
    pass=0; fail=0
    ok() { echo "PASS $1"; pass=$((pass + 1)); }
    bad() { echo "FAIL $1"; fail=$((fail + 1)); }
    yes() { if printf '%s\n' "$3" | grep -qE "$2"; then ok "$1"; else bad "$1"; fi; }
    no()  { if printf '%s\n' "$3" | grep -qE "$2"; then bad "$1"; else ok "$1"; fi; }
    pyes() { if pm "$2" "$3"; then ok "$1"; else bad "$1"; fi; }
    pno()  { if pm "$2" "$3"; then bad "$1"; else ok "$1"; fi; }
    # territory
    yes ALLOW_core_edit   "$RE_ALLOW" 'core/sig_edit/Ops.cpp'
    yes ALLOW_json        "$RE_ALLOW" 'core/sig_codec/ProfileJson.cpp'
    yes ALLOW_studio      "$RE_ALLOW" 'studio/src/main.js'
    yes ALLOW_status      "$RE_ALLOW" 'core/sig_model/Status.h'
    yes ALLOW_plan18      "$RE_ALLOW" '_1.Plans/18.EditorCore-WASM-Studio_plan.md'
    yes ALLOW_reports18   "$RE_ALLOW" '_1.Plans/.cycle18-reports/G2a-firmware-core.json'
    yes ALLOW_outcome18   "$RE_ALLOW" '_2.Outcomes/18.EditorCore-WASM-Studio_outcome.md'
    no  ALLOW_plan17      "$RE_ALLOW" '_1.Plans/17.TouchUI-Sim-Picker_plan.md'
    no  ALLOW_plan17a     "$RE_ALLOW" '_1.Plans/17.a.TouchUX-Addendum_plan.md'
    no  ALLOW_reports17   "$RE_ALLOW" '_1.Plans/.cycle17-reports/acceptance.sh'
    no  ALLOW_plan18a     "$RE_ALLOW" '_1.Plans/18.a.ECU-IO-Hardware_proposal.md'
    no  ALLOW_master      "$RE_ALLOW" '_1.Plans/11.Master-Execution_plan.md'
    no  ALLOW_outcome17   "$RE_ALLOW" '_2.Outcomes/17.TouchUI-Sim-Picker_outcome.md'
    no  ALLOW_settings    "$RE_ALLOW" '.claude/settings.local.json'
    no  ALLOW_agents      "$RE_ALLOW" '.claude/agents/studio-web.md'
    no  ALLOW_skill_lvgl  "$RE_ALLOW" '.claude/skills/lvgl-verify/SKILL.md'
    no  ALLOW_agents_md   "$RE_ALLOW" 'AGENTS.md'
    no  ALLOW_graphify    "$RE_ALLOW" 'graphify-out/graph.json'
    no  ALLOW_profile_cpp "$RE_ALLOW" 'core/sig_model/Profile.cpp'
    no  ALLOW_record      "$RE_ALLOW" 'core/sig_codec/Record.cpp'
    no  ALLOW_compile     "$RE_ALLOW" 'core/sig_compile/Compile.cpp'
    no  ALLOW_app_core    "$RE_ALLOW" 'core/app_core/Command.h'
    no  ALLOW_ui          "$RE_ALLOW" 'lib/ui_lvgl/ui_shell.cpp'
    no  ALLOW_sim         "$RE_ALLOW" 'sim/lvgl/run_sim.sh'
    no  ALLOW_host_sim    "$RE_ALLOW" 'boards/host_sim/board_host_sim.cpp'
    no  ALLOW_pio         "$RE_ALLOW" 'platformio.ini'
    no  ALLOW_root_pkg    "$RE_ALLOW" 'package.json'
    no  ALLOW_android     "$RE_ALLOW" 'android/app/build.gradle'
    # K.6: the purity checker may change in one line only
    n=$(printf '%s\n%s\n' "$PURITY_OLD" "$PURITY_NEW" | purity_extra | wc -l); [ "$n" -eq 0 ] && ok PURITY_pair || bad "PURITY_pair ($n)"
    n=$(printf '%s\n%s\n%s\n%s\n' "$PURITY_OLD" "$PURITY_NEW" '-FRAME_LIMIT = 512' '+FRAME_LIMIT = 2048' | purity_extra | wc -l); [ "$n" -eq 2 ] && ok PURITY_frame_limit || bad "PURITY_frame_limit ($n)"
    n=$(printf '%s\n' '+ALLOWED_SYSTEM_INCLUDES = {"stdint.h", "stddef.h", "string.h", "type_traits", "algorithm", "stdio.h"}' | purity_extra | wc -l); [ "$n" -eq 1 ] && ok PURITY_includes || bad "PURITY_includes ($n)"
    n=$(printf '%s\n' '+ALLOWED_DIRS = {"sig_model", "sig_compile", "sig_codec", "app_core", "sig_edit", "x"}' | purity_extra | wc -l); [ "$n" -eq 1 ] && ok PURITY_other_dir || bad "PURITY_other_dir ($n)"
    # K.7: an edit of the loop A block, of loop C or of the verdict shows; cycle 18's own lines do not
    base=$(git show "$BASE:tools/run_pipeline.sh" 2>/dev/null || cat tools/run_pipeline.sh)
    pd() { diff <(printf '%s\n' "$base" | pipe_filter) <(printf '%s\n' "$base" | sed -E "$1" | pipe_filter) | grep -cE '^[<>]'; }
    [ "$(pd 's/^$//')" -eq 0 ] && ok PIPE_identity || bad PIPE_identity
    [ "$(pd 's/loop not built \(Phase 2\)/loop A edited/')" -gt 0 ] && ok PIPE_loop_a_block || bad PIPE_loop_a_block
    [ "$(pd 's/loop C modified tracked files/guard edited/')" -gt 0 ] && ok PIPE_loop_c_guard || bad PIPE_loop_c_guard
    [ "$(pd 's/overall=NOT-PASS; final_rc=3/overall=PASS; final_rc=0/')" -gt 0 ] && ok PIPE_verdict || bad PIPE_verdict
    [ "$(pd 's/^BOARD_ENVS=.*/BOARD_ENVS=()/')" -gt 0 ] && ok PIPE_loop_d || bad PIPE_loop_d
    [ "$(pd '/loop not built \(Phases 5-6\)/d; s/report "\$\(emit_line B studio\)"/run_loop B studio run_loop_b "$OUT\/studio"/; /^n_req=0; n_lines=0/a n_partial=0')" -eq 0 ] && ok PIPE_own_lines || bad PIPE_own_lines
    [ "$(pd '/^# -{20,} main$/i # ---------------------------------------------------------------- loop B\nrun_loop_b() { :; }')" -eq 0 ] && ok PIPE_own_function || bad PIPE_own_function
    # S3 symbols
    yes S3SYM_apply       "$RE_S3SYM" '42001234 T sig::edit::apply(sig::Profile&, sig::edit::Op const&, sig::Profile&)'
    yes S3SYM_json        "$RE_S3SYM" '42001234 T sig::profileFromJson(char const*, unsigned int, sig::Profile*)'
    yes S3SYM_surface     "$RE_S3SYM" '42001234 T sg_load_json'
    no  S3SYM_other       "$RE_S3SYM" '42001234 T app::uiClassFor(unsigned short, unsigned short, unsigned short)'
    # I6: profile knowledge in the page's JavaScript (each evasion of the plan-stage review)
    pyes JS_json_dot      "$RE_JS_JSON" 'const p = JSON.parse(text);'
    pyes JS_json_index    "$RE_JS_JSON" "const p = JSON['parse'](text);"
    pyes JS_json_response "$RE_JS_JSON" 'const p = await resp.json();'
    pno  JS_json_filename "$RE_JS_JSON" 'a.download = key + ".profile.json";'
    pyes JS_word_shift    "$RE_JS_WORD" 'const type = w >> 14;'
    pyes JS_word_mask     "$RE_JS_WORD" 'const n = w & 0x3FFF;'
    pyes JS_word_div      "$RE_JS_WORD" 'const type = Math.floor(w / 16384);'
    pyes JS_word_mod      "$RE_JS_WORD" 'const n = w % 16384;'
    pyes JS_status_dq     "$RE_JS_STATUS" 'if (name === "BadTeeth") show();'
    pyes JS_status_sq     "$RE_JS_STATUS" "if (name === 'BadTeeth') show();"
    pyes JS_status_tpl    "$RE_JS_STATUS" 'el.textContent = `BadTeeth: too many`;'
    pyes JS_status_rec    "$RE_JS_STATUS" 'const names = ["RecBadCrc"];'
    pyes JS_status_vr     "$RE_JS_STATUS" 'warn("VrToothTooNarrow");'
    pyes JS_status_ok     "$RE_JS_STATUS" "el.textContent = 'Ok';"
    pno  JS_status_read   "$RE_JS_STATUS" 'el.textContent = core.statusName(st);'
    pyes JS_stnum_eq      "$RE_JS_STNUM" 'if (st === 13) retry();'
    pyes JS_stnum_rev     "$RE_JS_STNUM" 'if (53 == status) big();'
    pyes JS_stnum_case    "$RE_JS_STNUM" '    case 17:'
    pno  JS_stnum_zero    "$RE_JS_STNUM" 'if (st !== 0) showRefusal(st);'
    pyes JS_units_max     "$RE_JS_UNITS" 'const v = Math.min(x, 65535);'
    pyes JS_units_hex     "$RE_JS_UNITS" 'const v = x & 0xffff;'
    pyes JS_units_shift   "$RE_JS_UNITS" 'const full = 1 << 16;'
    pyes JS_units_deg     "$RE_JS_UNITS" 'const deg = units * 360 / full;'
    pyes JS_units_half    "$RE_JS_UNITS" 'const half = 32768;'
    pno  JS_units_px      "$RE_JS_UNITS" 'canvas.width = 1024;'
    pyes JS_view_const    "$RE_JS_UNITS_VIEW" 'const raw = Math.round(x * 65536 / w);'
    pyes JS_url           "$RE_JS_URL" 'import x from "https://cdn.example/x.js";'
    pyes JS_outside       "$RE_JS_OUTSIDE" "import { x } from '../tools/x.mjs';"
    pno  JS_inside        "$RE_JS_OUTSIDE" "import { x } from './view.js';"
    # js_code: comments go, strings stay, a continuation line that starts with * stays
    t=$(mktemp -d)
    printf 'const a = b\n  * 65536;\n// JSON.parse in a comment\n/* 0x3fff\n * 16383 */ const s = "BadKey"; // tail\n' > "$t/x.js"
    c=$(js_code "$t/x.js")
    printf '%s\n' "$c" | grep -q ':2:  \* 65536;' && ok JSCODE_continuation || bad JSCODE_continuation
    printf '%s\n' "$c" | grep -q 'JSON' && bad JSCODE_line_comment || ok JSCODE_line_comment
    printf '%s\n' "$c" | grep -qE '3fff|16383|tail' && bad JSCODE_block_comment || ok JSCODE_block_comment
    printf '%s\n' "$c" | grep -q ':5:.*"BadKey"' && ok JSCODE_string_kept || bad JSCODE_string_kept
    # S4.2g: inline script and handlers in the page
    printf '<script type="module" src="./src/main.js"></script>\n' > "$t/a.html"
    printf '<script>const w = JSON.parse(t);</script>\n<button onclick="go()">x</button>\n<script src="https://cdn.example/a.js"></script>\n' > "$t/b.html"
    [ "$(html_scripts "$t/a.html" | grep -cvE "$RE_HTML_SCRIPT_OK")" -eq 0 ] && ok HTML_module_script || bad HTML_module_script
    [ "$(html_scripts "$t/b.html" | grep -cvE "$RE_HTML_SCRIPT_OK")" -eq 2 ] && ok HTML_inline_and_remote || bad HTML_inline_and_remote
    grep -qE "$RE_HTML_INLINE" "$t/b.html" && ok HTML_handler || bad HTML_handler
    grep -qE "$RE_HTML_INLINE" "$t/a.html" && bad HTML_handler_neg || ok HTML_handler_neg
    rm -rf -- "$t"
    # Playwright and adapter rules
    yes PW_skip           "$RE_PW_SKIP" 'test.skip("draws a window", async () => {});'
    yes PW_only           "$RE_PW_SKIP" 'test.only("x", async () => {});'
    no  PW_plain          "$RE_PW_SKIP" 'test("draws a window", async ({ page }) => {});'
    yes ADAPTER_ifdef     "$RE_ADAPTER_PP" '#ifdef __EMSCRIPTEN__'
    yes ADAPTER_header    "$RE_ADAPTER_PP" '#include <emscripten.h>'
    no  ADAPTER_include   "$RE_ADAPTER_PP" '#include "sig_edit/Session.h"'
    # B5.3 (P-F9): the WASM verify and the fixture run come before, and outside, the Studio package test
    b53=$(sed -n '/^  B5\.3)/,/;;$/p' "$ROOT/_1.Plans/.cycle18-reports/acceptance.sh")
    printf '%s\n' "$b53" | grep -E '^[[:space:]]*need ' | grep -q 'studio/package\.json' && bad B53_need_guard || ok B53_need_guard
    b53v=$(printf '%s\n' "$b53" | grep -n 'tools/wasm/build\.sh --verify' | head -1 | cut -d: -f1)
    b53f=$(printf '%s\n' "$b53" | grep -n 'node tools/wasm/run_fixtures\.mjs' | head -1 | cut -d: -f1)
    b53g=$(printf '%s\n' "$b53" | grep -n -- '-e studio/package\.json' | head -1 | cut -d: -f1)
    [ -n "$b53v" ] && [ -n "$b53f" ] && [ -n "$b53g" ] && [ "$b53v" -lt "$b53g" ] && [ "$b53f" -lt "$b53g" ] && ok B53_parity_first || bad "B53_parity_first ($b53v $b53f $b53g)"
    # helpers
    n=$(printf 'a\nb\n' | count | tail -1); [ "$n" = "count=2" ] && ok count || bad "count ($n)"
    n=$(printf '' | count | tail -1); [ "$n" = "count=0" ] && ok count_empty || bad "count_empty ($n)"
    n=$(printf -- '--- a/x\n+++ b/x\n@@ -1 +1 @@\n-old\n+new\n' | diff_lines | wc -l); [ "$n" -eq 2 ] && ok diff_lines || bad "diff_lines ($n)"
    for row in "${FROZEN[@]}"; do set -- $row; [ "$(sha "$1")" = "$2" ] && ok "FROZEN $1" || bad "FROZEN $1"; done
    echo "selftest pass=$pass fail=$fail" ;;

  *) echo "unknown id: ${id:-<none>} (try: acceptance.sh list)" >&2; exit 2 ;;
esac
