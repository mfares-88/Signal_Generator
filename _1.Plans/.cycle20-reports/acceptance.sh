#!/usr/bin/env bash
# Cycle 20 acceptance checks (plan 20 rev 2, section 8). The commands live here so that nothing is
# copied out of a markdown table.
#
#   acceptance.sh <ID> [REF]             run one check; prints its output lines, then "count=<n>" or key=value lines
#   acceptance.sh O.1 <from> <to> <gate> files a gate's commits touch outside its own list
#   acceptance.sh B.W <capture>          figures of one S3 boot capture (bench rows B-W.1, B-W.2)
#   acceptance.sh SEC.1 <nvs.bin> <out>  writes the SoftAP password found in an NVS image to a file OUTSIDE the repository
#   C20_SECRETS=<file> acceptance.sh RED.1   also searches for the real values (one per line) in everything committed
#   acceptance.sh selftest               positive and negative controls for the patterns defined in this file
#   acceptance.sh list                   print the IDs
#
# A check never decides PASS/FAIL itself: the expected output is stated in the plan (section 8).
# Rows unchanged from cycle 19 are run by the cycle-19 script (C19 below), so their command text is
# not copied. BASE is the cycle baseline tag. Loop results are read from the artifact directory of
# tools/run_pipeline.sh (PIPELINE_OUT, default .pipeline): run the loop first, with the same
# PIPELINE_OUT. A row whose artifact is absent prints NO-ARTIFACT; that is never a pass.
# No row prints a password: rows that meet one print counts and file names only.
set -u
TOP=$(git rev-parse --show-toplevel) || exit 2
cd "$TOP" || exit 2
BASE=${C20_BASE:-c20-base}
git rev-parse -q --verify "$BASE^{commit}" >/dev/null 2>&1 || BASE=f344c0e
REF=${2:-$BASE}
TO=${3:-HEAD}
GATE=${4:-}
OUT=${PIPELINE_OUT:-.pipeline}
C19=_1.Plans/.cycle19-reports/acceptance.sh

WL=lib/wifi_link
WLINK=$WL/wifi_link.cpp
WCREDS=$WL/wifi_creds.cpp
UI=lib/ui_lvgl
WIFI_CPP=$UI/screens_base/screen_wifi.cpp
BUS_CPP=src/app_bus.cpp
NETEXEC=core/app_core/NetExec.cpp
NET_CPP=core/app_core/Net.cpp
SIM=sim/lvgl
SIMDEV=sim/device
CMD_H=core/app_core/Command.h
PROTO=contracts/protocol.json
FIX=contracts/fixtures/protocol
MANIFEST=test/native_tests.manifest
CONF=include/lv_conf.h
ELF=.pio/build/esp32-s3-n4r8/firmware.elf
export PATH="$HOME/.platformio/packages/toolchain-xtensa-esp-elf/bin:$PATH"
BASE_IMAGE=1635952     # c19-G9f
BASE_RAM=74608

# Frame names that must be in contracts/protocol.json (plan 6.5).
LEGACY_C2D="hello list scan provision forgetWifi rpm start stop invert selBuiltin selNamed loadDsl sweep comp capStart capStop save"
LEGACY_D2C="ack tel link catBegin pat catEnd scanRes"
V2_FRAMES="caps prof profile.put profile.get profile.list profile.delete profile.apply profile.status profile.compile phase.set"
FIX_SECTIONS="greeting legacy_hello legacy_control legacy_unsupported hello_caps hello_version unknown_verb frame_errors put_get put_replace list_paging list_escape delete apply_scratch apply_stored status compile_paging compile_builtin_parity phase too_many_events errors limits base64"
NEW_TESTS="test_cmd_contract test_app_net test_app_net_exec test_app_net_secrets test_rec_store test_rec_store_io test_rec_store_powercut test_rec_store_fill test_link_base64 test_link_ws test_link_session test_app_profile test_protocol_reference"
WIFI_SCEN="wifi_page_ap wifi_page_sta wifi_unavailable wifi_starting wifi_ap_pass_new wifi_ap_pass_set wifi_ap_pass_invalid wifi_join_scan wifi_join_typed wifi_join_failed wifi_join_timeout wifi_forget wifi_busy"
WIFI_IDS="wifi_one_command_per_tap wifi_qr_only_in_ap wifi_busy_disables wifi_pass_cleared_on_close wifi_invalid_pass_no_command wifi_stale_scan_ignored wifi_unavailable_no_buttons wifi_closed_during_join_no_crash"
NEW_CORE="core/rec_store core/link_proto core/link_ws core/app_profile"
# Every file a password passes through or that could log one (refuter M-4).
PW_FILES="$WLINK $WCREDS src/main.cpp $BUS_CPP src/exec_ports_esp.cpp core/app_core/Executor.cpp $NETEXEC $NET_CPP $WIFI_CPP"
PROFILE_CALLS="ProfilePut ProfileGet ProfileDelete ProfileApply PhaseSet"

# ---- patterns ---------------------------------------------------------------------------------
# A log or on-screen-error statement (after string literals are removed) that names a secret.
RE_LOGCALL='(Serial\.(printf|print|println|write)|log_[eiwdv]|genLog|ESP_LOG[EWIDV]|ESP_EARLY_LOG[EWIDV]|LV_LOG(_TRACE|_INFO|_WARN|_ERROR|_USER)?|\blv_log[a-z_]*|\bprintf|\bputs|\bfprintf|\blog|\blogText|\buiError|\bui_show_error|\.error|\.line)[[:space:]]*\('
RE_PWIDENT='[a-z0-9_]*(pass|appw|psk|secret|entropy)[a-z0-9_]*|\b(pw|rnd)\b|\bu\.net\b|net(join|appass)[a-z]*'   # used with grep -i
# Values that must never be in a log, a capture or a report.
RE_OLDPW='siggen-[0-9A-Fa-f]{8}\b'
RE_NEWPW_RAW='[0-9a-hjkmnp-tv-z]{4}-[0-9a-hjkmnp-tv-z]{4}-[0-9a-hjkmnp-tv-z]{4}'
RE_NEWPW='\b'"$RE_NEWPW_RAW"'\b'
RE_MAC='\b([0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}\b'
RE_SIMPW='sim0-sim0-sim0'                     # the simulator's fixed value; allowed everywhere
RE_IMAGE='\.(png|jpe?g|gif|bmp|webp|heic)$'
# Source forms of the old derivation and of the literal fallback.
RE_MACDERIVE='siggen-%02[Xx]'
RE_FALLBACK='siggen12345'
RE_WEAKRNG='\b(random|rand|srand|esp_random|micros|millis)[[:space:]]*\('
# UI code may not reach the WiFi stack, the credential store or the link module.
RE_UI_FORBID='#[[:space:]]*include[[:space:]]*[<"]([^">]*/)?(WiFi[A-Za-z]*\.h|Preferences\.h|wifi_link\.h|wifi_creds\.h|esp_wifi\.h|ESPmDNS\.h)[">]|\bWiFi\.[A-Za-z]+\(|\bWifiCreds::|\besp_wifi_[a-z_]+\(|\bwifiLink[A-Z][A-Za-z]*\('
# core/ may include only the standard library and core/.
RE_FOREIGN_INC='#[[:space:]]*include[[:space:]]*[<"]([./]*/)?(ports|lib|src|sim|studio|boards|adapters|include)/|#[[:space:]]*include[[:space:]]*<(Arduino|freertos|esp_|lvgl|WiFi|driver/)'
# The simulator listens on loopback only.
RE_ANYADDR='INADDR_ANY|"0\.0\.0\.0"|in6addr_any|"::"'
RE_LOOPBACK='INADDR_LOOPBACK|"127\.0\.0\.1"'
# A link spec acts through the page only: no socket, no server, no second WebSocket (refuter P7).
RE_RAWSOCK='new[[:space:]]+WebSocket[[:space:]]*\(|(from|import)[[:space:]]*\(?[[:space:]]*["'"'"'](node:)?(net|http|https|http2|dgram|tls|ws)["'"'"']|require\([[:space:]]*["'"'"'](node:)?(net|http|https|http2|dgram|tls|ws)["'"'"']|\b(createConnection|createServer)[[:space:]]*\('
# Gate file lists (plan 5), for row O.1.
OK_G1='^(contracts/protocol\.json|contracts/protocol/.+|contracts/fixtures/protocol/.+|contracts/profile_store/README\.md|contracts/fixtures/profile_store/.+|core/app_core/(Command\.h|Net\.(h|cpp)|NetExec\.(h|cpp)|ProfileCmd\.h|Executor\.(h|cpp))|ports/(AppBus|INetControl|IRecordStore|IPackFile)\.h|test/(test_app_net|test_app_net_exec|test_app_net_secrets|test_cmd_contract|test_app_executor)\.cpp|test/(app_fake_host|exec16_ports)\.h|test/native_tests\.manifest)$'
OK_L2='^(core/rec_store/.+|test/test_rec_store[a-z_]*\.cpp|test/rec_ram_file\.h|test/native_tests\.manifest)$'
OK_L3='^(core/(link_proto|link_ws|app_profile)/.+|test/test_link_[a-z0-9_]+\.cpp|test/test_app_profile\.cpp|test/native_tests\.manifest)$'
OK_L4='^sim/device/.+$'
OK_L5='^studio/(src/(link|device|main|view)\.js|src/style\.css|index\.html|tests/link_[a-z0-9_]+\.spec\.mjs|tests/(sim_device|helpers)\.mjs|playwright\.config\.mjs|package\.json|tools/(min_link_tests|link_shots)\.txt)$'
OK_L6='^(studio/tools/loop_b\.sh|tools/run_pipeline\.sh|\.claude/skills/(studio-verify|run-pipeline)/SKILL\.md)$'
OK_W1='^(lib/wifi_link/wifi_(link|creds)\.(h|cpp)|src/(main|app_bus|exec_ports_esp)\.cpp|src/(app_bus_owner|exec_ports_esp)\.h|include/lv_conf\.h)$'
OK_W2='^(lib/ui_lvgl/screens_base/(screen_wifi\.cpp|screens_base\.(h|cpp))|lib/ui_lvgl/(ui_internal\.h|ui_widgets\.cpp)|sim/lvgl/(fake_bus\.(h|cpp)|lv_conf_sim\.h|CMakeLists\.txt|scenarios/[^/]+|scenarios\.h|audit_baseline\.txt)|boards/host_sim/[^/]+)$'
OK_REPORTS='^_1\.Plans/\.cycle20-reports/'

# ---- helpers ----------------------------------------------------------------------------------
count() { local n=0 l; while IFS= read -r l; do printf '%s\n' "$l"; n=$((n+1)); done; echo "count=$n"; }
c19() { if [ -f "$C19" ]; then bash "$C19" "$@"; else echo "NO-FILE $C19"; fi; }
kv() { [ -f "$1" ] && awk -F= -v k="$2" '$1==k{print $2; exit}' "$1"; }
key_of() { printf '%s\n' "$1" | tr ' ' '\n' | awk -F= -v k="$2" '$1==k{print $2; exit}'; }   # <"a=1 b=2"> <key>
nocomment() { sed -E 's@//.*$@@; s@/\*.*\*/@@g' "$@"; }            # C/C++ line comments and one-line blocks
nostr() { sed -E 's/"([^"\\]|\\.)*"/""/g'; }                        # string literals emptied
stmts() { tr '\n' ' ' | sed -E 's/;/;\n/g'; }                       # one statement per line
# Log statements of a file that name a secret outside a string literal.
pw_logs() { nocomment "$1" 2>/dev/null | stmts | grep -E "$RE_LOGCALL" | nostr | grep -iE "$RE_PWIDENT"; }
# Any log statement at all (for the files that may have none).
any_logs() { nocomment "$1" 2>/dev/null | stmts | grep -cE "$RE_LOGCALL"; }
# memset over a secret: the compiler may drop it (refuter m-4).
pw_memsets() { nocomment "$1" 2>/dev/null | stmts | grep -E '\bmemset[[:space:]]*\(' | nostr | grep -iE "$RE_PWIDENT"; }
hits() { nocomment "$1" 2>/dev/null | grep -cE "$2"; }             # <file> <regex>: matching code lines (0 when absent)
fn_body() { sed -n "/^$2/,/^}/p" "$1" 2>/dev/null; }               # <file> <start-of-line regex>: one function
enum_names() { # stdin: Command.h; prints the CmdType enumerators in order
  nocomment | tr '\n' ' ' | sed -nE 's/.*enum class CmdType[^{]*\{([^}]*)\}.*/\1/p' | tr ',' '\n' |
    sed -E 's/=.*$//; s/[[:space:]]//g' | grep -E '^[A-Za-z_][A-Za-z0-9_]*$'; }
# esp_fill_random must follow, in the same function, a WiFi.mode() call whose result is tested (refuter M-6, m-1).
order_check() { nocomment "$1" 2>/dev/null | awk '
  /^[^[:space:]#}].*\)[[:space:]]*(const)?[[:space:]]*\{[[:space:]]*$/ { mode = 0 }              # a function starts in column 0
  /WiFi\.mode[[:space:]]*\(/ { if ($0 ~ /if[[:space:]]*\([^;]*WiFi\.mode[[:space:]]*\(/ || $0 ~ /=[[:space:]]*WiFi\.mode[[:space:]]*\(/) mode = 1 }
  /esp_fill_random[[:space:]]*\(/ { calls++; if (mode) ok++ }
  END { print "fill_random_calls=" calls + 0; print "after_checked_mode=" ok + 0 }'; }
# main.cpp: the branch that skips WiFi reports the mode Unavailable (refuter F3).
skip_report() { nocomment "$1" 2>/dev/null | awk '
  /sg_lv_pool_where\(\)[[:space:]]*==[[:space:]]*2/ { on = 1 }
  on && /reportLink[[:space:]]*\(/ { r = 1 }  on && /Unavailable/ { u = 1 }  on && /\}[[:space:]]*else/ { on = 0 }
  END { print (r && u) ? 1 : 0 }'; }
redact_scan() { # <regex> <files...>: matching lines, minus the simulator's fixed value
  local re=$1; shift
  [ $# -gt 0 ] || { echo 0; return; }
  grep -hE "$re" "$@" 2>/dev/null | grep -vE "$RE_SIMPW" | wc -l; }
secret_scan() { # <secrets file> <files...>: prints "<n values> <n files with a hit>" and the names of those files; never a value
  local sf=$1 v n=0 h=0 f; shift
  while IFS= read -r v || [ -n "$v" ]; do
    [ "${#v}" -ge 6 ] || continue
    n=$((n+1))
    for f in "$@"; do if grep -qF -- "$v" "$f" 2>/dev/null; then h=$((h+1)); echo "SECRET-IN $f" >&2; fi; done
  done < "$sf"
  echo "$n $h"; }
committed_text() { # everything that is or will be committed and can hold text from the bench
  ls captures/cycle20/*.log captures/cycle20/*.txt 2>/dev/null
  find _1.Plans/.cycle20-reports -type f \( -name '*.json' -o -name '*.md' -o -name '*.txt' -o -name '*.log' \) 2>/dev/null
  ls _2.Outcomes/20.* _3.User-Verification-Instructions/20.* 2>/dev/null; }
ws_probe() { # <port> <origin or -> <path>: the HTTP status of one WebSocket upgrade request
  node -e '
    const net = require("net"); const [port, origin, path] = process.argv.slice(1);
    const s = net.connect(+port, "127.0.0.1", () => s.write("GET " + path + " HTTP/1.1\r\nHost: 127.0.0.1:" + port +
      "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n" +
      (origin === "-" ? "" : "Origin: " + origin + "\r\n") + "\r\n"));
    let b = "", done = false;
    const out = (t) => { if (!done) { done = true; console.log(t); s.destroy(); } };
    s.on("data", (d) => { b += d; const m = b.match(/^HTTP\/1\.[01] (\d{3})/); if (m) out(m[1]); });
    s.on("error", () => out("ERR")); s.on("close", () => out("CLOSED"));
    setTimeout(() => out("TIMEOUT"), 2000);' "$1" "$2" "$3" 2>/dev/null || echo "NO-TOOL"; }
PY_PROTO='
import json, sys
try: d = json.load(open(sys.argv[1]))
except Exception as e: print("parse=ERROR " + type(e).__name__); sys.exit(0)
fr = d.get("frames", {}) if isinstance(d, dict) else {}
def miss(names, dirn, since):
    return [n for n in names.split() if not (isinstance(fr.get(n), dict) and fr[n].get("since") == since and (dirn is None or fr[n].get("dir") == dirn))]
print("parse=ok"); print("proto=%s" % d.get("version"))
print("legacy_missing=" + (" ".join(miss(sys.argv[2], "c2d", 1) + miss(sys.argv[3], "d2c", 1)) or "-"))
print("v2_missing=" + (" ".join(miss(sys.argv[4], None, 2)) or "-"))
print("errors=%d" % len(d.get("errors", [])))'
PY_ROWS='
import glob, json, os, sys
rows = ws = tcp = bad = 0
for f in sorted(glob.glob(os.path.join(sys.argv[1], "*.ndjson"))):
    for line in open(f, encoding="utf-8"):
        if not line.strip(): continue
        try: r = json.loads(line)
        except Exception: bad += 1; continue
        if not isinstance(r, dict) or "section" not in r: bad += 1; continue
        t = r.get("transports", ["tcp", "ws"]); rows += 1; ws += "ws" in t; tcp += "tcp" in t
print("rows=%d" % rows); print("rows_ws=%d" % ws); print("rows_tcp=%d" % tcp); print("bad_lines=%d" % bad)'
bench_w() { # <capture>: numbers only
  echo "banners=$(grep -c '\[boot\] === ESP32-S3 Signal Generator ===' "$1")"
  echo "crash_lines=$(grep -cE 'abort\(\)|Backtrace|Rebooting|Guru Meditation|lock_init' "$1")"
  echo "generated=$(grep -c '\[wifi_link\] appw: generated' "$1")"
  echo "loaded=$(grep -c '\[wifi_link\] appw: loaded' "$1")"
  echo "nvs_write_failed=$(grep -c '\[wifi_link\] appw: nvs write failed' "$1")"
  echo "wifi_start_failed=$(grep -c '\[wifi_link\] wifi start failed' "$1")"
  echo "pass_set=$(grep -cE '\[wifi_link\] SoftAP up .*pass=<set>' "$1")"
  echo "softap_lines=$(grep -c 'SoftAP up' "$1")"
  echo "pw_values=$(redact_scan "$RE_NEWPW" "$1")"
  echo "old_pw=$(redact_scan "$RE_OLDPW" "$1")"
  echo "mac=$(redact_scan "$RE_MAC" "$1")"
  echo "wifi_skipped_lines=$(grep -c '\[boot\] wifi:    skipped' "$1")"; }
run_test() { # <test name> <key regex>: the key=value lines a loop C test binary prints
  local b="$OUT/logic/$1"      # loop C puts each binary at <out>/logic/<name>
  if [ -x "$b" ]; then "$b" 2>&1 | grep -E "^($2)=" || echo "NO-OUTPUT $1"; else echo "NO-ARTIFACT $b"; fi; }

id=${1:-list}
case "$id" in
  list) grep -oE '^  [A-Za-z0-9.|]+\)' "$0" | tr -d ' )' | tr '|' ' ' | tr '\n' ' '; echo ;;

  # ---- unchanged cycle-19 rows (ISR rows go on to the cycle-17 script) ----
  ISR.1|ISR.2|ISR.3|ISR.4) c19 "$id" ;;

  # ---- build figures (after tools/run_pipeline.sh --firmware) ----
  SIZE) f="$OUT/firmware/esp32-s3-n4r8.size.txt"
        if [ -f "$f" ]; then grep -E '^(ram_used|flash_used|image_bytes|warnings)=' "$f"
          awk -F= -v r="$BASE_RAM" -v i="$BASE_IMAGE" '$1=="ram_used"{print "ram_delta=" $2-r} $1=="image_bytes"{print "image_delta=" $2-i}' "$f"
        else echo "NO-ARTIFACT $f"; fi ;;

  # ---- whole cycle: things that must not change ----
  K.1) # locked areas, deferred trees, build files, the WASM module, frozen references
       git diff "$BASE" --numstat -- partitions_signalgen.csv boards/esp32-s3-n4r8.json boards/jc4827w543 platformio.ini \
         android spikes adapters/wasm studio/wasm studio/tools/min_tests.txt studio/tools/serve.mjs AGENTS.md \
         test/reference/frozen test/reference/frozen16 test/reference/frozen17 test/reference/frozen19 | count ;;
  K.2) # files that no gate of this cycle owns (plan 5, rule 3)
       git diff "$BASE" --numstat -- core/app_core/Dispatch.cpp core/app_core/Dispatch.h core/app_core/AppState.h core/app_core/AppState.cpp \
         $WL/cmd_dispatch.cpp $WL/cmd_dispatch.h $UI/ui_shell.cpp $UI/Registry.cpp $UI/Registry.h $UI/ui_lvgl.h \
         lib/storage lib/ui_model core/sig_model core/sig_codec core/sig_compile core/sig_edit | count ;;
  K.3) echo "tcp_port_3333=$(hits $WLINK 'kTcpPort[[:space:]]*=[[:space:]]*3333\b')"
       echo "mdns_ver1=$(hits $WLINK 'addServiceTxt\("siggen",[[:space:]]*"tcp",[[:space:]]*"ver",[[:space:]]*"1"\)')"
       echo "mdns_host_siggen=$(hits $WLINK 'kMdnsHost[[:space:]]*=[[:space:]]*"siggen"')" ;;
  K.4) # after --firmware: no Track L code in the image (plan I6)
       if [ -f "$ELF" ]; then xtensa-esp-elf-nm -C "$ELF" 2>/dev/null | grep -cE '[[:space:]](link|rec|ws|sig|app_profile)::' | sed 's/^/core_syms=/'
       else echo "NO-ARTIFACT $ELF"; fi ;;
  K.5) # tools/run_pipeline.sh: only the loop B lines of plan 6.9
       git diff "$BASE" --numstat -- tools/run_pipeline.sh | awk '{a+=$1; d+=$2} END{print "added=" a+0; print "removed=" d+0}'
       echo "partial_counter=$(grep -cE '^n_partial=0' tools/run_pipeline.sh)"
       echo "exit4=$(grep -cE 'overall=PARTIAL; final_rc=4' tools/run_pipeline.sh)"
       echo "pass_arm=$(fn_body tools/run_pipeline.sh 'run_loop_b()' | grep -cE '^[[:space:]]*PASS\)[[:space:]]*L_STATUS=PASS; L_EXIT=0 ;;')"
       echo "fixed_scope_text=$(fn_body tools/run_pipeline.sh 'run_loop_b()' | grep -c 'scope=editor link=NOT-RUN')" ;;
  O.1) # <from> <to> <gate>: every file between two commits belongs to the gate (plan 5)
       case "$GATE" in
         G1) ok=$OK_G1 ;; L2) ok=$OK_L2 ;; L3) ok=$OK_L3 ;; L4) ok=$OK_L4 ;; L5) ok=$OK_L5 ;; L6) ok=$OK_L6 ;;
         W1) ok=$OK_W1 ;; W2) ok=$OK_W2 ;;
         *) echo "usage: acceptance.sh O.1 <from> <to> <G1|L2|L3|L4|L5|L6|W1|W2>" >&2; exit 2 ;;
       esac
       echo "range=$REF..$TO gate=$GATE files=$(git diff --name-only "$REF" "$TO" | wc -l)"
       git diff --name-only "$REF" "$TO" | grep -vE "$ok" | grep -vE "$OK_REPORTS" | count ;;

  # ---- G1: contracts ----
  C.1) # CmdType: the old enumerators keep their place; the new ones follow
       old=$(git show "$BASE:$CMD_H" 2>/dev/null | enum_names); new=$(enum_names < $CMD_H)
       no=$(printf '%s\n' "$old" | grep -c .); nn=$(printf '%s\n' "$new" | grep -c .)
       if [ "$no" -gt 0 ] && [ "$(printf '%s\n' "$new" | head -n "$no")" = "$old" ]; then echo "prefix_same=1"; else echo "prefix_same=0"; fi
       echo "old_values=$no"; echo "new_values=$((nn - no))"
       echo "appended=$(printf '%s\n' "$new" | tail -n +"$((no + 1))" | tr '\n' ' ')" ;;
  P.1) # core purity of every core directory (the loop C purity test is the full check)
       { for f in $(find core -type f \( -name '*.h' -o -name '*.cpp' \) 2>/dev/null); do nocomment "$f" | grep -nE "$RE_FOREIGN_INC" | sed "s|^|$f:|"; done; } | wc -l | sed 's/^/foreign_includes=/'
       { for d in $NEW_CORE core/app_core; do [ -d "$d" ] && for f in "$d"/*.h "$d"/*.cpp; do [ -f "$f" ] && nocomment "$f" | nostr | grep -nE '\bvirtual\b' | sed "s|^|$f:|"; done; done; } | wc -l | sed 's/^/virtual_words=/'
       n=""; for d in $NEW_CORE; do [ -d "$d" ] && n="$n $d"; done; echo "core_dirs=${n:- -}" | tr -s ' ' ;;
  L.1) if [ -f $PROTO ]; then python3 -I -c "$PY_PROTO" $PROTO "$LEGACY_C2D" "$LEGACY_D2C" "$V2_FRAMES" 2>&1; else echo "NO-FILE $PROTO"; fi ;;
  L.2) r=contracts/protocol/reference_protocol.py; c=contracts/protocol/check_protocol.py
       if [ -f $r ]; then if python3 -I $r --check-fixtures >/dev/null 2>&1; then echo "reference=ok"; else echo "reference=FAIL"; fi; else echo "NO-FILE $r"; fi
       python3 -I -c "$PY_ROWS" $FIX
       m=""; for s in $FIX_SECTIONS; do [ -s "$FIX/$s.ndjson" ] || m="$m $s"; done; echo "sections_missing=${m:- -}" | tr -s ' '
       if [ -f $c ]; then python3 -I $c $PROTO $FIX 2>/dev/null | grep -E '^schema_violations=' || echo "schema_violations=NO-OUTPUT"; else echo "NO-FILE $c"; fi ;;
  L.3) m=""; for t in $NEW_TESTS; do grep -qE "^$t[[:space:]]*\|" $MANIFEST || m="$m $t"; done; echo "manifest_missing=${m:- -}" | tr -s ' '
       echo "manifest_lines=$(grep -cE '^[a-z]' $MANIFEST)"; echo "manifest_lines_base=$(git show "$BASE:$MANIFEST" | grep -cE '^[a-z]')" ;;
  N.1) # owner rules of the network commands, and the sentinel-password test (after --logic)
       run_test test_app_net_exec 'merge_cases|busy_writers|timeout_cases|unavailable_request_calls|refused_while_busy'
       run_test test_app_net_secrets 'sentinel_checks|sentinel_leaks|unwiped_frees' ;;

  # ---- L2: record store (the tests print these lines; loop C must have built them) ----
  T.1) run_test test_rec_store_io 'io_cases|io_index_leaks|io_size_restored|compact_nospace'
       run_test test_rec_store_powercut 'powercut_cases|third_state|header_cut_cases|header_bad_with_data|header_bad_no_data|header_newer_version|compact_cut_cases' ;;
  T.2) run_test test_rec_store_fill 'fill_records|fill_bytes|reopen_equal|overflow_code|fill_large_records|idx_overflow|idx_overflow_compact' ;;

  # ---- L3: the new core units compiled for the S3, not linked (plan D-L8) ----
  X.1) if ! command -v xtensa-esp-elf-g++ >/dev/null 2>&1; then echo "NO-TOOL xtensa-esp-elf-g++"; else
         t=$(mktemp -d); n=0; e=0; text=0
         for f in $(for d in $NEW_CORE; do ls "$d"/*.cpp 2>/dev/null; done); do
           o="$t/$(printf '%s' "$f" | tr '/' '_').o"
           if xtensa-esp-elf-g++ -std=gnu++2b -Os -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -Icore -c "$f" -o "$o" 2>"$t/err.txt"; then
             n=$((n+1)); s=$(xtensa-esp-elf-size "$o" | awk 'NR==2{print $1+$2}'); text=$((text + ${s:-0})); echo "$f $s"
           else e=$((e+1)); echo "ERROR $f: $(head -n 1 "$t/err.txt")"; fi
         done
         rm -rf "$t"; echo "xtensa_units=$n"; echo "compile_errors=$e"; echo "text_bytes=$text"; fi ;;

  # ---- L4: sim/device ----
  S.1) if [ -d $SIMDEV ]; then
         { for f in $(find $SIMDEV -type f \( -name '*.cpp' -o -name '*.h' \) -not -path '*/build/*'); do nocomment "$f" | grep -nE "$RE_ANYADDR" | sed "s|^|$f:|"; done; } | wc -l | sed 's/^/any_addr=/'
         { for f in $(find $SIMDEV -type f \( -name '*.cpp' -o -name '*.h' \) -not -path '*/build/*'); do nocomment "$f" | grep -nE "$RE_LOOPBACK"; done; } | wc -l | sed 's/^/loopback_binds=/'
         grep -rlE '"sim\.ctl"|sim\.ctl' $SIMDEV core/link_proto $PROTO 2>/dev/null | grep -v '/build/' | wc -l | sed 's/^/wire_control_verb=/'
       else echo "NO-FILE $SIMDEV"; fi ;;
  S.2) # the fixture runner starts the simulator itself; the totals must equal the rows that list the transport (refuter P2)
       b=$SIMDEV/build/sim_device; r=$SIMDEV/run_fixtures.mjs
       if [ ! -x $b ]; then echo "NO-ARTIFACT $b"; elif [ ! -f $r ]; then echo "NO-FILE $r"; else
         python3 -I -c "$PY_ROWS" $FIX | grep -E '^rows_(ws|tcp)='
         for tr_ in ws tcp; do
           res=$(node $r "$tr_" --bin "$b" 2>&1 | tail -n 1)
           if [ "$(key_of "$res" failures)" = 0 ] && [ "$(key_of "$res" transport)" = "$tr_" ]; then echo "$tr_=ok"; else echo "$tr_=FAIL"; fi
           echo "proto_$tr_=$(key_of "$res" ok)/$(key_of "$res" total)"
         done; fi ;;
  S.3) # WebSocket handshake by Origin, against the built simulator (refuter P8)
       b=$SIMDEV/build/sim_device
       if [ ! -x $b ]; then echo "NO-ARTIFACT $b"; else
         t=$(mktemp -d); "$b" --ws 0 --tcp 0 --store "$t/s.pack" > "$t/out" 2>"$t/err" & pid=$!
         i=0; while [ $i -lt 50 ] && ! grep -q '^SIMDEV ' "$t/out" 2>/dev/null; do sleep 0.1; i=$((i+1)); done
         line=$(grep -m1 '^SIMDEV ' "$t/out" 2>/dev/null)
         echo "simdev_line=$(printf '%s\n' "$line" | grep -cE '^SIMDEV ws=[0-9]+ tcp=[0-9]+ pid=[0-9]+$')"
         port=$(key_of "$line" ws)
         if [ -n "$port" ]; then
           echo "origin_none=$(ws_probe "$port" - /ws)"
           echo "origin_loopback=$(ws_probe "$port" http://127.0.0.1:8018 /ws)"
           echo "origin_localhost=$(ws_probe "$port" http://localhost:8018 /ws)"
           echo "origin_null=$(ws_probe "$port" null /ws)"
           echo "origin_foreign=$(ws_probe "$port" https://example.com /ws)"
           echo "origin_lookalike=$(ws_probe "$port" http://127.0.0.1.example.com /ws)"
           echo "bad_path=$(ws_probe "$port" - /other)"
         else echo "NO-LISTENER"; fi
         kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null; rm -rf "$t"; fi ;;

  # ---- L5, L6: loop B (after tools/run_pipeline.sh --studio) ----
  B.1) f="$OUT/studio/summary.txt"
       if [ -f "$f" ]; then echo "status=$(kv "$f" status)"; k=$(kv "$f" keys)
         for x in scope link webserial; do echo "$x=$(key_of "$k" $x)"; done
       else echo "NO-ARTIFACT $f"; fi ;;
  B.2) f="$OUT/studio/summary.txt"
       if [ -f "$f" ]; then k=$(kv "$f" keys); for x in tests link_tests proto_ws proto_tcp; do echo "$x=$(key_of "$k" $x)"; done; else echo "NO-ARTIFACT $f"; fi
       python3 -I -c "$PY_ROWS" $FIX | grep -E '^rows_(ws|tcp)='
       echo "min_tests=$(cat studio/tools/min_tests.txt 2>/dev/null | tr -d '[:space:]')"
       if [ -f studio/tools/min_link_tests.txt ]; then echo "min_link=$(tr -d '[:space:]' < studio/tools/min_link_tests.txt)"; else echo "min_link=NO-FILE"; fi ;;
  B.3) f="$OUT/studio/summary.txt"
       if [ -f "$f" ]; then k=$(kv "$f" keys); for x in verbs shots; do echo "$x=$(key_of "$k" $x)"; done; else echo "NO-ARTIFACT $f"; fi
       echo "cov_files=$(ls "$OUT"/studio/coverage/cov.*.txt 2>/dev/null | wc -l)"
       echo "shot_names=$(grep -cE '^[A-Za-z0-9_.-]+$' studio/tools/link_shots.txt 2>/dev/null || echo 0)"
       python3 -I -c 'import json,sys; d=json.load(open(sys.argv[1])); print("npm_deps=%d" % (len(d.get("dependencies",{}))+len(d.get("devDependencies",{}))))' studio/package.json ;;
  B.5) # link specs and their helper act through the page and the simulator's standard input only (refuter P7)
       n=0; u=0; for f in studio/tests/link_*.spec.mjs; do [ -f "$f" ] || continue; n=$((n+1)); c=$(sed -E 's@^[[:space:]]*//.*$@@' "$f" | grep -cE "$RE_RAWSOCK"); [ "$c" -gt 0 ] && echo "$f: $c"; u=$((u+c)); done
       echo "spec_files=$n"; echo "raw_socket_uses=$u"
       if [ -f studio/tests/sim_device.mjs ]; then echo "helper_socket_uses=$(sed -E 's@^[[:space:]]*//.*$@@' studio/tests/sim_device.mjs | grep -cE "$RE_RAWSOCK")"; else echo "helper_socket_uses=NO-FILE"; fi ;;

  # ---- W1: WiFi module ----
  W.1) # no log or error-text statement names a secret, in any file a password passes through (refuter M-4)
       n=0; s=0; m=""
       for f in $PW_FILES; do
         if [ -f "$f" ]; then s=$((s+1)); c=$(pw_logs "$f" | wc -l); [ "$c" -gt 0 ] && { echo "$f:"; pw_logs "$f" | sed 's/^[[:space:]]*/    /' | cut -c1-160; }; n=$((n+c)); else m="$m $f"; fi
       done
       echo "pw_log_statements=$n"; echo "files_scanned=$s"; echo "files_missing=${m:- -}" | tr -s ' '
       c=0; for f in $NETEXEC $NET_CPP; do [ -f "$f" ] && c=$((c + $(any_logs "$f"))); done; echo "net_core_log_calls=$c"
       grep -cE 'pass=<set>' $WLINK | sed 's/^/pass_set_lines=/' ;;
  W.2) echo "mac_derivation=$(grep -cE "$RE_MACDERIVE" $WLINK)"; echo "literal_fallback=$(grep -cE "$RE_FALLBACK" $WLINK $WCREDS | awk -F: '{s+=$2} END{print s+0}')" ;;
  W.3) order_check $WLINK
       echo "weak_rng=$(nocomment $WLINK | grep -E "$RE_WEAKRNG" | grep -ciE 'appw|pass|pw|rnd|entropy')"
       echo "entropy_fn_calls=$(hits $WLINK '\bapPassFromEntropy[[:space:]]*\(')" ;;
  W.4) echo "appw_key=$(hits $WCREDS '"appw"')"
       echo "namespace_clear=$(hits $WCREDS '\.[[:space:]]*clear[[:space:]]*\([[:space:]]*\)')"
       echo "load_save_decl=$(nocomment $WL/wifi_creds.h 2>/dev/null | grep -cE '\b(loadApPass|saveApPass)[[:space:]]*\(')" ;;
  W.6) echo "qrcode_device=$(grep -cE '^[[:space:]]*#define[[:space:]]+LV_USE_QRCODE[[:space:]]+1\b' $CONF)"
       echo "qrcode_sim=$(grep -cE '^[[:space:]]*#[[:space:]]*define[[:space:]]+LV_USE_QRCODE[[:space:]]+1\b' $SIM/lv_conf_sim.h)"
       git diff "$BASE" --numstat -- $CONF | awk '{a+=$1; d+=$2} END{print "conf_added=" a+0; print "conf_removed=" d+0}' ;;
  W.9) # WiFi not started is a reported mode (refuter F3)
       echo "unavailable_enum=$(nocomment core/app_core/Net.h 2>/dev/null | tr '\n' ' ' | grep -cE 'enum class LinkMode[^}]*\bUnavailable\b')"
       echo "skip_branch_report=$(skip_report src/main.cpp)"
       c=$(grep -cF 'WiFi off (no PSRAM)' $WIFI_CPP 2>/dev/null); echo "page_text=${c:-0}" ;;
  W.10) # report and request paths: no call, call() untouched, call types, the busy guard (refuter F1, F5, F6)
       grep -rnE '\bapp_bus::call[[:space:]]*\(' $WL 2>/dev/null | wc -l | sed 's/^/wifi_link_calls=/'
       if [ "$(git show "$BASE:$BUS_CPP" | sed -n '/^bool app_bus::call(/,/^}/p')" = "$(fn_body $BUS_CPP 'bool app_bus::call(')" ]; then echo "call_body_same=1"; else echo "call_body_same=0"; fi
       b=$(fn_body $BUS_CPP 'bool isCallType(' | nocomment); n=0
       for t in $PROFILE_CALLS; do printf '%s\n' "$b" | grep -qE "CmdType::$t\b" && n=$((n+1)); done; echo "calltype_profile=$n"
       echo "calltype_report=$(printf '%s\n' "$b" | grep -oE 'CmdType::(LinkReport|NetScanReport|NetJoin|NetForget|NetApPassNew|NetApPassSet|NetScan)\b' | wc -l)"
       echo "net_busy_uses=$(hits $WLINK '\bnetBusy[[:space:]]*\(')" ;;
  W.11) echo "appw_buf_24=$(hits $WLINK 's_appw\[[[:space:]]*24[[:space:]]*\]')"; echo "json_escape_calls=$(hits $WLINK '\bjsonEscape[[:space:]]*\(')" ;;
  W.12) # secrets are wiped with secureZero, never with memset (refuter m-4)
       echo "secure_zero_wifi=$(( $(hits $WLINK '\bsecureZero[[:space:]]*\(') + $(hits $WCREDS '\bsecureZero[[:space:]]*\(') ))"
       echo "secure_zero_core=$(hits $NETEXEC '\bsecureZero[[:space:]]*\(')"
       echo "secure_zero_ui=$(hits $WIFI_CPP '\bsecureZero[[:space:]]*\(')"
       n=0; for f in $PW_FILES; do [ -f "$f" ] && n=$((n + $(pw_memsets "$f" | wc -l))); done; echo "memset_secret=$n" ;;

  # ---- W2: WiFi page ----
  W.5) { for f in $(find $UI -type f \( -name '*.cpp' -o -name '*.h' \)); do case "$f" in */serial_cli.*) ;; *) nocomment "$f" | grep -nE "$RE_UI_FORBID" | sed "s|^|$f:|" ;; esac; done; } | wc -l | sed 's/^/ui_forbidden=/'
       echo "ap_pass_users=$(grep -rlE '\bap_pass\b' $UI lib/ui_model 2>/dev/null | sort | tr '\n' ' ')" ;;
  W.7) f=$SIM/scenarios/scenarios.cpp; m=""
       for s in $WIFI_SCEN; do grep -qE "\{\"$s\", *$s\}" "$f" 2>/dev/null || m="$m $s"; done; echo "scenarios_missing=${m:- -}" | tr -s ' '
       m=""; for s in $WIFI_IDS; do cat $SIM/scenarios/*.cpp 2>/dev/null | nocomment | grep -qE "\"$s\"" || m="$m $s"; done; echo "ids_missing=${m:- -}" | tr -s ' ' ;;
  W.8) # the cycle-19 size rule on the new screen (patterns taken from the cycle-19 script, not copied)
       if [ ! -f "$WIFI_CPP" ]; then echo "NO-FILE $WIFI_CPP"; elif [ ! -f "$C19" ]; then echo "NO-FILE $C19"; else
         eval "$(grep -E '^(RE_PXLIT|RE_PXLIT19|RE_FONTLIT)=' "$C19")"
         nopct() { sed -E 's/(lv_pct|LV_PCT|LV_GRID_FR)\([0-9]+\)/PCT/g; s/\b[0-9][[:space:]]*\*[[:space:]]*([A-Za-z_])/\1/g'; }
         echo "wifi_px=$(nocomment "$WIFI_CPP" | nopct | grep -cE "$RE_PXLIT19")"; echo "wifi_fonts=$(nocomment "$WIFI_CPP" | grep -cE "$RE_FONTLIT")"; fi ;;

  # ---- secrets in everything that is committed (plan I8; refuter M-5) ----
  SEC.1) # <nvs image> <output file outside the repository>: values in the generated-password format; prints counts only
       bin=${2:-}; outf=${3:-}
       if [ -z "$bin" ] || [ -z "$outf" ]; then echo "usage: acceptance.sh SEC.1 <nvs.bin> <file outside the repository>" >&2; exit 2; fi
       if [ ! -f "$bin" ]; then echo "NO-ARTIFACT $bin"; exit 0; fi
       d=$(cd -- "$(dirname -- "$outf")" 2>/dev/null && pwd -P) || { echo "refused=no-directory"; exit 0; }
       case "$d/" in "$(pwd -P)"/*) echo "refused=in-repo"; exit 0 ;; esac
       v=$(LC_ALL=C grep -a -oE "$RE_NEWPW_RAW" "$bin" | grep -vE "$RE_SIMPW" | sort -u)
       n=$(printf '%s' "$v" | grep -c .)
       echo "values=$n"
       if [ "$n" -gt 0 ]; then ( umask 077; printf '%s\n' "$v" >> "$outf" ) && echo "written=1" || echo "written=0"; else echo "written=0"; fi ;;
  RED.1) set -- $(committed_text)
       echo "files=$#"
       echo "mac=$(redact_scan "$RE_MAC" "$@")"; echo "old_pw=$(redact_scan "$RE_OLDPW" "$@")"
       if [ -n "${C20_SECRETS:-}" ] && [ -f "$C20_SECRETS" ]; then
         r=$(secret_scan "$C20_SECRETS" "$@" 2> >(sed 's/^/  /' >&2)); echo "secret_values=${r% *}"; echo "secret_hits=${r#* }"
       else echo "secret_values=NO-FILE"; echo "secret_hits=NOT-CHECKED"; fi
       # the generated format is searched for in captures only: prose such as "sync-then-read" has the same shape
       set -- $(ls captures/cycle20/*.log captures/cycle20/*.txt 2>/dev/null)
       echo "capture_files=$#"; echo "new_pw=$(redact_scan "$RE_NEWPW" "$@")"
       # pictures cannot be searched: a person looks at each one (the simulator's own screenshots hold the fixed value only)
       { git diff --name-only --diff-filter=A "$BASE" 2>/dev/null; git ls-files --others --exclude-standard 2>/dev/null; } | grep -iE "$RE_IMAGE" | grep -vE '^\.pipeline' | sort -u | sed 's/^/image /' | count | sed 's/^count=/images=/' ;;

  B.W) f=${2:-captures/cycle20/C20-B-W.1-boot.log}
       if [ -f "$f" ]; then bench_w "$f"; else echo "NO-ARTIFACT $f"; fi ;;

  selftest)
    pass=0; fail=0
    ctl() { if printf '%s\n' "$3" | grep -qE "$2"; then echo "PASS $1"; pass=$((pass+1)); else echo "FAIL $1"; fail=$((fail+1)); fi; }
    neg() { if printf '%s\n' "$3" | grep -qE "$2"; then echo "FAIL $1"; fail=$((fail+1)); else echo "PASS $1"; pass=$((pass+1)); fi; }
    eqv() { if [ "$2" = "$3" ]; then echo "PASS $1"; pass=$((pass+1)); else echo "FAIL $1 (got $2, want $3)"; fail=$((fail+1)); fi; }
    t=$(mktemp -d)
    src() { printf '%s\n' "${@:2}" > "$t/$1"; }
    # ---- a secret in a log statement: the present code (two lines), and forms that must not count
    src a.cpp '  Serial.printf("[wifi_link] SoftAP %s : ssid=\"%s\" pass=\"%s\" ip=%s tcp=%d\n",' '                ok ? "up" : "FAILED", ssid, pw, s_ip, (int)kTcpPort);'
    eqv pwlog.multiline "$(pw_logs "$t/a.cpp" | wc -l)" 1
    src b.cpp '  Serial.printf("[wifi_link] SoftAP %s : ssid=\"%s\" pass=<set> ip=%s tcp=%d\n", ok ? "up" : "FAILED", ssid, s_ip, (int)kTcpPort);'
    eqv pwlog.set "$(pw_logs "$t/b.cpp" | wc -l)" 0
    src c.cpp '  log_e("join failed for %s", s_appw);'
    eqv pwlog.loge "$(pw_logs "$t/c.cpp" | wc -l)" 1
    src d.cpp '  genLog(&gLog, "[wifi_link] appw: generated\n");' '  WiFi.softAP(ssid, pw);' '  // Serial.println(pw);'
    eqv pwlog.clean "$(pw_logs "$t/d.cpp" | wc -l)" 0
    src e.cpp '  snprintf(out, sizeof(out), "{\"appw\":\"%s\"}\n", s_appw);' '  socketEmit(out);'
    eqv pwlog.linkframe "$(pw_logs "$t/e.cpp" | wc -l)" 0
    src f.cpp '  ESP_LOGI(TAG, "ap ready %s", st.r.ap_pass);'
    eqv pwlog.idf "$(pw_logs "$t/f.cpp" | wc -l)" 1
    eqv pwlog.absent "$(pw_logs "$t/none.cpp" | wc -l)" 0
    # refuter M-4: the executor's own log helpers, LVGL logs, the UI error text, entropy
    src g.cpp '      logText(LogId::NetJoinFailed, c.u.text);'
    eqv pwlog.exec.logtext "$(pw_logs "$t/g.cpp" | wc -l)" 1
    src h.cpp '    LogArgs a{}; a.text = c.u.net.pass; log(LogId::LoadFailed, a);'
    # known limit of a text scan: a secret copied into a variable in one statement and logged in the next is not seen
    # here; the sentinel test (row N.1) is the check for that path
    eqv pwlog.limit.indirect "$(pw_logs "$t/h.cpp" | wc -l)" 0
    src h2.cpp '    log(LogId::LoadFailed, argsOf(c.u.net));'
    eqv pwlog.exec.log "$(pw_logs "$t/h2.cpp" | wc -l)" 1
    src i.cpp '  LV_LOG_WARN("join %s", lv_textarea_get_text(ta_pass));'
    eqv pwlog.lvgl "$(pw_logs "$t/i.cpp" | wc -l)" 1
    src j.cpp '  p.ui.error(p.ui.ctx, typed_password);'
    eqv pwlog.uierror "$(pw_logs "$t/j.cpp" | wc -l)" 1
    src k.cpp '  Serial.printf("rnd %02x\n", rnd[0]);'
    eqv pwlog.entropy "$(pw_logs "$t/k.cpp" | wc -l)" 1
    src l.cpp '      logText(LogId::LoadFailed, c.u.text);' '  ui_show_error("No PSRAM: WiFi off");' '  log(LogId::Stat, a);'
    eqv pwlog.exec.other "$(pw_logs "$t/l.cpp" | wc -l)" 0
    eqv anylog.count "$(any_logs "$t/l.cpp")" 3
    src m.cpp '  app::secureZero(pw, sizeof(pw));' '  x = catalog(3);'
    eqv anylog.none "$(any_logs "$t/m.cpp")" 0
    src n.cpp '  memset(pw, 0, sizeof(pw));' '  memset(&cfg, 0, sizeof(cfg));' '  memset(req.pass, 0, 64);'
    eqv memset.secret "$(pw_memsets "$t/n.cpp" | wc -l)" 2
    eqv memset.clean "$(pw_memsets "$t/m.cpp" | wc -l)" 0
    # ---- values
    ctl oldpw.upper     "$RE_OLDPW" '[wifi_link] SoftAP up : ssid="SignalGen-C3D4" pass="siggen-A1B2C3D4" ip=192.168.4.1'
    ctl oldpw.lower     "$RE_OLDPW" 'passphrase siggen-a1b2c3d4'
    neg oldpw.format    "$RE_OLDPW" 'snprintf(pwOut, pwLen, "siggen-%02X%02X%02X%02X",'
    neg oldpw.host      "$RE_OLDPW" 'siggen-studio 0.0.0'
    ctl newpw.value     "$RE_NEWPW" 'pass="7k3m-0qzt-9d2f"'
    neg newpw.set       "$RE_NEWPW" 'pass=<set> ip=192.168.4.1 tcp=3333'
    neg newpw.letters   "$RE_NEWPW" 'edit-save-load'
    neg newpw.long      "$RE_NEWPW" 'open-save-reload'
    neg newpw.upper     "$RE_NEWPW" 'ABCD-EFGH-JKMN'
    src s.log 'Password sim0-sim0-sim0'; src r.log 'Password 7k3m-0qzt-9d2f'
    eqv newpw.simvalue "$(redact_scan "$RE_NEWPW" "$t/s.log")" 0
    eqv newpw.realvalue "$(redact_scan "$RE_NEWPW" "$t/r.log")" 1
    ctl mac.colon       "$RE_MAC" 'MAC: 34:85:18:a1:b2:c3'
    ctl mac.dash        "$RE_MAC" 'bssid 34-85-18-A1-B2-C3'
    neg mac.time        "$RE_MAC" 'elapsed 12:34:56'
    neg mac.redacted    "$RE_MAC" 'MAC: xx:xx:xx:xx:xx:xx'
    ctl derive.src      "$RE_MACDERIVE" '  snprintf(pwOut, pwLen, "siggen-%02X%02X%02X%02X",'
    neg derive.ssid     "$RE_MACDERIVE" '  snprintf(ssidOut, ssidLen, "SignalGen-%02X%02X", mac[4], mac[5]);'
    ctl fallback.lit    "$RE_FALLBACK" '    strncpy(pw, "siggen12345", sizeof(pw) - 1);'
    ctl weakrng.random  "$RE_WEAKRNG" '  rnd[i] = random(256);'
    ctl weakrng.esp     "$RE_WEAKRNG" '  uint32_t r = esp_random();'
    neg weakrng.fill    "$RE_WEAKRNG" '  esp_fill_random(rnd, sizeof(rnd));'
    # refuter M-5: the real values, as fixed strings; a typed password has no shape
    src secrets.txt 'Workshop#Net"2026' '7k3m-0qzt-9d2f' '' 'abc'
    src rep1.json '{"note":"joined with Workshop#Net\"2026"}'; src rep2.md 'the board answered'; src rep3.log 'appw 7k3m-0qzt-9d2f'
    src rep4.json '{"note":"joined with Workshop#Net\\\"2026"}'
    eqv secret.values "$(secret_scan "$t/secrets.txt" "$t/rep2.md" 2>/dev/null)" '2 0'
    eqv secret.hit.shape "$(secret_scan "$t/secrets.txt" "$t/rep2.md" "$t/rep3.log" 2>/dev/null)" '2 1'
    printf '%s\n' 'typed Workshop#Net"2026 here' > "$t/rep5.txt"
    eqv secret.hit.typed "$(secret_scan "$t/secrets.txt" "$t/rep5.txt" "$t/rep3.log" 2>/dev/null)" '2 2'
    eqv secret.names "$(secret_scan "$t/secrets.txt" "$t/rep3.log" 2>&1 >/dev/null | grep -c 'SECRET-IN .*rep3.log')" 1
    eqv secret.novalue "$(secret_scan "$t/secrets.txt" "$t/rep3.log" 2>&1 | grep -c '7k3m')" 0
    # SEC.1: the value in a binary image; never inside the repository; never printed
    printf 'xx\001\002appw\000\0007k3m-0qzt-9d2f\000\377\377sim0-sim0-sim0\000' > "$t/nvs.bin"
    o=$(bash "$0" SEC.1 "$t/nvs.bin" "$t/sec.out")
    eqv sec.values "$(printf '%s\n' "$o" | sed -n 's/^values=//p')" 1
    eqv sec.written "$(cat "$t/sec.out" 2>/dev/null)" '7k3m-0qzt-9d2f'
    eqv sec.silent "$(printf '%s\n' "$o" | grep -c '7k3m')" 0
    eqv sec.inrepo "$(bash "$0" SEC.1 "$t/nvs.bin" "$TOP/_1.Plans/.cycle20-reports/x.secret" | head -n 1)" 'refused=in-repo'
    eqv sec.inrepo.nofile "$([ -e "$TOP/_1.Plans/.cycle20-reports/x.secret" ] && echo made || echo none)" none
    ctl image.png       "$RE_IMAGE" 'captures/cycle20/panel-wifi-page.png'
    eqv image.case "$(printf '%s\n' 'captures/cycle20/panel.JPG' | grep -ciE "$RE_IMAGE")" 1
    neg image.log       "$RE_IMAGE" 'captures/cycle20/C20-B-W.1-boot.log'
    # ---- refuter M-6, m-1: entropy only after a tested WiFi.mode() in the same function
    src o1.cpp 'void startSoftAp() {' '  deriveApIdentity(ssid, sizeof(ssid), pw, sizeof(pw));' '  esp_fill_random(rnd, sizeof(rnd));' '  WiFi.mode(WIFI_AP);' '}'
    eqv order.before "$(order_check "$t/o1.cpp" | tr '\n' ' ')" 'fill_random_calls=1 after_checked_mode=0 '
    src o2.cpp 'void startSoftAp() {' '  if (!WiFi.mode(WIFI_AP)) { report(); return; }' '  esp_fill_random(rnd, sizeof(rnd));' '}'
    eqv order.after "$(order_check "$t/o2.cpp" | tr '\n' ' ')" 'fill_random_calls=1 after_checked_mode=1 '
    src o3.cpp 'void startSoftAp() {' '  WiFi.mode(WIFI_AP);' '  esp_fill_random(rnd, sizeof(rnd));' '}'
    eqv order.unchecked "$(order_check "$t/o3.cpp" | tr '\n' ' ')" 'fill_random_calls=1 after_checked_mode=0 '
    src o4.cpp 'void radioUp() {' '  const bool up = WiFi.mode(WIFI_STA);' '  if (!up) return;' '}' 'static void genPass(char* out) {' '  esp_fill_random(rnd, sizeof(rnd));' '}'
    eqv order.otherfn "$(order_check "$t/o4.cpp" | tr '\n' ' ')" 'fill_random_calls=1 after_checked_mode=0 '
    src o5.cpp '[[noreturn]] void wifiLinkTask(void* /*arg*/) {' '  const bool up = WiFi.mode(WIFI_STA);' '  if (up) {' '    esp_fill_random(rnd, sizeof(rnd));' '  }' '}'
    eqv order.assigned "$(order_check "$t/o5.cpp" | tr '\n' ' ')" 'fill_random_calls=1 after_checked_mode=1 '
    eqv order.real.base "$(git show "$BASE:$WLINK" > "$t/base_wl.cpp" 2>/dev/null; order_check "$t/base_wl.cpp" | head -n 1)" 'fill_random_calls=0'
    # ---- refuter F3: the skip branch reports Unavailable
    src s1.cpp '  if (sg_lv_pool_where() == 2) {' '    genLog(&gLog, "[boot] wifi:    skipped\n");' '    app::LinkReport r{}; r.mode = app::LinkMode::Unavailable;' '    app_bus::reportLink(r);' '  } else {' '  wifiLinkInit(&gWifiHooks);' '  }'
    eqv skip.reports "$(skip_report "$t/s1.cpp")" 1
    src s2.cpp '  if (sg_lv_pool_where() == 2) {' '    ui_show_error("No PSRAM: WiFi off");' '  } else {' '  app_bus::reportLink(r); // Unavailable' '  wifiLinkInit(&gWifiHooks);' '  }'
    eqv skip.missing "$(skip_report "$t/s2.cpp")" 0
    eqv skip.real.base "$(git show "$BASE:src/main.cpp" > "$t/base_main.cpp" 2>/dev/null; skip_report "$t/base_main.cpp")" 0
    # ---- refuter F1: the call path
    eqv call.body.found "$(fn_body $BUS_CPP 'bool app_bus::call(' | grep -c 'xSemaphoreTake(s_call_done, portMAX_DELAY)')" 1
    eqv calltype.base "$(fn_body $BUS_CPP 'bool isCallType(' | grep -oE 'CmdType::[A-Za-z]+' | wc -l)" "$(git show "$BASE:$BUS_CPP" | sed -n '/^bool isCallType(/,/^}/p' | grep -oE 'CmdType::[A-Za-z]+' | wc -l)"
    src bus.cpp 'bool isCallType(app::CmdType t) {' '  return t == app::CmdType::SaveSettings || t == app::CmdType::ProfilePut ||' '         t == app::CmdType::LinkReport;' '}'
    eqv calltype.report "$(fn_body "$t/bus.cpp" 'bool isCallType(' | grep -oE 'CmdType::(LinkReport|NetScanReport|NetJoin)\b' | wc -l)" 1
    # ---- UI isolation
    ctl ui.wifi.call    "$RE_UI_FORBID" '  WiFi.softAP(ssid, pw);'
    ctl ui.creds        "$RE_UI_FORBID" '  WifiCreds::save(ssid, pass);'
    ctl ui.include      "$RE_UI_FORBID" '#include "wifi_link.h"'
    ctl ui.include.path "$RE_UI_FORBID" '#include "../wifi_link/wifi_creds.h"'
    ctl ui.prefs        "$RE_UI_FORBID" '#include <Preferences.h>'
    neg ui.bus          "$RE_UI_FORBID" '  app_bus::readLink(&st);'
    neg ui.symbol       "$RE_UI_FORBID" '  lv_label_set_text(l, LV_SYMBOL_WIFI " WIFI");'
    neg ui.command      "$RE_UI_FORBID" '  c.type = app::CmdType::NetJoin;'
    # ---- core purity
    ctl inc.ports       "$RE_FOREIGN_INC" '#include "ports/IRecordStore.h"'
    ctl inc.lib         "$RE_FOREIGN_INC" '#include "../../lib/storage/NvsStore.h"'
    ctl inc.arduino     "$RE_FOREIGN_INC" '#include <Arduino.h>'
    ctl inc.freertos    "$RE_FOREIGN_INC" '#include <freertos/FreeRTOS.h>'
    neg inc.core        "$RE_FOREIGN_INC" '#include "sig_codec/Record.h"'
    neg inc.std         "$RE_FOREIGN_INC" '#include <stdint.h>'
    neg inc.core.net    "$RE_FOREIGN_INC" '#include "app_core/Net.h"'
    # ---- simulator bind address
    ctl bind.any        "$RE_ANYADDR" '  addr.sin_addr.s_addr = htonl(INADDR_ANY);'
    ctl bind.zero       "$RE_ANYADDR" '  inet_pton(AF_INET, "0.0.0.0", &addr.sin_addr);'
    neg bind.loop       "$RE_ANYADDR" '  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);'
    ctl bind.loop.ok    "$RE_LOOPBACK" '  inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);'
    # ---- refuter P7: a link spec opens nothing of its own
    ctl sock.ws         "$RE_RAWSOCK" '  const s = new WebSocket(`ws://127.0.0.1:${port}/ws`);'
    ctl sock.eval       "$RE_RAWSOCK" '  await page.evaluate((u) => new WebSocket(u), url);'
    ctl sock.net        "$RE_RAWSOCK" 'import net from "node:net";'
    ctl sock.http       "$RE_RAWSOCK" "import { createServer } from 'http';"
    ctl sock.require    "$RE_RAWSOCK" 'const net = require("net");'
    ctl sock.dynamic    "$RE_RAWSOCK" '  const { connect } = await import("node:net");'
    ctl sock.wslib      "$RE_RAWSOCK" 'import WebSocket from "ws";'
    neg sock.playwright "$RE_RAWSOCK" 'import { test, expect } from "@playwright/test";'
    neg sock.helper     "$RE_RAWSOCK" 'import { startSim } from "./sim_device.mjs";'
    neg sock.child      "$RE_RAWSOCK" 'import { spawn } from "node:child_process";'
    neg sock.page       "$RE_RAWSOCK" '  await page.locator("#dev-connect").click();'
    # ---- gate file lists
    ctl gate.g1.cmd     "$OK_G1" 'core/app_core/Command.h'
    ctl gate.g1.netexec "$OK_G1" 'core/app_core/NetExec.cpp'
    ctl gate.g1.proto   "$OK_G1" 'contracts/protocol.json'
    ctl gate.g1.fix     "$OK_G1" 'contracts/fixtures/protocol/put_get.ndjson'
    ctl gate.g1.port    "$OK_G1" 'ports/IRecordStore.h'
    ctl gate.g1.secrets "$OK_G1" 'test/test_app_net_secrets.cpp'
    neg gate.g1.disp    "$OK_G1" 'core/app_core/Dispatch.cpp'
    neg gate.g1.state   "$OK_G1" 'core/app_core/AppState.h'
    neg gate.g1.src     "$OK_G1" 'src/exec_ports_esp.cpp'
    neg gate.g1.bus     "$OK_G1" 'src/app_bus.cpp'
    ctl gate.l2.store   "$OK_L2" 'core/rec_store/PackStore.cpp'
    ctl gate.l2.test    "$OK_L2" 'test/test_rec_store_powercut.cpp'
    ctl gate.l2.io      "$OK_L2" 'test/test_rec_store_io.cpp'
    neg gate.l2.link    "$OK_L2" 'core/link_proto/Session.cpp'
    ctl gate.l3.ws      "$OK_L3" 'core/link_ws/Sha1.cpp'
    neg gate.l3.appcore "$OK_L3" 'core/app_core/Executor.cpp'
    ctl gate.l4.sim     "$OK_L4" 'sim/device/main.cpp'
    neg gate.l4.lvgl    "$OK_L4" 'sim/lvgl/main.cpp'
    ctl gate.l5.link    "$OK_L5" 'studio/src/link.js'
    ctl gate.l5.spec    "$OK_L5" 'studio/tests/link_backup.spec.mjs'
    neg gate.l5.min     "$OK_L5" 'studio/tools/min_tests.txt'
    neg gate.l5.runner  "$OK_L5" 'studio/tools/loop_b.sh'
    neg gate.l5.wasm    "$OK_L5" 'studio/wasm/siggen_core.wasm'
    neg gate.l5.lock    "$OK_L5" 'studio/package-lock.json'
    ctl gate.l6.runner  "$OK_L6" 'studio/tools/loop_b.sh'
    neg gate.l6.agents  "$OK_L6" 'AGENTS.md'
    ctl gate.w1.link    "$OK_W1" 'lib/wifi_link/wifi_link.cpp'
    ctl gate.w1.bus     "$OK_W1" 'src/app_bus.cpp'
    ctl gate.w1.conf    "$OK_W1" 'include/lv_conf.h'
    neg gate.w1.disp    "$OK_W1" 'lib/wifi_link/cmd_dispatch.cpp'
    neg gate.w1.ini     "$OK_W1" 'platformio.ini'
    neg gate.w1.ui      "$OK_W1" 'lib/ui_lvgl/screens_base/screen_wifi.cpp'
    neg gate.w1.core    "$OK_W1" 'core/app_core/NetExec.cpp'
    ctl gate.w2.page    "$OK_W2" 'lib/ui_lvgl/screens_base/screen_wifi.cpp'
    ctl gate.w2.bus     "$OK_W2" 'sim/lvgl/fake_bus.cpp'
    neg gate.w2.shell   "$OK_W2" 'lib/ui_lvgl/ui_shell.cpp'
    neg gate.w2.runner  "$OK_W2" 'sim/lvgl/run_sim.sh'
    neg gate.w2.wifi    "$OK_W2" 'lib/wifi_link/wifi_link.cpp'
    # ---- CmdType order
    src old.h 'enum class CmdType : uint8_t {' '  SetRpm = 0,     // u.val' '  Start,' '  LoadStored      // last' '};'
    src new.h 'enum class CmdType : uint8_t {' '  SetRpm = 0,' '  Start,' '  LoadStored,' '  NetJoin,  // new' '  NetForget' '};'
    src bad.h 'enum class CmdType : uint8_t {' '  SetRpm = 0,' '  NetJoin,' '  Start,' '  LoadStored' '};'
    eqv enum.names "$(enum_names < "$t/old.h" | tr '\n' ' ')" 'SetRpm Start LoadStored '
    eqv enum.append "$(enum_names < "$t/new.h" | head -n 3 | tr '\n' ' ')" "$(enum_names < "$t/old.h" | tr '\n' ' ')"
    eqv enum.inserted "$([ "$(enum_names < "$t/bad.h" | head -n 3 | tr '\n' ' ')" = "$(enum_names < "$t/old.h" | tr '\n' ' ')" ] && echo same || echo differs)" differs
    eqv enum.real "$(git show "$BASE:$CMD_H" 2>/dev/null | enum_names | wc -l)" 19
    # ---- protocol.json reader
    printf '%s' '{"version":2,"errors":["A","B"],"frames":{"hello":{"dir":"c2d","since":1},"ack":{"dir":"d2c","since":1},"caps":{"dir":"d2c","since":2}}}' > "$t/p.json"
    o=$(python3 -I -c "$PY_PROTO" "$t/p.json" "hello rpm" "ack" "caps profile.put")
    eqv proto.parse "$(printf '%s\n' "$o" | sed -n 's/^parse=//p')" ok
    eqv proto.legacy "$(printf '%s\n' "$o" | sed -n 's/^legacy_missing=//p')" rpm
    eqv proto.v2 "$(printf '%s\n' "$o" | sed -n 's/^v2_missing=//p')" profile.put
    eqv proto.errors "$(printf '%s\n' "$o" | sed -n 's/^errors=//p')" 2
    eqv proto.complete "$(python3 -I -c "$PY_PROTO" "$t/p.json" "hello" "ack" "caps" | sed -n 's/^legacy_missing=//p')" '-'
    printf '%s' '{"version":2,' > "$t/q.json"
    eqv proto.broken "$(python3 -I -c "$PY_PROTO" "$t/q.json" "hello" "ack" "caps" | sed -n 's/^parse=//p' | cut -d' ' -f1)" ERROR
    printf '%s' '{"version":2,"errors":[],"frames":{"hello":{"dir":"c2d","since":2}}}' > "$t/r.json"
    eqv proto.since "$(python3 -I -c "$PY_PROTO" "$t/r.json" "hello" "" "" | sed -n 's/^legacy_missing=//p')" hello
    # ---- refuter P1, P2: rows per transport
    mkdir -p "$t/fx"
    printf '%s\n' '{"section":"a","name":"1","steps":[]}' '{"section":"a","name":"2","transports":["tcp"],"steps":[]}' '' > "$t/fx/a.ndjson"
    printf '%s\n' '{"section":"b","name":"1","transports":["ws"],"steps":[]}' 'not json' '{"name":"no section"}' > "$t/fx/b.ndjson"
    eqv rows.count "$(python3 -I -c "$PY_ROWS" "$t/fx" | tr '\n' ' ')" 'rows=3 rows_ws=2 rows_tcp=2 bad_lines=2 '
    eqv rows.empty "$(python3 -I -c "$PY_ROWS" "$t/none" | head -n 1)" 'rows=0'
    # ---- helpers
    eqv keyof.hit "$(key_of 'wasm=committed tests=86/86 link=PASS' link)" PASS
    eqv keyof.miss "$(key_of 'wasm=committed tests=86/86' link)" ''
    eqv keyof.fixture "$(key_of 'protocol fixtures: transport=ws ok=104 total=104 failures=0' failures)" 0
    # ---- bench capture reader
    src good.log '[boot] === ESP32-S3 Signal Generator ===' '[wifi_link] appw: generated' '[wifi_link] SoftAP up : ssid="SignalGen-XXXX" pass=<set> ip=192.168.4.1 tcp=3333'
    src bad.log '[boot] === ESP32-S3 Signal Generator ===' '[wifi_link] SoftAP up : ssid="SignalGen-C3D4" pass="siggen-A1B2C3D4" ip=192.168.4.1 tcp=3333' 'abort() was called'
    g=$(bench_w "$t/good.log" | tr '\n' ' '); b=$(bench_w "$t/bad.log" | tr '\n' ' ')
    eqv bench.good.gen "$(key_of "$g" generated)" 1
    eqv bench.good.set "$(key_of "$g" pass_set)" 1
    eqv bench.good.pw "$(key_of "$g" pw_values)$(key_of "$g" old_pw)" 00
    eqv bench.bad.old "$(key_of "$b" old_pw)" 1
    eqv bench.bad.set "$(key_of "$b" pass_set)" 0
    eqv bench.bad.crash "$(key_of "$b" crash_lines)" 1
    # ---- refuter P8: the handshake probe, against a small local server with the contracted Origin rule
    if command -v node >/dev/null 2>&1; then
      node -e '
        const http = require("http"); const s = http.createServer((q, r) => { r.statusCode = 404; r.end(); });
        s.on("upgrade", (q, sock) => { const o = q.headers.origin;
          const ok = o === undefined || /^http:\/\/(127\.0\.0\.1|localhost)(:\d+)?$/.test(o);
          sock.end(q.url !== "/ws" ? "HTTP/1.1 404 Not Found\r\n\r\n" : ok ? "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n\r\n" : "HTTP/1.1 403 Forbidden\r\n\r\n"); });
        s.listen(0, "127.0.0.1", () => console.log(s.address().port)); setTimeout(() => process.exit(0), 20000);' > "$t/port" 2>/dev/null & spid=$!
      i=0; while [ $i -lt 50 ] && [ ! -s "$t/port" ]; do sleep 0.1; i=$((i+1)); done
      port=$(head -n 1 "$t/port" 2>/dev/null)
      eqv probe.none "$(ws_probe "${port:-1}" - /ws)" 101
      eqv probe.loopback "$(ws_probe "${port:-1}" http://127.0.0.1:8018 /ws)" 101
      eqv probe.null "$(ws_probe "${port:-1}" null /ws)" 403
      eqv probe.lookalike "$(ws_probe "${port:-1}" http://127.0.0.1.example.com /ws)" 403
      eqv probe.badpath "$(ws_probe "${port:-1}" - /other)" 404
      kill "$spid" 2>/dev/null; wait "$spid" 2>/dev/null
      eqv probe.closed "$(ws_probe "${port:-1}" - /ws)" ERR
    else echo "FAIL probe.node-missing"; fail=$((fail+1)); fi
    rm -rf "$t"
    echo "selftest: pass=$pass fail=$fail"
    [ "$fail" -eq 0 ] ;;

  *) echo "unknown id: $id (try: acceptance.sh list)" >&2; exit 2 ;;
esac
