#!/usr/bin/env bash
# Cycle 20 acceptance checks (plan 20 rev 4, sections 8, 20 and 21). The commands live here so that nothing is
# copied out of a markdown table.
#
#   acceptance.sh <ID> [REF]             run one check; prints its output lines, then "count=<n>" or key=value lines
#   acceptance.sh O.1 <from> <to> <gate> files a gate's commits touch outside its own list
#   acceptance.sh B.W <capture>          figures of one S3 boot capture (bench rows B-W.1, B-W.2)
#   acceptance.sh SEC.1 <nvs.bin> <out>  writes the WiFi secrets found in an NVS image (SoftAP password, station name and
#                                        password) to a file OUTSIDE the repository; prints counts and key names only
#   acceptance.sh NET.1 <ip>             protocol-1 greeting and hello of a board on the LAN (rows use the address from serial)
#   acceptance.sh FW.2 <ip>              the fixture rows marked "board" against a real board, both transports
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
APP_PARTITION=3080192  # the real limit of the image
FW_IMAGE_DELTA=98304   # ceilings of c20-FW (plan 20.7); the c20-W limits are inside them (plan 21.9 R-1)
FW_RAM_DELTA=5392

# Frame names that must be in contracts/protocol.json (plan 6.5).
LEGACY_C2D="hello list scan provision forgetWifi rpm start stop invert selBuiltin selNamed loadDsl sweep comp capStart capStop save"
LEGACY_D2C="ack tel link catBegin pat catEnd scanRes"
V2_FRAMES="caps prof profile.put profile.get profile.list profile.delete profile.apply profile.status profile.compile phase.set"
FIX_SECTIONS="greeting legacy_hello legacy_control legacy_unsupported hello_caps hello_version unknown_verb frame_errors put_get put_replace list_paging list_escape delete apply_scratch apply_stored status compile_paging compile_builtin_parity phase too_many_events errors limits base64"
NEW_TESTS="test_cmd_contract test_app_net test_app_net_exec test_app_net_fsm test_app_net_secrets test_rec_store test_rec_store_io test_rec_store_powercut test_rec_store_fill test_link_base64 test_link_ws test_link_session test_app_profile test_protocol_reference"
WIFI_SCEN="wifi_page_ap wifi_page_sta wifi_unavailable wifi_starting wifi_ap_pass_new wifi_ap_pass_set wifi_ap_pass_invalid wifi_join_scan wifi_join_typed wifi_join_failed wifi_join_timeout wifi_forget wifi_busy wifi_page_fallback wifi_retry_now wifi_forget_while_busy"
WIFI_IDS="wifi_one_command_per_tap wifi_qr_only_in_ap wifi_busy_disables wifi_pass_cleared_on_close wifi_invalid_pass_no_command wifi_stale_scan_ignored wifi_unavailable_no_buttons wifi_closed_during_join_no_crash wifi_fallback_reason_text wifi_scan_seq_match wifi_lan_open_notice"
NEW_CORE="core/rec_store core/link_proto core/link_ws core/app_profile"
XCORE="$NEW_CORE core/sig_model core/sig_codec core/sig_compile"     # everything the S3 image gains at gate FW1
# Every file a password passes through or that could log one (refuter M-4).
PW_FILES="$WLINK $WCREDS src/main.cpp $BUS_CPP src/exec_ports_esp.cpp core/app_core/Executor.cpp $NETEXEC $NET_CPP $WIFI_CPP"
# Scanned when present (they arrive at G1 rev 3 and at the FW gates).
PW_FILES_LATER="core/app_core/NetFsm.cpp $WL/link_sessions.cpp lib/link_fw/pack_file_lfs.cpp lib/link_fw/store_fw.cpp lib/link_fw/player_table.cpp"
MIN_STORE_FREE=589824     # 2 x 262,144 + 65,536 (plan 20.1 D-L23)
PROFILE_CALLS="ProfilePut ProfileGet ProfileDelete ProfileApply PhaseSet"

# ---- patterns ---------------------------------------------------------------------------------
# A log or on-screen-error statement (after string literals are removed) that names a secret.
RE_LOGCALL='(Serial\.(printf|print|println|write)|log_[eiwdv]|genLog|ESP_LOG[EWIDV]|ESP_EARLY_LOG[EWIDV]|LV_LOG(_TRACE|_INFO|_WARN|_ERROR|_USER)?|\blv_log[a-z_]*|\bprintf|\bputs|\bfprintf|\blog|\blogText|\buiError|\bui_show_error|\.error|\.line)[[:space:]]*\('
RE_PWIDENT='[a-z0-9_]*(pass|appw|psk|secret|entropy|sta_?ssid)[a-z0-9_]*|\b(pw|rnd)\b|\bu\.net\b|net(join|appass)[a-z]*'   # used with grep -i
RE_PRIVATE_IP='^(10\.[0-9]+\.[0-9]+\.[0-9]+|172\.(1[6-9]|2[0-9]|3[01])\.[0-9]+\.[0-9]+|192\.168\.[0-9]+\.[0-9]+)$'
RE_BUSY_RELEASE='s_net_busy[[:space:]]*(\.[[:space:]]*(store[[:space:]]*\([[:space:]]*false|clear[[:space:]]*\()|=[[:space:]]*false)'
RE_BUSY_PLAINSET='s_net_busy[[:space:]]*(\.[[:space:]]*store[[:space:]]*\([[:space:]]*true|=[[:space:]]*true)'
RE_RECONNECT='WiFi\.reconnect[[:space:]]*\(|\besp_wifi_connect[[:space:]]*\('
RE_BUSY_XCHG='\.exchange[[:space:]]*\([[:space:]]*true|test_and_set[[:space:]]*\(|__atomic_test_and_set[[:space:]]*\('
RE_OWN_TIMING='\bk(StaJoin|StaRetry|StaRetryAuth|StaLostGrace|StaRejoinPause|ApLinger|ApIdleOff|ScanSaved|ScanAll|LeaveWait)Ms[[:space:]]*='  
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
OK_G1='^(contracts/protocol\.json|contracts/protocol/.+|contracts/fixtures/protocol/.+|contracts/profile_store/README\.md|contracts/fixtures/profile_store/.+|core/app_core/(Command\.h|Net\.(h|cpp)|NetExec\.(h|cpp)|NetFsm\.(h|cpp)|ProfileCmd\.h|Executor\.(h|cpp))|ports/(AppBus|INetControl|IRecordStore|IPackFile)\.h|test/(test_app_net|test_app_net_exec|test_app_net_fsm|test_app_net_secrets|test_cmd_contract|test_app_executor)\.cpp|test/(app_fake_host|exec16_ports)\.h|test/native_tests\.manifest)$'
OK_L2='^(core/rec_store/.+|test/test_rec_store[a-z_]*\.cpp|test/rec_ram_file\.h|test/native_tests\.manifest)$'
OK_L3='^(core/(link_proto|link_ws|app_profile)/.+|test/test_link_[a-z0-9_]+\.cpp|test/test_app_profile\.cpp|test/native_tests\.manifest)$'
OK_L4='^sim/device/.+$'
OK_L5='^studio/(src/(link|device|main|view)\.js|src/style\.css|index\.html|tests/(link|board)_[a-z0-9_]+\.spec\.mjs|tests/(sim_device|helpers)\.mjs|playwright\.config\.mjs|package\.json|tools/(min_link_tests|min_board_tests|link_shots)\.txt)$'
OK_G1B='^(core/app_core/Executor\.(h|cpp)|core/app_profile/.+|test/(test_app_executor|test_app_profile)\.cpp|test/native_tests\.manifest)$'
OK_FW1='^(platformio\.ini|lib/link_fw/(pack_file_lfs|store_fw)\.(h|cpp)|src/main\.cpp|src/exec_ports_esp\.(h|cpp))$'
OK_FW2='^(lib/wifi_link/(wifi_link|link_sessions)\.(h|cpp)|src/app_bus\.cpp|src/app_bus_owner\.h)$'
OK_FW3='^(lib/link_fw/player_table\.(h|cpp)|src/main\.cpp|src/exec_ports_esp\.(h|cpp))$'
OK_L6='^(studio/tools/loop_b\.sh|tools/run_pipeline\.sh|\.claude/skills/(studio-verify|run-pipeline)/SKILL\.md)$'
OK_W1='^(lib/wifi_link/wifi_(link|creds)\.(h|cpp)|src/(main|app_bus|exec_ports_esp)\.cpp|src/(app_bus_owner|exec_ports_esp)\.h|include/lv_conf\.h)$'
OK_W2='^(lib/ui_lvgl/screens_base/(screen_wifi\.cpp|screens_base\.(h|cpp))|lib/ui_lvgl/(ui_internal\.h|ui_widgets\.cpp)|sim/lvgl/(fake_bus\.(h|cpp)|lv_conf_sim\.h|CMakeLists\.txt|scenarios/[^/]+|scenarios\.h|audit_baseline\.txt)|boards/host_sim/[^/]+)$'
OK_REPORTS='^_1\.Plans/\.cycle20-reports/'

# ---- helpers ----------------------------------------------------------------------------------
count() { local n=0 l; while IFS= read -r l; do printf '%s\n' "$l"; n=$((n+1)); done; echo "count=$n"; }
c19() { if [ -f "$C19" ]; then bash "$C19" "$@"; else echo "NO-FILE $C19"; fi; }
# <file> <key>: everything after the first "=" of the first line "key=...". (The value of "keys=" is itself a list of
# key=value words, so splitting on every "=" lost all of it: G-M1 defect in rows B.1-B.3.)
kv() { [ -f "$1" ] && awk -v k="$2" 'index($0, k "=") == 1 { print substr($0, length(k) + 2); exit }' "$1"; }
# stdin: output of tools/run_pipeline.sh. The LOOP B line (status, scope, link, webserial) and the PIPELINE verdict.
pipeline_keys() { awk '
  /^LOOP B / { n++; st = $4; for (i = 5; i <= NF; i++) { split($i, kv, "="); if (kv[1] == "scope" || kv[1] == "link" || kv[1] == "webserial" || kv[1] == "exit") v[kv[1]] = kv[2] } }
  /^PIPELINE / { p = $2 }
  END { print "loop_b_lines=" n + 0; print "loop_b_status=" (st == "" ? "NONE" : st); print "loop_b_exit=" (v["exit"] == "" ? "NONE" : v["exit"])
        print "scope=" v["scope"]; print "link=" v["link"]; print "webserial=" v["webserial"]; print "pipeline=" (p == "" ? "NONE" : p) }'; }
# The 19 error codes of protocol 2, and where each is produced in a host test (plan 21.10 ruling R-L4).
ERR_CODES="BAD_FRAME UNKNOWN_VERB BAD_ARGS BAD_BASE64 BAD_RECORD TOO_LARGE BAD_KEY NOT_FOUND STORE_FULL STORE_IO STORE_DAMAGED COMPILE PERIOD_TOO_SHORT NO_PROFILE UNSUPPORTED BUSY QUEUE_FULL TOO_MANY_EVENTS PLAYER_LIMIT"
code_hits() { # <code> <files...>: files in which the code appears as a whole word
  local c=$1; shift; [ $# -gt 0 ] || { echo 0; return; }; grep -lE "(^|[^A-Z_])$c([^A-Z_]|$)" "$@" 2>/dev/null | wc -l; }
key_of() { printf '%s\n' "$1" | tr ' ' '\n' | awk -F= -v k="$2" '$1==k{print $2; exit}'; }   # <"a=1 b=2"> <key>
nocomment() { sed -E 's@//.*$@@; s@/\*.*\*/@@g' "$@"; }            # C/C++ line comments and one-line blocks
nostr() { sed -E 's/"([^"\\]|\\.)*"/""/g'; }                        # string literals emptied
stmts() { tr '\n' ' ' | sed -E 's/;/;\n/g'; }                       # one statement per line
# A member function that happens to be called puts (a local text sink) is not the C library's. printf is left alone:
# Serial.printf is a member call and must count.
nomember() { sed -E 's/(\.|->)puts[[:space:]]*\(/\1sink_write(/g; s/\b(void|bool|int|size_t)[[:space:]]+puts[[:space:]]*\(/\1 sink_write(/g'; }
# Log statements of a file that name a secret outside a string literal.
pw_logs() { nocomment "$1" 2>/dev/null | stmts | nomember | grep -E "$RE_LOGCALL" | nostr | grep -iE "$RE_PWIDENT"; }
# Any log statement at all (for the files that may have none).
any_logs() { nocomment "$1" 2>/dev/null | stmts | nomember | grep -cE "$RE_LOGCALL"; }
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
secret_scan() { # <secrets file> <files...>: prints "<values searched> <files with a hit> <values too short to search>"; names of
  # the files with a hit go to stderr; never a value. A value of 4 to 7 characters (a short network name) is searched as a whole
  # word; shorter ones are not searched and are counted.
  local sf=$1 v n=0 h=0 k=0 f w; shift
  while IFS= read -r v || [ -n "$v" ]; do
    [ -n "$v" ] || continue
    if [ "${#v}" -lt 4 ]; then k=$((k+1)); continue; fi
    n=$((n+1)); w=""; [ "${#v}" -lt 8 ] && w=w
    for f in "$@"; do if grep -q${w}F -- "$v" "$f" 2>/dev/null; then h=$((h+1)); echo "SECRET-IN $f" >&2; fi; done
  done < "$sf"
  echo "$n $h $k"; }
ini_diff() { # stdin: a diff of platformio.ini; only the build_src_filter line may change (plan 20.3.5)
  awk '/^(\+\+\+|---)/ { next }
       /^\+/ { a++; if ($0 ~ /^\+[[:space:]]*build_src_filter[[:space:]]*=/) f++; else o++ }
       /^-/  { d++; if ($0 ~ /^-[[:space:]]*build_src_filter[[:space:]]*=/) f++; else o++ }
       END { print "ini_added=" a + 0; print "ini_removed=" d + 0; print "ini_filter_lines=" f + 0; print "ini_other_lines=" o + 0 }'; }
bench_n() { # <capture>: the WiFi history and the memory figures of the [wifi_link] lines (plan 21.4); numbers and names of modes only.
  # free_int is the value at the moment of a line; low_int is the lowest value since boot, so its minimum over a capture is the
  # worst case of every boot in it, and it is filed under the mode of the line that first showed it.
  awk '
    function val(k,   i, kv) { for (i = 1; i <= NF; i++) { split($i, kv, "="); if (kv[1] == k) return kv[2] } return "" }
    function low(cur, v) { return (v == "") ? cur : ((cur == "" || v + 0 < cur + 0) ? v : cur) }
    function show(v) { return v == "" ? "NONE" : v }
    /\[wifi_link\] link:/ { m = val("mode"); if (m != last) { modes = modes (modes == "" ? "" : ",") m; last = m }
                            reason = val("reason"); ap = val("ap"); if (m == "Sta" && first == "") first = val("t") }
    /\[wifi_link\] mem:/  { n++; m = val("mode"); t = val("t") + 0; cnt[m]++; fm[m] = low(fm[m], val("free_int"))
                            l = val("low_int"); if (l != "" && (lmin == "" || l + 0 < lmin + 0)) { lmin = l; lmode = m }
                            if (pt != "" && t >= pt && t - pt > gap) gap = t - pt
                            pt = t; st = low(st, val("stack_free")); ms = low(ms, val("mgr_stack_free")) }
    /\[wifi_link\] retry:/ { r++; if (val("found") == "1") rf++
                             if (val("scan") == "ok") { so++; rm = low(rm, val("ms")) } else if (val("scan") == "fail") sf++ }
    /\[wifi_link\] join:/  { j++; jo[val("origin")]++ }
    /\[wifi_link\] creds:/ && /committed/ { cc++ }
    /\[wifi_link\] evq:/   { d = val("dropped") + 0; if (d > ed) ed = d }
    /SoftAP up/ { sa++ }
    /\[wifi_link\]/ && /ssid=/ && !/SoftAP/ { names++ }
    END { print "modes=" show(modes); print "reason_last=" show(reason); print "ap_last=" show(ap); print "first_sta_ms=" show(first)
          print "retry_lines=" r + 0; print "retry_found=" rf + 0; print "retry_scan_ok=" so + 0; print "retry_scan_fail=" sf + 0; print "retry_ms_min=" show(rm)
          print "join_starts=" j + 0
          split("boot rejoin retry lcd provision return", o, " "); for (i = 1; i <= 6; i++) print "join_" o[i] "=" jo[o[i]] + 0
          print "creds_commits=" cc + 0; print "evq_dropped=" ed + 0
          print "mem_lines=" n + 0; print "mem_lines_sta=" cnt["Sta"] + 0; print "mem_lines_fallback=" cnt["Fallback"] + 0; print "mem_lines_ap=" cnt["Ap"] + 0
          print "mem_max_gap_ms=" (n > 1 ? gap + 0 : "NONE")
          print "free_int_min_sta=" show(fm["Sta"]); print "free_int_min_fallback=" show(fm["Fallback"]); print "free_int_min_ap=" show(fm["Ap"])
          print "low_int_min=" show(lmin); print "low_int_min_mode=" show(lmode)
          print "stack_free_min=" show(st); print "mgr_stack_free_min=" show(ms); print "softap_lines=" sa + 0; print "sta_name_prints=" names + 0 }' "$1"; }
net1() { # <ip> [port]: protocol-1 greeting and hello over raw TCP; prints flags and the mode text only (the frame holds the network name)
  node -e '
    const net = require("net"); const [host, port] = process.argv.slice(1); let buf = "", frames = [], sent = false, done = false;
    const fin = (ok) => { if (done) return; done = true; s.destroy();
      const t = (n) => frames.some((f) => f.t === n) ? 1 : 0; const g = frames[0] || {};
      console.log("tcp=" + (ok ? "ok" : "FAIL")); console.log("greeting_link=" + (g.t === "link" ? 1 : 0));
      console.log("hello_tel=" + t("tel")); console.log("cat_begin=" + t("catBegin"));
      console.log("link_mode=" + (typeof g.mode === "string" && /^[A-Z]+$/.test(g.mode) ? g.mode : "NONE")); };
    const s = net.connect(+port, host);
    s.on("data", (d) => { buf += d; let i;
      while ((i = buf.indexOf("\n")) >= 0) { const l = buf.slice(0, i).trim(); buf = buf.slice(i + 1); if (!l) continue;
        try { frames.push(JSON.parse(l)); } catch (e) { frames.push({ t: "BAD" }); }
        if (!sent) { sent = true; s.write("{\"t\":\"hello\"}\n"); }
        if (frames.some((f) => f.t === "catBegin") && frames.some((f) => f.t === "tel")) fin(true); } });
    s.on("error", () => fin(false)); setTimeout(() => fin(frames.length > 0), 4000);' "$1" "${2:-3333}" 2>/dev/null || echo "NO-TOOL"; }
committed_text() { # everything that is or will be committed and can hold text from the bench
  ls captures/cycle20/*.log captures/cycle20/*.txt 2>/dev/null
  find _1.Plans/.cycle20-reports -type f \( -name '*.json' -o -name '*.md' -o -name '*.txt' -o -name '*.log' \) 2>/dev/null
  ls _2.Outcomes/20.* _3.User-Verification-Instructions/20.* 2>/dev/null; }
ws_probe() { # <port> <origin or -> <path> [host]: the HTTP status of one WebSocket upgrade request
  node -e '
    const net = require("net"); const [port, origin, path, host] = process.argv.slice(1);
    const s = net.connect(+port, host, () => s.write("GET " + path + " HTTP/1.1\r\nHost: " + host + ":" + port +
      "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n" +
      (origin === "-" ? "" : "Origin: " + origin + "\r\n") + "\r\n"));
    let b = "", done = false;
    const out = (t) => { if (!done) { done = true; console.log(t); s.destroy(); } };
    s.on("data", (d) => { b += d; const m = b.match(/^HTTP\/1\.[01] (\d{3})/); if (m) out(m[1]); });
    s.on("error", () => out("ERR")); s.on("close", () => out("CLOSED"));
    setTimeout(() => out("TIMEOUT"), 2000);' "$1" "$2" "$3" "${4:-127.0.0.1}" 2>/dev/null || echo "NO-TOOL"; }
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
rows = ws = tcp = bad = bws = btcp = 0
for f in sorted(glob.glob(os.path.join(sys.argv[1], "*.ndjson"))):
    for line in open(f, encoding="utf-8"):
        if not line.strip(): continue
        try: r = json.loads(line)
        except Exception: bad += 1; continue
        if not isinstance(r, dict) or "section" not in r: bad += 1; continue
        t = r.get("transports", ["tcp", "ws"]); rows += 1; ws += "ws" in t; tcp += "tcp" in t
        if r.get("board") is True: bws += "ws" in t; btcp += "tcp" in t
print("rows=%d" % rows); print("rows_ws=%d" % ws); print("rows_tcp=%d" % tcp); print("bad_lines=%d" % bad)
print("rows_board_ws=%d" % bws); print("rows_board_tcp=%d" % btcp)
print("sim_rows_ws=%d" % (ws - bws)); print("sim_rows_tcp=%d" % (tcp - btcp))'
# The WiFi secrets of an NVS image, by key: namespace "wifi", string keys appw, ssid, pass. Written entries only (an erased
# entry is an old value). Appends the values to the output file (mode 600); prints counts and key names, never a value.
PY_NVS='
import os, re, struct, sys
d = open(sys.argv[1], "rb").read(); PAGE = 4096; ns = {}; found = []
for p in range(0, len(d) - PAGE + 1, PAGE):
    pg = d[p:p + PAGE]
    if struct.unpack_from("<I", pg, 0)[0] == 0xFFFFFFFF: continue
    seq = struct.unpack_from("<I", pg, 4)[0]; i = 0
    while i < 126:
        st = (pg[32 + i // 4] >> ((i % 4) * 2)) & 3; e = pg[64 + i * 32:96 + i * 32]; span = e[2]
        if st != 2 or span < 1 or span > 126 - i: i += 1; continue
        key = e[8:24].split(b"\0")[0].decode("latin1")
        if e[0] == 0 and e[1] == 0x01: ns[e[24]] = key
        elif e[1] == 0x21:
            size = struct.unpack_from("<H", e, 24)[0]
            found.append((seq, i, e[0], key, pg[64 + (i + 1) * 32:64 + (i + span) * 32][:size].split(b"\0")[0]))
        i += span
vals = {}
for seq, i, n, key, v in sorted(found):
    if ns.get(n) == "wifi" and key in ("appw", "ssid", "pass") and v: vals[key] = v
if "appw" not in vals:
    m = [x for x in re.findall(rb"[0-9a-hjkmnp-tv-z]{4}-[0-9a-hjkmnp-tv-z]{4}-[0-9a-hjkmnp-tv-z]{4}", d) if x != b"sim0-sim0-sim0"]
    if m: vals["appw~shape"] = m[-1]
print("values=%d" % len(vals)); print("kinds=" + (",".join(sorted(vals)) or "-"))
if vals:
    fd = os.open(sys.argv[2], os.O_WRONLY | os.O_CREAT | os.O_APPEND, 0o600)
    os.write(fd, b"".join(v + b"\n" for _, v in sorted(vals.items()))); os.close(fd); print("written=1")
else: print("written=0")'
size_keys() { # <size.txt>: the build figures, the deltas against c19-G9f, the share of the partition, and the room left under
  # the c20-FW ceilings (plan 21.9 R-1: the limits of c20-W may move, the ceilings may not)
  grep -E '^(ram_used|flash_used|image_bytes|warnings)=' "$1"
  awk -F= -v r="$BASE_RAM" -v i="$BASE_IMAGE" -v p="$APP_PARTITION" -v fi="$FW_IMAGE_DELTA" -v fr="$FW_RAM_DELTA" '
    $1 == "ram_used"    { print "ram_delta=" $2 - r; print "fw_room_ram=" r + fr - $2 }
    $1 == "image_bytes" { print "image_delta=" $2 - i; print "image_pct_x10=" int($2 * 1000 / p); print "fw_room_image=" i + fi - $2 }' "$1"; }
bench_w() { # <capture>: numbers only
  echo "banners=$(grep -c '\[boot\] === ESP32-S3 Signal Generator ===' "$1")"
  echo "crash_lines=$(grep -cE 'abort\(\)|Backtrace|Rebooting|Guru Meditation|lock_init' "$1")"
  echo "generated=$(grep -c '\[wifi_link\] appw: generated' "$1")"
  echo "loaded=$(grep -c '\[wifi_link\] appw: loaded' "$1")"
  echo "nvs_write_failed=$(grep -c '\[wifi_link\] appw: nvs write failed' "$1")"
  echo "appw_invalid=$(grep -cE '\[wifi_link\] (appw: invalid|SoftAP not started: stored password invalid)' "$1")"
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
        if [ -f "$f" ]; then size_keys "$f"; else echo "NO-ARTIFACT $f"; fi ;;

  # ---- whole cycle: things that must not change ----
  K.1) # locked areas, deferred trees, build files, the WASM module, frozen references
       git diff "$BASE" --numstat -- partitions_signalgen.csv boards/esp32-s3-n4r8.json boards/jc4827w543 \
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
       if [ -f "$ELF" ]; then xtensa-esp-elf-nm -C "$ELF" 2>/dev/null | grep -cE '[[:space:]](link|linkp|rec|ws|sig|app_profile)::' | sed 's/^/core_syms=/'
       else echo "NO-ARTIFACT $ELF"; fi ;;
  K.5) # tools/run_pipeline.sh: only the loop B lines of plan 6.9
       git diff "$BASE" --numstat -- tools/run_pipeline.sh | awk '{a+=$1; d+=$2} END{print "added=" a+0; print "removed=" d+0}'
       echo "partial_counter=$(grep -cE '^n_partial=0' tools/run_pipeline.sh)"
       echo "exit4=$(grep -cE 'overall=PARTIAL; final_rc=4' tools/run_pipeline.sh)"
       echo "pass_arm=$(fn_body tools/run_pipeline.sh 'run_loop_b()' | grep -cE '^[[:space:]]*PASS\)[[:space:]]*L_STATUS=PASS; L_EXIT=0 ;;')"
       echo "fixed_scope_text=$(fn_body tools/run_pipeline.sh 'run_loop_b()' | grep -c 'scope=editor link=NOT-RUN')" ;;
  K.6) # platformio.ini: one line, build_src_filter, at gate FW1; nothing before it (plan 20.3.5)
       git diff "$BASE" -- platformio.ini | ini_diff ;;
  O.1) # <from> <to> <gate>: every file between two commits belongs to the gate (plan 5)
       case "$GATE" in
         G1) ok=$OK_G1 ;; L2) ok=$OK_L2 ;; L3) ok=$OK_L3 ;; L4) ok=$OK_L4 ;; L5) ok=$OK_L5 ;; L6) ok=$OK_L6 ;;
         W1) ok=$OK_W1 ;; W2) ok=$OK_W2 ;; G1b) ok=$OK_G1B ;; FW1) ok=$OK_FW1 ;; FW2) ok=$OK_FW2 ;; FW3) ok=$OK_FW3 ;;
         *) echo "usage: acceptance.sh O.1 <from> <to> <G1|L2|L3|L4|L5|L6|W1|W2|G1b|FW1|FW2|FW3>" >&2; exit 2 ;;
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
       run_test test_app_net_exec 'merge_cases|busy_writers|pickup_timeout_cases|run_timeout_cases|late_result_kept|take_before_timeout|scan_before_done|forget_while_busy_sent|unavailable_request_calls|refused_while_busy'
       run_test test_app_net_secrets 'sentinel_checks|sentinel_leaks|unwiped_frees' ;;
  N.2) # the WiFi state machine: station first, SoftAP fallback, bounded joins, forget preempts (plan 20.3.2; after --logic)
       run_test test_app_net_fsm 'scan_during_join|scan_during_join_deadline|fsm_cases|boot_nocreds|boot_creds_ok|boot_creds_absent|boot_creds_wrong|router_off|router_off_repeated|router_on|reason_201|reason_200|reason_15|fallback_no_auto_join|retry_postponed|retry_now_overrides|retry_now_completes|join_ok|join_second_net_from_sta|join_fail_returns|join_from_fallback_ap_stays|commit_only_current|provision_commit_on_gotip|provision_join_bounded|provision_then_request|stale_gotip_dropped|stale_lost_dropped|leave_after_join_ignored|sta_ap_off_after_client|scan_frame_releases|scan_start_failed|scan_timeout|scan_during_bg_scan|scan_action_order|forget_preempts|sticky_done|radio_failed|busy_stuck_cases|illegal_actions' ;;

  # ---- L2: record store (the tests print these lines; loop C must have built them) ----
  T.1) run_test test_rec_store_io 'io_cases|io_index_leaks|io_size_restored|compact_nospace'
       run_test test_rec_store_powercut 'powercut_cases|third_state|header_cut_cases|header_bad_with_data|header_bad_no_data|header_newer_version|compact_cut_cases' ;;
  T.2) run_test test_rec_store_fill 'fill_records|fill_bytes|reopen_equal|overflow_code|fill_large_records|idx_overflow|idx_overflow_compact|list_file_reads' ;;

  # ---- L3: the new core units compiled for the S3, not linked (plan D-L8) ----
  X.1) if ! command -v xtensa-esp-elf-g++ >/dev/null 2>&1; then echo "NO-TOOL xtensa-esp-elf-g++"; else
         t=$(mktemp -d); n=0; e=0; text=0
         for f in $(for d in $XCORE; do ls "$d"/*.cpp 2>/dev/null; done); do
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
         # ruling R-O3: the simulator runs the rows that are not marked board; its total must be exactly that number
         rows=$(python3 -I -c "$PY_ROWS" $FIX | tr '\n' ' '); printf '%s\n' "$rows" | tr ' ' '\n' | grep -E '^sim_rows_(ws|tcp)='
         for tr_ in ws tcp; do
           res=$(node $r "$tr_" --bin "$b" 2>&1 | tail -n 1); want=$(key_of "$rows" "sim_rows_$tr_")
           if [ "$(key_of "$res" failures)" = 0 ] && [ "$(key_of "$res" transport)" = "$tr_" ]; then echo "$tr_=ok"; else echo "$tr_=FAIL"; fi
           echo "proto_$tr_=$(key_of "$res" ok)/$(key_of "$res" total)"
           if [ "$(key_of "$res" ok)" = "$want" ] && [ "$(key_of "$res" total)" = "$want" ]; then echo "proto_${tr_}_complete=1"; else echo "proto_${tr_}_complete=0"; fi
         done; fi ;;
  S.3) # [ip port]: WebSocket handshake by Origin, against the built simulator, or against a board on the LAN (refuter P8)
       b=$SIMDEV/build/sim_device
       if [ -n "${2:-}" ]; then h=$2; port=${3:-3334}
         echo "origin_none=$(ws_probe "$port" - /ws "$h")"
         echo "origin_loopback=$(ws_probe "$port" http://127.0.0.1:8018 /ws "$h")"
         echo "origin_localhost=$(ws_probe "$port" http://localhost:8018 /ws "$h")"
         echo "origin_null=$(ws_probe "$port" null /ws "$h")"
         echo "origin_foreign=$(ws_probe "$port" https://example.com /ws "$h")"
         echo "origin_lookalike=$(ws_probe "$port" http://127.0.0.1.example.com /ws "$h")"
         echo "bad_path=$(ws_probe "$port" - /other "$h")"
       elif [ ! -x $b ]; then echo "NO-ARTIFACT $b"; else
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
       rows=$(python3 -I -c "$PY_ROWS" $FIX | tr '\n' ' '); printf '%s\n' "$rows" | tr ' ' '\n' | grep -E '^sim_rows_(ws|tcp)='
       if [ -f "$f" ]; then k=$(kv "$f" keys); for x in tests link_tests proto_ws proto_tcp; do echo "$x=$(key_of "$k" $x)"; done
         for tr_ in ws tcp; do want=$(key_of "$rows" "sim_rows_$tr_")
           if [ "$(key_of "$k" "proto_$tr_")" = "$want/$want" ]; then echo "proto_${tr_}_complete=1"; else echo "proto_${tr_}_complete=0"; fi; done
       else echo "NO-ARTIFACT $f"; fi
       echo "min_tests=$(cat studio/tools/min_tests.txt 2>/dev/null | tr -d '[:space:]')"
       if [ -f studio/tools/min_link_tests.txt ]; then echo "min_link=$(tr -d '[:space:]' < studio/tools/min_link_tests.txt)"; else echo "min_link=NO-FILE"; fi ;;
  B.3) f="$OUT/studio/summary.txt"
       if [ -f "$f" ]; then k=$(kv "$f" keys); for x in verbs shots; do echo "$x=$(key_of "$k" $x)"; done; else echo "NO-ARTIFACT $f"; fi
       echo "cov_files=$(ls "$OUT"/studio/coverage/cov.*.txt 2>/dev/null | wc -l)"
       echo "shot_names=$(grep -cE '^[A-Za-z0-9_.-]+$' studio/tools/link_shots.txt 2>/dev/null || echo 0)"
       python3 -I -c 'import json,sys; d=json.load(open(sys.argv[1])); print("npm_deps=%d" % (len(d.get("dependencies",{}))+len(d.get("devDependencies",{}))))' studio/package.json ;;
  B.4) # <saved output of tools/run_pipeline.sh --studio>: the one LOOP B line and the pipeline verdict (plan 6.9)
       f=${2:-}; if [ -f "$f" ]; then pipeline_keys < "$f"; else echo "NO-ARTIFACT ${f:-<pipeline output file>}"; fi ;;
  L.4) # every error code is produced in at least one host test: a fixture row, a link spec, or a native link test (plan 21.10)
       m=""; n=0
       for c in $ERR_CODES; do
         fx=$(code_hits "$c" $FIX/*.ndjson); sp=$(code_hits "$c" studio/tests/link_*.spec.mjs); nt=$(code_hits "$c" test/test_link_session.cpp test/test_app_profile.cpp)
         echo "$c fixtures=$fx specs=$sp native=$nt"; if [ $((fx + sp + nt)) -eq 0 ]; then m="$m $c"; else n=$((n+1)); fi
       done
       echo "codes_tested=$n"; echo "codes_untested=${m:- -}" | tr -s ' ' ;;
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
       l=0; for f in $PW_FILES_LATER; do [ -f "$f" ] || continue; l=$((l+1)); c=$(pw_logs "$f" | wc -l); [ "$c" -gt 0 ] && { echo "$f:"; pw_logs "$f" | sed 's/^[[:space:]]*/    /' | cut -c1-160; }; n=$((n+c)); done
       echo "pw_log_statements=$n"; echo "files_scanned=$s"; echo "later_files_scanned=$l"; echo "files_missing=${m:- -}" | tr -s ' '
       c=0; for f in $NETEXEC $NET_CPP core/app_core/NetFsm.cpp; do [ -f "$f" ] && c=$((c + $(any_logs "$f"))); done; echo "net_core_log_calls=$c"
       grep -cE 'pass=<set>' $WLINK | sed 's/^/pass_set_lines=/' ;;
  W.2) echo "mac_derivation=$(grep -cE "$RE_MACDERIVE" $WLINK)"; echo "literal_fallback=$(grep -cE "$RE_FALLBACK" $WLINK $WCREDS | awk -F: '{s+=$2} END{print s+0}')"
       # ruling R-2 (plan 21.9): an invalid stored password is said on serial, without the value, and the SoftAP stays off
       echo "invalid_appw_lines=$(grep -cE '\[wifi_link\] (appw: invalid|SoftAP not started: stored password invalid)' $WLINK)" ;;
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
       c=$(grep -cF 'WiFi off (no PSRAM)' $WIFI_CPP 2>/dev/null); echo "page_text=${c:-0}"
       # m5: a failed start is reported, not silent
       echo "init_checked=$(nocomment src/main.cpp | grep -cE 'if[[:space:]]*\([[:space:]]*![[:space:]]*wifiLinkInit[[:space:]]*\(')"
       if grep -qE '^bool wifiLinkInit\(' $WLINK && fn_body $WLINK 'bool wifiLinkInit(' | grep -q 'pdPASS'; then echo "task_create_checked=1"; else echo "task_create_checked=0"; fi ;;
  W.10) # report and request paths: no call, call() untouched, call types, the busy guard (refuter F1, F5, F6)
       grep -rnE '\bapp_bus::call[[:space:]]*\(' $WL 2>/dev/null | wc -l | sed 's/^/wifi_link_calls=/'
       if [ "$(git show "$BASE:$BUS_CPP" | sed -n '/^bool app_bus::call(/,/^}/p')" = "$(fn_body $BUS_CPP 'bool app_bus::call(')" ]; then echo "call_body_same=1"; else echo "call_body_same=0"; fi
       b=$(fn_body $BUS_CPP 'bool isCallType(' | nocomment); n=0
       for t in $PROFILE_CALLS; do printf '%s\n' "$b" | grep -qE "CmdType::$t\b" && n=$((n+1)); done; echo "calltype_profile=$n"
       echo "calltype_report=$(printf '%s\n' "$b" | grep -oE 'CmdType::(LinkReport|NetScanReport|NetJoin|NetForget|NetApPassNew|NetApPassSet|NetScan)\b' | wc -l)"
       # m4: one test-and-set for the busy flag, used by the request path, provision and scan
       n=0; for f in $WLINK $WL/link_sessions.cpp; do n=$((n + $(hits "$f" "$RE_BUSY_XCHG"))); done; echo "busy_exchange_sites=$n"
       echo "try_acquire_refs=$(hits $WLINK '\bnetBusyTryAcquire[[:space:]]*\(')"
       # rev 4 (R3-3): the flag is cleared at one place, the handling of kActReleaseBusy, and set nowhere but in the exchange
       n=0; q=0; for f in $WLINK $WL/link_sessions.cpp; do n=$((n + $(hits "$f" "$RE_BUSY_RELEASE"))); q=$((q + $(hits "$f" "$RE_BUSY_PLAINSET"))); done
       echo "busy_release_sites=$n"; echo "busy_plain_sets=$q"; echo "release_action_refs=$(hits $WLINK '\bkActReleaseBusy\b')" ;;
  W.13) # wifi_link is the driver of app::NetFsm and prints the contracted lines (plan 20.3.2, 20.3.5)
       echo "fsm_step_calls=$(hits $WLINK '\bnetFsmStep[[:space:]]*\(')"
       echo "fsm_fill_calls=$(hits $WLINK '\bnetFsmFill[[:space:]]*\(')"
       echo "own_timing_consts=$(hits $WLINK "$RE_OWN_TIMING")"
       echo "sta_field_lines=$(grep -cE 'sta=(<set>|%s)' $WLINK)"
       for k in link mem retry join creds evq; do echo "${k}_lines=$(grep -cF "[wifi_link] $k:" $WLINK)"; done
       # rev 4 (R3-1, R3-7): the machine owns every connection attempt; events travel in one ordered queue
       echo "auto_reconnect_off=$(hits $WLINK 'setAutoReconnect[[:space:]]*\([[:space:]]*false[[:space:]]*\)')"
       echo "auto_reconnect_on=$(hits $WLINK 'setAutoReconnect[[:space:]]*\([[:space:]]*true[[:space:]]*\)')"
       echo "reconnect_calls=$(hits $WLINK "$RE_RECONNECT")"
       echo "begin_sites=$(hits $WLINK 'WiFi\.begin[[:space:]]*\(')"
       echo "event_flags=$(hits $WLINK '\bs_evt(GotIp|StaDiscon)\b')"
       if fn_body $WLINK 'void onWifiEvent(' | nocomment | grep -qE '\bxQueueSend(ToBack)?[[:space:]]*\('; then echo "event_queue=1"; else echo "event_queue=0"; fi ;;
  FW.1) # the second caller of the bus has its own semaphore; call() is untouched (plan 20.3.4)
       echo "decl=$(nocomment ports/AppBus.h | grep -cE '\bbool[[:space:]]+callFromLink[[:space:]]*\(')"
       if [ "$(grep -cE '\bs_link_call_done\b' $BUS_CPP)" -ge 2 ]; then echo "link_sem_distinct=1"; else echo "link_sem_distinct=0"; fi
       echo "shared_sem_in_link_call=$(fn_body $BUS_CPP 'bool app_bus::callFromLink(' | grep -cE '\bs_call_done\b')"
       if [ "$(git show "$BASE:$BUS_CPP" | sed -n '/^bool app_bus::call(/,/^}/p')" = "$(fn_body $BUS_CPP 'bool app_bus::call(')" ]; then echo "call_body_same=1"; else echo "call_body_same=0"; fi
       echo "link_call_users=$(grep -rlE '\bcallFromLink[[:space:]]*\(' src lib core 2>/dev/null | grep -vE '^src/app_bus\.cpp$' | sort | tr '\n' ' ')" ;;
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
  SEC.1) # <nvs image> <output file outside the repository>: the WiFi secrets by NVS key; prints counts and key names only
       bin=${2:-}; outf=${3:-}
       if [ -z "$bin" ] || [ -z "$outf" ]; then echo "usage: acceptance.sh SEC.1 <nvs.bin> <file outside the repository>" >&2; exit 2; fi
       if [ ! -f "$bin" ]; then echo "NO-ARTIFACT $bin"; exit 0; fi
       d=$(cd -- "$(dirname -- "$outf")" 2>/dev/null && pwd -P) || { echo "refused=no-directory"; exit 0; }
       case "$d/" in "$(pwd -P)"/*) echo "refused=in-repo"; exit 0 ;; esac
       python3 -I -c "$PY_NVS" "$bin" "$outf" 2>/dev/null || echo "values=PARSE-ERROR" ;;
  RED.1) set -- $(committed_text)
       echo "files=$#"
       echo "mac=$(redact_scan "$RE_MAC" "$@")"; echo "old_pw=$(redact_scan "$RE_OLDPW" "$@")"
       if [ -n "${C20_SECRETS:-}" ] && [ -f "$C20_SECRETS" ]; then
         read -r sv sh sk <<< "$(secret_scan "$C20_SECRETS" "$@" 2> >(sed 's/^/  /' >&2))"
         echo "secret_values=$sv"; echo "secret_hits=$sh"; echo "secret_skipped_short=$sk"
       else echo "secret_values=NO-FILE"; echo "secret_hits=NOT-CHECKED"; fi
       # the generated format is searched for in captures only: prose such as "sync-then-read" has the same shape
       set -- $(ls captures/cycle20/*.log captures/cycle20/*.txt 2>/dev/null)
       echo "capture_files=$#"; echo "new_pw=$(redact_scan "$RE_NEWPW" "$@")"
       # pictures cannot be searched: a person looks at each one (the simulator's own screenshots hold the fixed value only)
       { git diff --name-only --diff-filter=A "$BASE" 2>/dev/null; git ls-files --others --exclude-standard 2>/dev/null; } | grep -iE "$RE_IMAGE" | grep -vE '^\.pipeline' | sort -u | sed 's/^/image /' | count | sed 's/^count=/images=/' ;;

  RED.2) # flash and NVS images hold the credentials in clear: none is tracked, and the ignore rule covers them
       echo "tracked_bins=$(git ls-files captures 2>/dev/null | grep -ciE '\.(bin|img)$')"
       if git check-ignore -q captures/cycle20/any-name.bin 2>/dev/null; then echo "bin_ignored=1"; else echo "bin_ignored=0"; fi ;;

  B.W) f=${2:-captures/cycle20/C20-B-W.1-boot.log}
       if [ -f "$f" ]; then bench_w "$f"; else echo "NO-ARTIFACT $f"; fi ;;

  # ---- rev 3: the board on the LAN (plan 20.6). Rows take the address printed on serial, never a host name ----
  B.N) f=${2:-}; if [ -f "$f" ]; then bench_n "$f"; else echo "NO-ARTIFACT ${f:-<capture>}"; fi ;;
  FS.1) f=${2:-}
       if [ -f "$f" ]; then
         l=$(grep -m1 -E '\[LittleFS\] mounted: total=[0-9]+ used=[0-9]+' "$f")
         if [ -z "$l" ]; then echo "fs_total=MISSING"; else
           t=$(printf '%s\n' "$l" | sed -E 's/.*total=([0-9]+).*/\1/'); u=$(printf '%s\n' "$l" | sed -E 's/.*used=([0-9]+).*/\1/')
           echo "fs_total=$t"; echo "fs_used=$u"; echo "fs_free=$((t - u))"; echo "store_fits=$([ $((t - u)) -ge $MIN_STORE_FREE ] && echo 1 || echo 0)"; fi
       else echo "NO-ARTIFACT ${f:-<capture>}"; fi ;;
  NET.ip) f=${2:-}
       if [ -f "$f" ]; then ip=$(grep -E '\[wifi_link\] link:.* mode=Sta ' "$f" | tail -n 1 | sed -nE 's/.* ip=([0-9.]+).*/\1/p')
         echo "board_ip=${ip:-NONE}"; echo "private=$(printf '%s\n' "$ip" | grep -cE "$RE_PRIVATE_IP")"
       else echo "NO-ARTIFACT ${f:-<capture>}"; fi ;;
  NET.1) if [ -z "${2:-}" ]; then echo "usage: acceptance.sh NET.1 <ip> [port]" >&2; exit 2; fi
       net1 "$2" "${3:-3333}" ;;
  FW.2) # <ip>: fixture rows marked "board" against the board; totals must equal those rows (plan D-L24)
       r=$SIMDEV/run_fixtures.mjs
       if [ -z "${2:-}" ]; then echo "usage: acceptance.sh FW.2 <ip>" >&2; exit 2; fi
       if [ ! -f $r ]; then echo "NO-FILE $r"; else
         python3 -I -c "$PY_ROWS" $FIX | grep -E '^rows_board_(ws|tcp)='
         for tr_ in ws tcp; do
           res=$(node $r "$tr_" --host "$2" 2>&1 | tail -n 1)
           if [ "$(key_of "$res" failures)" = 0 ] && [ "$(key_of "$res" transport)" = "$tr_" ] && [ "$(key_of "$res" device)" = board ]; then echo "board_$tr_=ok"; else echo "board_$tr_=FAIL"; fi
           echo "proto_board_$tr_=$(key_of "$res" ok)/$(key_of "$res" total)"
         done; fi ;;
  FW.3) f=${2:-}
       if [ -f "$f" ]; then
         echo "probe_ok=$(grep -cE '\[store\] probe: append=1 sync=1 truncate=1 rename=1' "$f")"
         echo "probe_bad=$(grep -E '\[store\] probe:' "$f" | grep -cE '=0')"
         echo "store_ok=$(grep -cE '\[store\] ok records=[0-9]+' "$f")"; echo "store_off=$(grep -cE '\[store\] off:' "$f")"
         l=$(grep -E '\[store\] ok ' "$f" | tail -n 1)
         for k in records bytes max idx open_ms; do v=$(printf '%s\n' "$l" | tr ' ' '\n' | awk -F= -v k="$k" '$1==k{print $2; exit}'); echo "store_$k=${v:-NONE}"; done
       else echo "NO-ARTIFACT ${f:-<capture>}"; fi ;;
  FW.5) f=${2:-}
       if [ -s "$f" ]; then
         node -e 'const s = JSON.parse(require("fs").readFileSync(process.argv[1], "utf8")).stats || {};
                  for (const k of ["expected", "unexpected", "skipped", "flaky"]) console.log(k + "=" + (Number.isInteger(s[k]) ? s[k] : "NONE"));' "$f" 2>/dev/null || echo "expected=PARSE-ERROR"
       else echo "NO-ARTIFACT ${f:-<report.json>}"; fi
       if [ -f studio/tools/min_board_tests.txt ]; then echo "min_board=$(tr -d '[:space:]' < studio/tools/min_board_tests.txt)"; else echo "min_board=NO-FILE"; fi ;;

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
    # a local sink with a member named puts (as core/app_core/Net.cpp has) is not a log call; the C function is
    src sink.cpp 'struct Sink { char* out; void puts(const char* s) { for (; *s; ++s) put(*s); } };' '  k.puts("WIFI:T:WPA;");' '  k.puts(pass);' '  w->puts(ssid);'
    eqv anylog.member "$(any_logs "$t/sink.cpp")" 0
    eqv pwlog.member "$(pw_logs "$t/sink.cpp" | wc -l)" 0
    src cputs.cpp '  puts(pass);' '  Serial.printf("%s", s_appw);' '  ::printf("%s\n", pw);'
    eqv anylog.cfunc "$(any_logs "$t/cputs.cpp")" 3
    eqv pwlog.cfunc "$(pw_logs "$t/cputs.cpp" | wc -l)" 3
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
    eqv secret.values "$(secret_scan "$t/secrets.txt" "$t/rep2.md" 2>/dev/null)" '2 0 1'
    eqv secret.hit.shape "$(secret_scan "$t/secrets.txt" "$t/rep2.md" "$t/rep3.log" 2>/dev/null)" '2 1 1'
    printf '%s\n' 'typed Workshop#Net"2026 here' > "$t/rep5.txt"
    eqv secret.hit.typed "$(secret_scan "$t/secrets.txt" "$t/rep5.txt" "$t/rep3.log" 2>/dev/null)" '2 2 1'
    # a short network name is searched as a whole word only
    src short.txt 'Home'; src w1.md 'the Home network'; src w2.md 'Homepage and homework'
    eqv secret.short.word "$(secret_scan "$t/short.txt" "$t/w1.md" 2>/dev/null)" '1 1 0'
    eqv secret.short.part "$(secret_scan "$t/short.txt" "$t/w2.md" 2>/dev/null)" '1 0 0'
    eqv secret.names "$(secret_scan "$t/secrets.txt" "$t/rep3.log" 2>&1 >/dev/null | grep -c 'SECRET-IN .*rep3.log')" 1
    eqv secret.novalue "$(secret_scan "$t/secrets.txt" "$t/rep3.log" 2>&1 | grep -c '7k3m')" 0
    # SEC.1: the value in a binary image; never inside the repository; never printed
    # an NVS page: namespace "wifi" (index 1) with appw, ssid, pass; an erased old appw; a string of another namespace
    python3 -I -c '
import struct, sys
pg = bytearray(b"\xff" * 4096); struct.pack_into("<II", pg, 0, 0xFFFFFFFE, 7); state = [3] * 126; i = [0]
def ent(ns, typ, key, data, body=b"", st=2):
    span = 1 + (len(body) + 31) // 32; e = bytearray(32); e[0] = ns; e[1] = typ; e[2] = span; e[3] = 0xFF
    e[8:8 + len(key)] = key; e[24:24 + len(data)] = data; o = 64 + i[0] * 32; pg[o:o + 32] = e
    pg[o + 32:o + 32 + len(body)] = body
    for k in range(span): state[i[0] + k] = st
    i[0] += span
def s(ns, key, val, st=2): ent(ns, 0x21, key, struct.pack("<HHI", len(val) + 1, 0xFFFF, 0), val + b"\0", st)
ent(0, 0x01, b"wifi", bytes([1])); ent(0, 0x01, b"siggen", bytes([2]))
s(1, b"appw", b"old0-old0-old0", st=0); s(1, b"appw", b"Typed Pass \"9\""); s(1, b"ssid", b"Home"); s(1, b"pass", b"router-password-1")
s(2, b"pattern_key", b"four_minus_one")
for k, v in enumerate(state): pg[32 + k // 4] = (pg[32 + k // 4] & ~(3 << ((k % 4) * 2))) | (v << ((k % 4) * 2))
open(sys.argv[1], "wb").write(bytes(pg) + b"\xff" * 4096)' "$t/nvs.bin"
    o=$(bash "$0" SEC.1 "$t/nvs.bin" "$t/sec.out")
    eqv sec.values "$(printf '%s\n' "$o" | sed -n 's/^values=//p')" 3
    eqv sec.kinds "$(printf '%s\n' "$o" | sed -n 's/^kinds=//p')" 'appw,pass,ssid'
    eqv sec.written "$(sort "$t/sec.out" 2>/dev/null | tr '\n' '|')" 'Home|Typed Pass "9"|router-password-1|'
    eqv sec.erased "$(grep -c 'old0' "$t/sec.out" 2>/dev/null)" 0
    eqv sec.other.ns "$(grep -c 'four_minus_one' "$t/sec.out" 2>/dev/null)" 0
    eqv sec.mode "$(stat -c %a "$t/sec.out" 2>/dev/null)" 600
    printf 'xx\001\002appw\000\0007k3m-0qzt-9d2f\000\377\377sim0-sim0-sim0\000' > "$t/raw.bin"; head -c 8192 /dev/zero | tr '\0' '\377' >> "$t/raw.bin"
    eqv sec.shape.kind "$(bash "$0" SEC.1 "$t/raw.bin" "$t/sec2.out" | sed -n 's/^kinds=//p')" 'appw~shape'
    eqv sec.silent "$(printf '%s\n' "$o" | grep -cE 'Home|Typed|router')" 0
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
    # the reader finds the function in the baseline file (three call types there); the working tree is judged by row W.10
    git show "$BASE:$BUS_CPP" > "$t/base_bus.cpp" 2>/dev/null
    eqv calltype.base "$(fn_body "$t/base_bus.cpp" 'bool isCallType(' | grep -oE 'CmdType::[A-Za-z]+' | wc -l)" 3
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
    ctl gate.g1.netfsm  "$OK_G1" 'core/app_core/NetFsm.cpp'
    ctl gate.g1.fsmtest "$OK_G1" 'test/test_app_net_fsm.cpp'
    ctl gate.g1b.exec   "$OK_G1B" 'core/app_core/Executor.cpp'
    neg gate.g1b.cmd    "$OK_G1B" 'core/app_core/Command.h'
    ctl gate.fw1.ini    "$OK_FW1" 'platformio.ini'
    ctl gate.fw1.lfs    "$OK_FW1" 'lib/link_fw/pack_file_lfs.cpp'
    neg gate.fw1.parts  "$OK_FW1" 'partitions_signalgen.csv'
    neg gate.fw1.core   "$OK_FW1" 'core/rec_store/PackStore.cpp'
    ctl gate.fw2.sess   "$OK_FW2" 'lib/wifi_link/link_sessions.cpp'
    ctl gate.fw2.bus    "$OK_FW2" 'src/app_bus.cpp'
    neg gate.fw2.ini    "$OK_FW2" 'platformio.ini'
    ctl gate.fw3.player "$OK_FW3" 'lib/link_fw/player_table.cpp'
    neg gate.fw3.engine "$OK_FW3" 'lib/ckp_gen/TableCkpGenerator.h'
    ctl gate.l5.board   "$OK_L5" 'studio/tests/board_store.spec.mjs'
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
    printf '%s\n' '{"section":"c","name":"1","board":true,"steps":[]}' '{"section":"c","name":"2","board":true,"transports":["ws"],"steps":[]}' '{"section":"c","name":"3","board":"yes","steps":[]}' > "$t/fx/c.ndjson"
    eqv rows.count "$(python3 -I -c "$PY_ROWS" "$t/fx" | tr '\n' ' ')" 'rows=6 rows_ws=5 rows_tcp=4 bad_lines=2 rows_board_ws=2 rows_board_tcp=1 sim_rows_ws=3 sim_rows_tcp=3 '
    eqv rows.empty "$(python3 -I -c "$PY_ROWS" "$t/none" | head -n 1)" 'rows=0'
    # ---- rev 3: the station name in a log; the build file; captures of the board on the LAN
    src st1.cpp '  Serial.printf("[wifi_link] join: t=%lu ssid=%s\n", now, cfg.sta_ssid);'
    eqv pwlog.sta.name "$(pw_logs "$t/st1.cpp" | wc -l)" 1
    src st2.cpp '  Serial.printf("[wifi_link] link: t=%lu mode=%s ap=%s reason=%s ip=%s sta=%s\n", now, m, ap, why, ip, saved ? "<set>" : "none");'
    eqv pwlog.sta.set "$(pw_logs "$t/st2.cpp" | wc -l)" 0
    eqv ini.none "$(printf '' | ini_diff | tr '\n' ' ')" 'ini_added=0 ini_removed=0 ini_filter_lines=0 ini_other_lines=0 '
    eqv ini.filter "$(printf '%s\n' '--- a/platformio.ini' '+++ b/platformio.ini' '@@ -41 +41 @@' '-build_src_filter = +<*> +<../core/app_core/>' '+build_src_filter = +<*> +<../core/app_core/> +<../core/rec_store/>' | ini_diff | tr '\n' ' ')" 'ini_added=1 ini_removed=1 ini_filter_lines=2 ini_other_lines=0 '
    eqv ini.other "$(printf '%s\n' '+build_src_filter = +<*>' '-build_src_filter = x' '+board_build.partitions = other.csv' | ini_diff | tail -n 1)" 'ini_other_lines=1'
    ctl ip.192          "$RE_PRIVATE_IP" '192.168.1.57'
    ctl ip.10           "$RE_PRIVATE_IP" '10.0.0.12'
    ctl ip.172          "$RE_PRIVATE_IP" '172.20.3.4'
    neg ip.public       "$RE_PRIVATE_IP" '8.8.8.8'
    neg ip.172.out      "$RE_PRIVATE_IP" '172.32.0.1'
    ctl release.store   "$RE_BUSY_RELEASE" '    if (acts & app::kActReleaseBusy) s_net_busy.store(false);'
    ctl release.assign  "$RE_BUSY_RELEASE" '  s_net_busy = false;'
    neg release.read    "$RE_BUSY_RELEASE" '  if (s_net_busy.load() == false) return;'
    ctl plainset.store  "$RE_BUSY_PLAINSET" '  s_net_busy.store(true);'
    neg plainset.xchg   "$RE_BUSY_PLAINSET" '  if (s_net_busy.exchange(true)) return false;'
    ctl reconnect.wifi  "$RE_RECONNECT" '  WiFi.reconnect();'
    ctl reconnect.idf   "$RE_RECONNECT" '  esp_wifi_connect();'
    neg reconnect.begin "$RE_RECONNECT" '  WiFi.begin(ssid, pass);'
    neg reconnect.auto  "$RE_RECONNECT" '  WiFi.setAutoReconnect(false);'
    src evq.cpp 'void onWifiEvent(arduino_event_id_t event, arduino_event_info_t info) {' '  Rec r{event, info.wifi_sta_disconnected.reason, s_tag, millis()};' '  if (xQueueSend(s_evq, &r, 0) != pdTRUE) s_evq_dropped++;' '}'
    eqv evq.handler "$(fn_body "$t/evq.cpp" 'void onWifiEvent(' | grep -cE '\bxQueueSend(ToBack)?[[:space:]]*\(')" 1
    eqv evq.base.flags "$([ "$(git show "$BASE:$WLINK" | grep -cE '\bs_evt(GotIp|StaDiscon)\b')" -gt 0 ] && echo present)" present
    ctl timing.own.r4   "$RE_OWN_TIMING" 'constexpr uint32_t kApIdleOffMs = 10000;'
    ctl xchg.atomic     "$RE_BUSY_XCHG" '  if (s_net_busy.exchange(true)) return false;'
    neg xchg.load       "$RE_BUSY_XCHG" '  if (s_net_busy.load()) return false; s_net_busy.store(true);'
    ctl timing.own      "$RE_OWN_TIMING" 'constexpr uint32_t kStaJoinMs     = 15000;  // STA join timeout'
    neg timing.core     "$RE_OWN_TIMING" '  if (now - t0 > app::kStaJoinMs) fail();'
    src cap.log '[boot] === ESP32-S3 Signal Generator ===' '[LittleFS] mounted: total=1048576 used=40960' \
      '[wifi_link] link: t=900 mode=Connecting ap=off reason=None ip=- sta=<set>' '[wifi_link] join: t=905 id=1 origin=boot' \
      '[wifi_link] link: t=4200 mode=Sta ap=off reason=None ip=192.168.1.57 sta=<set>' \
      '[wifi_link] mem: t=4300 mode=Sta ev=mode free_int=91000 low_int=88000 big_int=60000 stack_free=5200 mgr_stack_free=6100 psram_free=7900000' \
      '[wifi_link] mem: t=14300 mode=Sta ev=tick free_int=90500 low_int=88000 big_int=60000 stack_free=5200 mgr_stack_free=6000 psram_free=7900000' \
      '[wifi_link] link: t=90000 mode=Disconnected ap=off reason=None ip=- sta=<set>' '[wifi_link] join: t=90010 id=2 origin=rejoin' \
      '[wifi_link] link: t=110100 mode=Fallback ap=on reason=LinkLost ip=192.168.4.1 sta=<set>' \
      '[wifi_link] SoftAP up : ssid="SignalGen-XXXX" pass=<set> ip=192.168.4.1 tcp=3333' \
      '[wifi_link] mem: t=110200 mode=Fallback ev=mode free_int=70000 low_int=61000 big_int=40000 stack_free=4800 mgr_stack_free=6000 psram_free=7900000' \
      '[wifi_link] mem: t=120200 mode=Fallback ev=tick free_int=66000 low_int=58500 big_int=40000 stack_free=4800 mgr_stack_free=6000 psram_free=7900000' \
      '[wifi_link] retry: t=140100 scan=ok ms=1480 found=0' '[wifi_link] retry: t=170100 scan=ok ms=1310 found=1' '[wifi_link] retry: t=170150 scan=fail ms=0 found=0' \
      '[wifi_link] join: t=170200 id=3 origin=retry' '[wifi_link] creds: t=171000 committed id=9' '[wifi_link] evq: t=171500 dropped=0' \
      '[wifi_link] link: t=173000 mode=Sta ap=on reason=None ip=192.168.1.57 sta=<set>' \
      '[wifi_link] mem: t=173100 mode=Sta ev=mode free_int=80000 low_int=58500 big_int=50000 stack_free=4700 mgr_stack_free=5900 psram_free=7900000' \
      '[boot] === ESP32-S3 Signal Generator ===' \
      '[wifi_link] mem: t=1200 mode=Ap ev=mode free_int=99000 low_int=97000 big_int=70000 stack_free=6000 mgr_stack_free=6400 psram_free=7900000'
    n=$(bench_n "$t/cap.log" | tr '\n' ' ')
    eqv benchn.modes "$(key_of "$n" modes)" 'Connecting,Sta,Disconnected,Fallback,Sta'
    eqv benchn.first "$(key_of "$n" first_sta_ms)" 4200
    eqv benchn.retry "$(key_of "$n" retry_lines)/$(key_of "$n" retry_found)/$(key_of "$n" retry_scan_ok)/$(key_of "$n" retry_scan_fail)/$(key_of "$n" retry_ms_min)" '3/1/2/1/1310'
    eqv benchn.joins "$(key_of "$n" join_starts):$(key_of "$n" join_boot)$(key_of "$n" join_rejoin)$(key_of "$n" join_retry)$(key_of "$n" join_lcd)$(key_of "$n" join_provision)$(key_of "$n" join_return)" '3:111000'
    eqv benchn.commits "$(key_of "$n" creds_commits)/$(key_of "$n" evq_dropped)" '1/0'
    eqv benchn.free "$(key_of "$n" free_int_min_sta)/$(key_of "$n" free_int_min_fallback)/$(key_of "$n" free_int_min_ap)" '80000/66000/99000'
    # the boot-wide low-water mark: lowest over both boots, filed under the mode whose line first showed it
    eqv benchn.low "$(key_of "$n" low_int_min)/$(key_of "$n" low_int_min_mode)" '58500/Fallback'
    eqv benchn.lines "$(key_of "$n" mem_lines)/$(key_of "$n" mem_lines_sta)/$(key_of "$n" mem_lines_fallback)/$(key_of "$n" mem_lines_ap)" '6/3/2/1'
    # the gap is measured inside a boot only: 14300 -> 110200; the reboot (t back to 1200) does not count
    eqv benchn.gap "$(key_of "$n" mem_max_gap_ms)" 95900
    eqv benchn.stack "$(key_of "$n" stack_free_min)/$(key_of "$n" mgr_stack_free_min)" '4700/5900'
    eqv benchn.names "$(key_of "$n" sta_name_prints)" 0
    printf '%s\n' '[wifi_link] join: t=10 id=4 origin=lcd ssid="HomeNet"' '[wifi_link] evq: t=20 dropped=3' >> "$t/cap.log"
    eqv benchn.names.leak "$(bench_n "$t/cap.log" | sed -n 's/^sta_name_prints=//p')" 1
    eqv benchn.evq "$(bench_n "$t/cap.log" | sed -n 's/^evq_dropped=//p')" 3
    src nomem.log '[wifi_link] link: t=900 mode=Ap ap=on reason=NoCredentials ip=192.168.4.1 sta=none'
    eqv benchn.nomem "$(bench_n "$t/nomem.log" | grep -E '^(mem_lines|low_int_min|mem_max_gap_ms)=' | tr '\n' ' ')" 'mem_lines=0 mem_max_gap_ms=NONE low_int_min=NONE '
    eqv fs.fits "$(bash "$0" FS.1 "$t/cap.log" | tr '\n' ' ')" 'fs_total=1048576 fs_used=40960 fs_free=1007616 store_fits=1 '
    src full.log '[LittleFS] mounted: total=1048576 used=600000'
    eqv fs.full "$(bash "$0" FS.1 "$t/full.log" | tail -n 1)" 'store_fits=0'
    eqv netip.last "$(bash "$0" NET.ip "$t/cap.log" | tr '\n' ' ')" 'board_ip=192.168.1.57 private=1 '
    eqv netip.none "$(bash "$0" NET.ip "$t/full.log" | tr '\n' ' ')" 'board_ip=NONE private=0 '
    src fw.log '[store] probe: append=1 sync=1 truncate=1 rename=1' '[store] ok records=12 bytes=2048 max=262144 idx=1000 open_ms=41'
    eqv fw3.ok "$(bash "$0" FW.3 "$t/fw.log" | tr '\n' ' ')" 'probe_ok=1 probe_bad=0 store_ok=1 store_off=0 store_records=12 store_bytes=2048 store_max=262144 store_idx=1000 store_open_ms=41 '
    src fwbad.log '[store] probe: append=1 sync=1 truncate=0 rename=1' '[store] off: probe'
    eqv fw3.off "$(bash "$0" FW.3 "$t/fwbad.log" | head -n 4 | tr '\n' ' ')" 'probe_ok=0 probe_bad=1 store_ok=0 store_off=1 '
    src buslink.cpp 'bool app_bus::callFromLink(const app::Command& c, app::CallResult* out) {' '  xSemaphoreTake(s_link_call_done, portMAX_DELAY);' '  return true;' '}'
    eqv fw1.own.sem "$(fn_body "$t/buslink.cpp" 'bool app_bus::callFromLink(' | grep -cE '\bs_call_done\b')" 0
    src busbad.cpp 'bool app_bus::callFromLink(const app::Command& c, app::CallResult* out) {' '  xSemaphoreTake(s_call_done, portMAX_DELAY);' '  return true;' '}'
    eqv fw1.shared.sem "$(fn_body "$t/busbad.cpp" 'bool app_bus::callFromLink(' | grep -cE '\bs_call_done\b')" 1
    # ---- G-M1: the summary reader, with the real loop B result of the merge
    printf '%s\n' 'status=PASS' 'exit=0' 'keys=scope=editor+link link=PASS webserial=hardware-deferred wasm=rebuilt fixtures=648/648 tests=86/86 min=86 sim_device=built proto_ws=195/195 proto_tcp=196/196 link_tests=51/51 min_link=51 verbs=9/9 shots=10' 'msg=' > "$t/summary.txt"
    eqv kv.status "$(kv "$t/summary.txt" status)" PASS
    k=$(kv "$t/summary.txt" keys)
    eqv kv.keys.whole "$(printf '%s\n' "$k" | wc -w)" 14
    eqv kv.scope "$(key_of "$k" scope)/$(key_of "$k" link)/$(key_of "$k" webserial)" 'editor+link/PASS/hardware-deferred'
    eqv kv.tests "$(key_of "$k" tests) $(key_of "$k" link_tests) $(key_of "$k" verbs) $(key_of "$k" shots)" '86/86 51/51 9/9 10'
    eqv kv.proto "$(key_of "$k" proto_ws) $(key_of "$k" proto_tcp)" '195/195 196/196'
    eqv kv.empty.msg "$(kv "$t/summary.txt" msg)" ''
    eqv kv.absent "$(kv "$t/summary.txt" nokey)" ''
    eqv kv.prefix "$(printf '%s\n' 'keysx=1' 'keys=a=b' > "$t/kv2.txt"; kv "$t/kv2.txt" keys)" 'a=b'
    printf '%s\n' 'some build noise' 'LOOP B studio PASS exit=0 scope=editor+link link=PASS webserial=hardware-deferred wasm=rebuilt fixtures=648/648 tests=86/86 min=86 sim_device=built proto_ws=195/195 proto_tcp=196/196 link_tests=51/51 min_link=51 verbs=9/9 shots=10 artifact=.pipeline/studio msg=' 'PIPELINE PASS pass=1 fail=0 not-run=0' > "$t/pipe.txt"
    eqv b4.pass "$(pipeline_keys < "$t/pipe.txt" | tr '\n' ' ')" 'loop_b_lines=1 loop_b_status=PASS loop_b_exit=0 scope=editor+link link=PASS webserial=hardware-deferred pipeline=PASS '
    printf '%s\n' 'LOOP B studio PARTIAL exit=0 scope=editor link=NOT-RUN wasm=committed tests=86/86 artifact=x msg=editor scope only' 'PIPELINE PARTIAL pass=0 fail=0 not-run=0' > "$t/pipe2.txt"
    eqv b4.partial "$(pipeline_keys < "$t/pipe2.txt" | grep -E '^(loop_b_status|link|pipeline)=' | tr '\n' ' ')" 'loop_b_status=PARTIAL link=NOT-RUN pipeline=PARTIAL '
    eqv b4.none "$(printf '%s\n' 'LOOP C logic PASS exit=0' | pipeline_keys | head -n 2 | tr '\n' ' ')" 'loop_b_lines=0 loop_b_status=NONE '
    printf '%s\n' '{"expect":[{"t":"ack","code":"BUSY"}]}' > "$t/code1.txt"; printf '%s\n' 'expects STORE_BUSY_X and BUSYNESS' > "$t/code2.txt"
    eqv code.hit "$(code_hits BUSY "$t/code1.txt" "$t/code2.txt")" 1
    eqv code.none "$(code_hits QUEUE_FULL "$t/code1.txt")" 0
    # ---- helpers
    eqv keyof.hit "$(key_of 'wasm=committed tests=86/86 link=PASS' link)" PASS
    eqv keyof.miss "$(key_of 'wasm=committed tests=86/86' link)" ''
    eqv keyof.fixture "$(key_of 'protocol fixtures: transport=ws ok=104 total=104 failures=0' failures)" 0
    # ---- build figures: deltas, share of the partition, room under the c20-FW ceilings (plan 21.9 R-1)
    src size.txt 'ram_used=77704' 'flash_used=1640000' 'image_bytes=1671760' 'warnings=0'
    z=$(size_keys "$t/size.txt" | tr '\n' ' ')
    eqv size.deltas "$(key_of "$z" image_delta)/$(key_of "$z" ram_delta)" '35808/3096'
    eqv size.room "$(key_of "$z" fw_room_image)/$(key_of "$z" fw_room_ram)" '62496/2296'
    eqv size.pct "$(key_of "$z" image_pct_x10)" 542
    src sizeover.txt 'ram_used=80100' 'image_bytes=1740000'
    eqv size.over "$(size_keys "$t/sizeover.txt" | grep -E '^fw_room_' | tr '\n' ' ')" 'fw_room_ram=-100 fw_room_image=-5744 '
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
    src inv.log '[boot] === ESP32-S3 Signal Generator ===' '[wifi_link] appw: invalid, SoftAP off' '[wifi_link] SoftAP not started: stored password invalid'
    eqv bench.invalid "$(bench_w "$t/inv.log" | sed -n 's/^appw_invalid=//p')" 2
    eqv bench.invalid.none "$(key_of "$g" appw_invalid)" 0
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
      # NET.1 against a fake protocol-1 board: greeting link, then tel and catalog after hello; the network name is never printed
      node -e '
        const net = require("net"); const s = net.createServer((c) => { c.write("{\"t\":\"link\",\"mode\":\"STA\",\"ssid\":\"HomeNet\",\"ip\":\"192.168.1.57\"}\n");
          c.on("data", (d) => { if (String(d).includes("hello")) c.write("{\"t\":\"link\",\"mode\":\"STA\",\"ssid\":\"HomeNet\"}\n{\"t\":\"tel\",\"rpm\":1000}\n{\"t\":\"catBegin\",\"n\":0}\n{\"t\":\"catEnd\"}\n"); }); c.on("error", () => {}); });
        s.listen(0, "127.0.0.1", () => console.log(s.address().port)); setTimeout(() => process.exit(0), 20000);' > "$t/port2" 2>/dev/null & spid=$!
      i=0; while [ $i -lt 50 ] && [ ! -s "$t/port2" ]; do sleep 0.1; i=$((i+1)); done
      o=$(net1 127.0.0.1 "$(head -n 1 "$t/port2" 2>/dev/null)")
      eqv net1.ok "$(printf '%s\n' "$o" | tr '\n' ' ')" 'tcp=ok greeting_link=1 hello_tel=1 cat_begin=1 link_mode=STA '
      eqv net1.noname "$(printf '%s\n' "$o" | grep -c 'HomeNet')" 0
      kill "$spid" 2>/dev/null; wait "$spid" 2>/dev/null
      eqv net1.down "$(net1 127.0.0.1 "$(head -n 1 "$t/port2" 2>/dev/null)" | head -n 1)" 'tcp=FAIL'
    else echo "FAIL probe.node-missing"; fail=$((fail+1)); fi
    rm -rf "$t"
    echo "selftest: pass=$pass fail=$fail"
    [ "$fail" -eq 0 ] ;;

  *) echo "unknown id: $id (try: acceptance.sh list)" >&2; exit 2 ;;
esac
