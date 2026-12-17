#!/usr/bin/env bash
# Cycle 17 acceptance checks (plan 17 section 8). The commands live here so that nothing is copied
# out of a markdown table.
#
#   acceptance.sh <ID> [REF]    run one check; prints its output lines, then "count=<n>" or key=value lines
#   acceptance.sh selftest      positive control: every pattern must match its seeded line
#   acceptance.sh list          print the IDs
#
# A check never decides PASS/FAIL itself: the expected output is stated in the plan (section 8).
# BASE is the cycle baseline (the cycle-16 commit). REF is an earlier barrier of this cycle where one
# is needed (tags c17-B<n>, c17-S1, c17-R<n>).
# Loop results are read from the artifact directory of tools/run_pipeline.sh (PIPELINE_OUT, default
# .pipeline): run the loop first. A row that needs an artifact that is absent prints NO-ARTIFACT.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
BASE=fc6ca9f
REF=${2:-$BASE}
ISRBASE=_1.Plans/.cycle15-reports
ELF=.pio/build/esp32-s3-n4r8/firmware.elf
OUT=${PIPELINE_OUT:-.pipeline}
export PATH="$HOME/.platformio/packages/toolchain-xtensa-esp-elf/bin:$PATH"

UI=lib/ui_lvgl
UM=lib/ui_model
HOME_CPP=$UI/screens_base/screen_home.cpp
SWEEP_CPP=$UI/screens_base/screen_sweep.cpp
WAVE_CPP=$UI/screens_base/screen_wave.cpp
WIDGETS=$UI/ui_widgets.cpp
KEYPAD=$UI/ui_keypad.cpp
LVGL=.pio/libdeps/esp32-s3-n4r8/lvgl
LVGLBASE=_1.Plans/.cycle17-reports/lvgl-tree.sha256
C17_TESTS="test_app_stored test_exec_stored test_ui_metrics test_ui_numentry test_ui_picker test_ui_stepper test_ui_wave_measure test_ui_wave_raster"
SIM=sim/lvgl
HOSTB=boards/host_sim
SRC=(--include='*.h' --include='*.cpp')

# ---- patterns -------------------------------------------------------------------------------
# carried from cycle 16 (the UI rules must still hold)
RE_FRAMEWORK='#include *[<"](Arduino|Wire|freertos|esp_|driver/|Arduino_GFX|PINS_|TAMC_)|\b(Serial|millis|micros|delay|yield|heap_caps_[a-z_]+|port[A-Z][A-Za-z_]*|portMUX_[A-Z_]+|task(ENTER|EXIT|YIELD)[A-Z_]*|x(Task|Queue|Semaphore|Timer|EventGroup|PortGetCoreID)[A-Za-z]*|v(Task|Queue|Semaphore)[A-Za-z]*|ux[A-Z][A-Za-z]*|pd(MS_TO_TICKS|TRUE|FALSE|PASS)|(Tick|Base|UBase)Type_t|(Task|Queue|Semaphore)Handle_t|[ID]RAM_ATTR|esp_[a-z0-9_]+|ESP_[A-Z0-9_]+|gpio_[a-z_]+|GPIO_NUM_[0-9]+|pinMode|digitalWrite|digitalRead|constrain|String)\b'
RE_PPCOND='^[[:space:]]*#[[:space:]]*(if|ifdef|ifndef|elif|else|endif)\b'
RE_SIZELIT='\b(480|272|1280|800)\b'
RE_MGR='switch *\(c\.type\)|case app::CmdType::|PatternLibrary::[A-Za-z]+\(|NvsStore::(set|save|tick)[A-Za-z]*\(|dslCompile|dslFree|PatternStorage::|sweepSet|sweepCurrentRpm|captureStart|captureFetchPattern|\.(applyR|setRpmR|startR|stopR|apply|setRpm|start|stop|setInverted|getInverted|healthPoll|debugFreezeTimer|getEdgeCounter|getCycleDurationUs|getCycleStartUs)\('
RE_MGR_OK='NvsStore::setPorts\('
RE_CTRL='\b(if|for|while|switch|do)\b'
RE_GPIOLIT='\b(pinMode|digitalWrite|digitalRead|analogRead|analogWrite|ledc[A-Za-z]+|attachInterrupt|detachInterrupt|gpio_(set_level|get_level|set_direction|reset_pin|config|set_pull_mode|isr_handler_add))\( *[0-9]+\b|\bGPIO_NUM_[0-9]+\b'
RE_UIHDR_OK='^(lvgl\.h|string\.h|stdio\.h|stdlib\.h|stdint\.h|stddef\.h|limits\.h|ctype\.h|app_core/[A-Za-z]+\.h|AppBus\.h|board\.h|PatternLibrary\.h|ui_lvgl\.h|ui_internal\.h|Registry\.h|screens_base/screens_base\.h|screens_base\.h|Metrics\.h|NumEntry\.h|PickerModel\.h|Stepper\.h|WaveMeasure\.h|WaveRaster\.h)$'
# cycle 17
RE_UISTORAGE='PatternStorage|LittleFS|listPatterns|NvsStore|dslCompile'
RE_MODEL_LVGL='#include *[<"](lvgl|lv_|Arduino|freertos|esp_|AppBus|board|ui_internal|ui_lvgl)|\blv_[a-z0-9_]+\(|\bLV_[A-Z0-9_]+\b|\blv_[a-z0-9_]+_t\b'
RE_PICKER_OLD='\bfuzzy_score(_one)?\b|\bcategory_for_pattern\b|\bci_substr\b|\bis_word_boundary\b|\bname_matches_filter\b|s_pattern_dd_to_builtin|\bstruct Cand\b|UI_PATTERN_DD_CAP'
RE_NUMMODEL='\bui::num(Begin|Digit|Point|Sign|Backspace|Clear|Text|State|Commit)\b'
RE_KP_OLD='\bstrtol\b|s_kp\.buf|s_kp\.len|"Back", *"OK"|open_numeric_keypad|kKeypadMap|lbl_keypad_value'
# A pixel size written as a number in the keypad file (sizes come from Metrics, the display and grid fractions).
RE_PXLIT='lv_obj_set_(size|width|height|pos|x|y|content_width|content_height)\([^;]*[ (,]-?[1-9][0-9]*[,)]|lv_obj_set_style_(pad|margin|min_|max_|width|height|radius)[a-z_]*\([^,]+, *[1-9]|lv_obj_align(_to)?\([^;]*, *-?[1-9][0-9]*\)'
RE_STEPEVT='LV_EVENT_(SHORT_CLICKED|LONG_PRESSED|LONG_PRESSED_REPEAT)\b'
RE_ALIGNLIT='lv_obj_align(_to)?\([^;]*, *-?[1-9][0-9]*\)'
RE_SHADOW='shadow_width\([^,]+, *[1-9]'
RE_SPINBOX='lv_spinbox_[a-z_]+\('
RE_SIMNET='FetchContent|ExternalProject|git +clone|\bcurl\b|\bwget\b|https?://'
RE_SIMSDL='\bSDL[0-9_]|sdl2|LV_USE_SDL'
RE_SIMCONF_OK='^(LV_CONF_SIM_H|LV_USE_OS|LV_BUILD_EXAMPLES|LV_ASSERT_HANDLER(_INCLUDE)?|LV_USE_ASSERT_(NULL|MALLOC|STYLE|MEM_INTEGRITY|OBJ)|LV_USE_LOG|LV_LOG_LEVEL|LV_LOG_PRINTF|LV_USE_OBJ_ID|LV_USE_OBJ_ID_BUILTIN|LV_OBJ_ID_AUTO_ASSIGN)$'
RE_HOSTLEAK='host_sim|hostsim|fakebus|fake_bus|sim/lvgl|sim_lvgl|lv_conf_sim|sim_modules'
RE_STOREDSYNC='app_exec::storedSync\('
RE_U5ROW='add\("U5 '

# Lines that match outside // comments.
code_hits() {
  local re=$1; shift
  grep -rnHE "$re" "$@" "${SRC[@]}" 2>/dev/null |
    RE="$re" perl -ne '($f,$l,$t)=split(/:/,$_,3); $t=~s{//.*$}{}; print if $t=~/$ENV{RE}/'
}
all_hits() { local re=$1; shift; grep -rnHE "$re" "$@" "${SRC[@]}" 2>/dev/null; }
mgr_hits() { RE="$RE_MGR" OK="$RE_MGR_OK" perl -ne '$t=$_; $t=~s{//.*$}{}; $t=~s/$ENV{OK}//g; print if $t=~/$ENV{RE}/'; }
# Prints its input, then "count=<lines>". (The cycle-16 form used tee /dev/stderr and could lose
# output when stdout was a regular file; this one has a single output stream.)
count() { awk '{print} END{print "count=" NR}'; }
ui_files() { find $UI -type f \( -name '*.h' -o -name '*.cpp' \) ! -name 'serial_cli.*' 2>/dev/null | sort; }
present() { for f in "$@"; do [ -e "$f" ] && echo "present $f" || echo "ABSENT $f"; done; }
absent_count() { present "$@" | grep -c ABSENT | sed 's/^/count=/'; }
# Code lines, comment-free, indentation and trailing blanks removed, empty and brace-only lines dropped.
norm() {
  sed -E 's://.*$::; s/^[[:space:]]+//; s/[[:space:]]+$//; s/,$//' | grep -v '^$' | grep -vE '^[][{}();,]*$'
}
# Lines of the BASE version of a contract header that are no longer present (additive change: 0).
dropped_from_base() {  # file
  local a b; a=$(mktemp); b=$(mktemp)
  git show "$BASE:$1" 2>/dev/null | norm | sort > "$a"
  norm < "$1" 2>/dev/null | sort > "$b"
  comm -23 "$a" "$b"; rm -f "$a" "$b"
}
enum_names() {  # stdin: Command.h -> the CmdType enumerators in order
  sed -n '/^enum class CmdType/,/^};/p' | sed -E 's://.*$::' | grep -oE '^[[:space:]]+[A-Z][A-Za-z]+' | tr -d ' '
}
# The picker text of the cycle-16 HOME screen: category rule, scorer, options builder.
picker_range() {
  sed -n '/^static const char\* category_for_pattern(const PatternRef\* p) {$/,/^static void on_pattern_filter_changed(lv_event_t\* e) {$/p' | sed '$d'
}
isr_code() {
  sed -n '/^bool IRAM_ATTR TableCkpGenerator::onAlarm/,/^}/p' |
  sed -E 's://.*$::; s/[[:space:]]+$//' | grep -v '^$'
}
isr_listing() {
  local sym
  sym=$(xtensa-esp-elf-nm "$1" | awk '/onAlarm/{print $3}')
  xtensa-esp-elf-objdump -d --no-show-raw-insn --disassemble="$sym" "$1" | sed -n '/>:$/,$p' |
  sed -E 's/^ *[0-9a-f]+:[[:space:]]*//; s/<[^>]*>//g; s/\b(0x)?4[0-9a-f]{7}\b/ADDR/g'
}
# Non-comment, non-empty lines of a list file (audit_baseline.txt, expected_fail.txt).
list_lines() { grep -vE '^[[:space:]]*(#|$)' "$1" 2>/dev/null; }
run_log() { echo "$OUT/logic/$1.run.log"; }
# fresh <log> <file>...: a log older than a file it depends on is not evidence.
fresh() {
  local log=$1 f; shift
  for f in "$@"; do
    if [ -e "$f" ] && [ "$f" -nt "$log" ]; then echo "fresh=no ($f is newer than the log)"; return; fi
  done
  echo "fresh=yes"
}
# Content hash of the vendored LVGL tree (file names and bytes).
lvgl_hash() { ( cd "$LVGL" 2>/dev/null && find . -type f -print0 | sort -z | xargs -0 sha256sum | sha256sum | cut -d' ' -f1 ); }
# stdin: text. Removes the size forms that are not pixel literals.
no_fractions() { sed -E 's/lv_pct\([0-9]+\)//g; s/LV_GRID_FR\([0-9]+\)//g'; }

# ---- Loop A rows (plan 17 section 20, rev 3) -------------------------------------------------
# Baseline lines of a rule other than target_min/gap that the architect approved: one exact line
# each (section 20, X2). Every other such line counts in not_waivable.
A5_APPROVED='offscreen home|dropdown-list|-|475x182'
RE_A5LINE='^(target_min|gap|offscreen|covered|overlap|text_clipped) [a-z_]+\|[^|]+\|.*\|[0-9]+x[0-9]+$'
A6_SIZES='480x272 1280x800'   # the sizes run_sim.sh runs; the gating size first
kv() { sed -n "s/^$2=//p" "$1" 2>/dev/null | head -1; }   # kv <file> <key>
key() { sed -n "s/^$1=//p" | head -1; }                    # stdin: key=value lines
# Files that define main(): the simulator driver is identified by this, not by a file name.
sim_main_defs() { grep -rlE '^[[:space:]]*int[[:space:]]+main[[:space:]]*\(' "$@" --include='*.cpp' 2>/dev/null | wc -l; }
# Names in the scenario table(s): entries of the form {"name", function}.
sim_scenarios() { grep -rhoE '\{ *"[a-z0-9_]+" *, *[A-Za-z_][A-Za-z0-9_]* *\}' "$1/scenarios" --include='*.cpp' 2>/dev/null | sed -E 's/^\{ *"([a-z0-9_]+)".*/\1/'; }
# UI modules a composition root registers (calls outside // comments).
ui_modules_of() { sed -E 's://.*$::' "$1" 2>/dev/null | grep -oE '\bui_[a-z0-9_]+_register\(\)' | LC_ALL=C sort -u; }
module_set_diff() { diff <(ui_modules_of "$1") <(ui_modules_of "$2") | grep -c '^[<>]'; }
# Warning rules of the simulator build. Approved exception (section 20, X5): the two -Wno-error
# flags on screen_home.cpp only, until G6. -w is allowed on the vendored LVGL library only.
sim_flags() {  # <CMakeLists.txt>
  perl -0777 -ne '
    s/^[ \t]*#.*$//mg;
    my $werror = () = /target_compile_options\(\s*sim_lvgl\b[^)]*?-Werror(?![=\w-])/g;
    my @ex = /(-Wno-[A-Za-z0-9=_+-]+)/g;
    my $un = grep { !/^-Wno-error=unused-(function|variable)$/ } @ex;
    while (/\b(\w+)\(([^)]*)\)/g) {
      my ($cmd, $args) = ($1, $2);
      my $off = $args =~ /(^|[\s";])-w(?=[\s";]|$)/;
      next unless $off || $args =~ /-Wno-|COMPILE_(OPTIONS|FLAGS)/;
      if ($cmd eq "set_source_files_properties") {
        my ($files) = $args =~ /^(.*?)\bPROPERTIES\b/s;
        my @f = defined $files ? ($files =~ /(\S+)/g) : ();
        $un++ unless @f == 1 && $f[0] =~ m{/lib/ui_lvgl/screens_base/screen_home\.cpp"?$} && !$off;
      } elsif ($cmd eq "target_compile_options" && $args =~ /^\s*lvgl_sim\b/) {
      } else { $un++ }
    }
    print "werror=$werror\nwerror_exceptions=" . scalar(@ex) . "\nwerror_unapproved=$un\n";
  ' "$1" 2>/dev/null
}
a2_names() { grep -oE "^[[:space:]]*#[[:space:]]*($1)[[:space:]]+[A-Za-z0-9_]+" "$2" 2>/dev/null | awk '{print $NF}' | LC_ALL=C sort -u; }
a2_report() {  # <lv_conf_sim.h>
  local f=$1 inc='^[[:space:]]*#[[:space:]]*include[[:space:]]+"(\.\./)+include/lv_conf\.h"'
  grep -cE "$inc" "$f" 2>/dev/null | sed 's/^/device_conf_includes=/'
  grep -E '^[[:space:]]*#[[:space:]]*include\b' "$f" 2>/dev/null | grep -cvE "$inc" | sed 's/^/other_includes=/'
  a2_names 'define|undef' "$f" | grep -vE "$RE_SIMCONF_OK" | count
  LC_ALL=C comm -23 <(a2_names undef "$f") <(a2_names define "$f") | wc -l | sed 's/^/undef_only=/'
  awk '/^[[:space:]]*#[[:space:]]*define[[:space:]]/ {
      l = $0; sub(/^[[:space:]]*#[[:space:]]*define[[:space:]]+/, "", l)
      name = l; sub(/[^A-Za-z0-9_].*$/, "", name)
      v = substr(l, length(name) + 1); sub(/[[:space:]]*(\/\/.*|\/\*.*)$/, "", v); sub(/^[[:space:]]+/, "", v); sub(/[[:space:]]+$/, "", v)
      if (name == "LV_USE_OS") want = "LV_OS_NONE"
      else if (name == "LV_BUILD_EXAMPLES") want = "0"
      else if (name == "LV_ASSERT_HANDLER") want = "abort();"
      else if (name == "LV_ASSERT_HANDLER_INCLUDE") want = "<stdlib.h>"
      else if (name ~ /^LV_USE_ASSERT_/ || name == "LV_USE_LOG") want = "1"
      else next
      if (v != want) bad++
    } END { print "bad_values=" bad + 0 }' "$f" 2>/dev/null
}
a5_report() {  # <audit_baseline.txt>
  local f=$1 s n
  for s in home advanced sweep wave keypad keyboard picker other; do
    if [ "$s" = other ]; then n=$(list_lines "$f" | grep -cvE '^[a-z_]+ +(home|advanced|sweep|wave|keypad|keyboard|picker)\|')
    else n=$(list_lines "$f" | grep -cE "^[a-z_]+ +$s\|"); fi
    echo "$s=$n"; done
  list_lines "$f" | awk '{print $1}' | sort | uniq -c | awk '{print "rule_" $2 "=" $1}'
  list_lines "$f" | grep -vE '^(target_min|gap) ' | grep -cxFf <(printf '%s\n' "$A5_APPROVED") | sed 's/^/nonplan_waivers=/'
  list_lines "$f" | grep -vE '^(target_min|gap) ' | grep -cvxFf <(printf '%s\n' "$A5_APPROVED") | sed 's/^/not_waivable=/'
  list_lines "$f" | grep -cvE "$RE_A5LINE" | sed 's/^/malformed=/'
  list_lines "$f" | LC_ALL=C sort | LC_ALL=C uniq -d | wc -l | sed 's/^/duplicates=/'
  list_lines "$f" | wc -l | sed 's/^/waivers=/'
}
a6_report() {  # <expected_fail.txt>: lines "<scenario> <assertion id> [<W>x<H>]"
  list_lines "$1"
  list_lines "$1" | awk -v sizes="$A6_SIZES" '
    BEGIN { n = split(sizes, S, " "); for (i = 1; i <= n; i++) ok[S[i]] = 1 }
    { lines++
      if ($0 !~ /^[a-z0-9_]+ +[a-z0-9_]+( +[0-9]+x[0-9]+)?$/ || (NF == 3 && !($3 in ok))) { mal++; next }
      if ($2 == "crash") res++   # the id the driver gives a child that died: never an expected failure
      k = $1 "@" (NF == 3 ? $3 : "*"); if (k in seen) dup++; seen[k] = 1
      if (NF == 2) { def[$1] = 1; for (i = 1; i <= n; i++) at[S[i] " " $1] = 1 }
      else { if (!($1 in def)) early[k] = 1; sized[k] = $1; at[$3 " " $1] = 1 }
    }
    END {
      for (k in sized) { if (!(sized[k] in def)) nodef++; else if (k in early) before++ }
      for (k in at) { split(k, p, " "); cnt[p[1]]++ }
      printf "lines=%d\nexpected_fail=%d\n", lines, cnt[S[1]]
      for (i = 2; i <= n; i++) printf "xfail_%s=%d\n", S[i], cnt[S[i]]
      printf "malformed=%d\nduplicates=%d\nsized_without_default=%d\nsized_before_default=%d\nreserved_ids=%d\n", mal, dup, nodef, before, res
    }'
}
a6_unknown() {  # <expected_fail.txt> <sim dir>: listed scenario names that are not in the scenario table
  LC_ALL=C comm -23 <(list_lines "$1" | awk '{print $1}' | LC_ALL=C sort -u) <(sim_scenarios "$2" | LC_ALL=C sort -u) | wc -l
}
a4_report() {  # <artifact dir> <sim dir>: the SIM keys, and whether they agree with the list files
  local d=$1 sim=$2 f=$1/summary.txt bad="" np sf sx a5 a6
  [ -f "$f" ] || { echo "NO-ARTIFACT $f"; return; }
  cat "$f"
  np=$(kv "$f" nonplan_waivers)
  [ -n "$np" ] || { np=$(kv "$d/${A6_SIZES%% *}/summary.txt" nonplan_waivers); echo "nonplan_waivers=$np"; }
  sf=$(kv "$d/${A6_SIZES##* }/summary.txt" failed); sx=$(kv "$d/${A6_SIZES##* }/summary.txt" xfail)
  echo "smoke_failed=$sf"; echo "smoke_xfail=$sx"
  a5=$(a5_report "$sim/audit_baseline.txt"); a6=$(a6_report "$sim/expected_fail.txt")
  [ "$(kv "$f" scenarios)" = "$(sim_scenarios "$sim" | LC_ALL=C sort -u | wc -l)" ] || bad="$bad scenarios"
  [ "$(kv "$f" xfail)" = "$(printf '%s\n' "$a6" | key expected_fail)" ] || bad="$bad xfail"
  [ "$sx" = "$(printf '%s\n' "$a6" | key "xfail_${A6_SIZES##* }")" ] || bad="$bad smoke_xfail"
  [ "$np" = "$(( $(printf '%s\n' "$a5" | key nonplan_waivers) + $(printf '%s\n' "$a5" | key not_waivable) ))" ] || bad="$bad nonplan_waivers"
  local w s; w=$(kv "$f" waived); s=$(kv "$f" stale_waivers)
  [ "$(( ${w:-0} + ${s:-0} ))" = "$(printf '%s\n' "$a5" | key waivers)" ] || bad="$bad waived"
  if [ -z "$bad" ]; then echo "consistent=yes"; else echo "consistent=no ($(echo $bad))"; fi
}
a7_report() {  # <run_pipeline.sh>: the runner counts on lines that are not comments
  grep -c 'loop not built (Phase 2)' "$1" | sed 's/^/stub_lines=/'
  grep -vE '^[[:space:]]*#' "$1" | grep -c 'sim/lvgl/run_sim\.sh' | sed 's/^/runner_lines=/'
  grep -c 'loop not built (Phases 5-6)' "$1" | sed 's/^/studio_stub_lines=/'
}

id=${1:-list}
case "$id" in
  list) grep -oE '^  [A-Za-z0-9.]+\)' "$0" | tr -d ' )' | tr '\n' ' '; echo ;;

  # ---- ISR and build (every firmware barrier, after the loop D build) ----
  ISR.1) isr_code < lib/ckp_gen/TableCkpGenerator.cpp | diff - $ISRBASE/onAlarm.base.src | count ;;
  ISR.2) isr_listing $ELF | diff - $ISRBASE/onAlarm.base.dis | count ;;
  ISR.3) xtensa-esp-elf-nm -S $ELF | grep onAlarm ;;
  ISR.4) xtensa-esp-elf-size -A $ELF | grep -E '^\.iram0\.text ' ;;
  SIZE)  ls -l .pio/build/esp32-s3-n4r8/firmware.bin | awk '{print "image=" $5 " delta=" $5-1613232}'
         f="$OUT/firmware/esp32-s3-n4r8.size.txt"
         if [ -f "$f" ]; then grep -E '^(ram_used|flash_used|image_bytes|warnings)=' "$f"
           awk -F= '$1=="ram_used"{print "ram_delta=" $2-136392}' "$f"
         else echo "NO-ARTIFACT $f"; fi ;;

  # ---- whole cycle: things that must not change ----
  K.1) # locked areas: partition table, board json, device lv_conf.h, the S3 board files (pins, display init)
       git diff $BASE --numstat -- partitions_signalgen.csv boards/esp32-s3-n4r8.json include/lv_conf.h boards/jc4827w543 | count ;;
  K.2) # engine, capture, sweep, DSL compiler, storage, WiFi link, built-in tables, both frozen references
       git diff $BASE --numstat -- lib/ckp_gen lib/ckp_capture lib/sweep lib/dsl lib/wifi_link lib/patterns \
         lib/storage/LittleFSInit.cpp lib/storage/LittleFSInit.h lib/storage/NvsStore.cpp lib/storage/NvsStore.h lib/storage/NvsSchema.h \
         lib/ui_lvgl/serial_cli.cpp lib/ui_lvgl/serial_cli.h lib/app_host \
         test/reference/frozen test/reference/frozen16 | count ;;
  K.3) # platformio.ini: only comment lines and the unused display macro may change (U13 + U17)
       git diff $BASE -- platformio.ini | grep -E '^[-+][^-+]' | grep -vE '^[-+][[:space:]]*;' | grep -v 'SIGGEN_HAS_DISPLAY' | count
       grep -c 'SIGGEN_HAS_DISPLAY' platformio.ini | sed 's/^/macro_lines=/'
       grep -rl 'SIGGEN_HAS_DISPLAY' lib src core ports boards include test 2>/dev/null | wc -l | sed 's/^/macro_users=/' ;;
  K.4) # .pio is read only: the vendored LVGL tree equals the content baseline recorded before G1
       if [ ! -f "$LVGL/lvgl.h" ]; then echo "NO-TREE $LVGL"; else
         h=$(lvgl_hash); echo "files=$(find "$LVGL" -type f | wc -l)"; echo "tree=$h"
         if [ -f "$LVGLBASE" ]; then b=$(awk 'NR==1{print $1}' "$LVGLBASE"); echo "baseline=$b"
           [ "$h" = "$b" ] && echo "match=yes" || echo "match=no"
         else echo "match=NO-BASELINE"; fi
       fi ;;
  K.4r) # record the baseline once (G0); never overwrites
       if [ -f "$LVGLBASE" ]; then echo "EXISTS $LVGLBASE"; elif [ ! -f "$LVGL/lvgl.h" ]; then echo "NO-TREE $LVGL"; else
         echo "$(lvgl_hash)  $LVGL  files=$(find "$LVGL" -type f | wc -l)" > "$LVGLBASE"; cat "$LVGLBASE"; fi ;;
  K.5) # by name, so that tests another cycle adds to the manifest do not move the figures
       names=$(grep -vE '^#|^$' test/native_tests.manifest | cut -d'|' -f1 | tr -d ' ')
       echo "tests=$(printf '%s\n' "$names" | wc -l)"
       n=0; for t in $C17_TESTS; do printf '%s\n' "$names" | grep -qx "$t" && { n=$((n+1)); echo "present $t"; }; done
       echo "c17_present=$n"
       git show "$BASE:test/native_tests.manifest" | grep -vE '^#|^$' | cut -d'|' -f1 | tr -d ' ' |
         while read -r t; do printf '%s\n' "$names" | grep -qx "$t" || echo "MISSING $t"; done | grep -c MISSING | sed 's/^/base_missing=/'
       printf '%s\n' "$names" | sort | uniq -d | wc -l | sed 's/^/duplicate_names=/' ;;
  K.6) # no GPIO literal outside a board file; the wiring holds no manager logic
       code_hits "$RE_GPIOLIT" src lib core ports | count
       code_hits "$RE_MGR" src/main.cpp | mgr_hits | wc -l | sed 's/^/main_mgr_hits=/'
       wc -l < src/main.cpp | sed 's/^/main_lines=/'
       code_hits "$RE_CTRL" src/exec_ports_esp.cpp | wc -l | sed 's/^/exec_ports_ctrl=/' ;;
  K.7) # PatternStorage: additions only (saveDslSafe, listPatternsBounded); no BASE line is gone
       for f in lib/storage/PatternStorage.h lib/storage/PatternStorage.cpp; do
         dropped_from_base "$f" | sed "s|^|DROPPED $f: |"; done | count
       code_hits '\b(saveDslSafe|listPatternsBounded)\(' lib/storage/PatternStorage.cpp | wc -l | sed 's/^/new_function_lines=/'
       code_hits '\.rename\(' lib/storage/PatternStorage.cpp | wc -l | sed 's/^/rename_calls=/' ;;

  # ---- B1: contract gate (G1) ----
  C1.1) absent_count core/app_core/Stored.h core/app_core/Stored.cpp test/test_app_stored.cpp ;;
  C1.2) # LoadStored is appended: the 18 enumerators of BASE keep their order and values
        diff <(git show "$BASE:core/app_core/Command.h" | enum_names) <(enum_names < core/app_core/Command.h | head -18) | grep -E '^[<>]' | count
        enum_names < core/app_core/Command.h | tail -1 | sed 's/^/last=/'
        enum_names < core/app_core/Command.h | wc -l | sed 's/^/enumerators=/' ;;
  C1.3) grep -nE '\breadStored\(' ports/AppBus.h | count ;;
  C1.4) grep -nE '\(\*textAlloc\)|\(\*lastError\)|\(\*markStored\)|kDslSourceCap' core/app_core/Executor.h | count
        grep -oE 'kDslSourceCap *= *[0-9]+' core/app_core/Executor.h | sed 's/ //g'
        grep -oE 'kLoadBufLen *= *[0-9]+' lib/app_host/AppHost.cpp | sed 's/ //g' ;;
  C1.5) # additive only: no code line of a BASE contract header is gone
        for f in core/app_core/Command.h core/app_core/Executor.h core/app_core/Dispatch.h ports/AppBus.h; do
          dropped_from_base "$f" | sed "s|^|DROPPED $f: |"; done | count
        git diff $BASE --numstat -- core/app_core/AppState.h core/app_core/Saved.h core/app_core/Saved.cpp core/app_core/Engine.h \
          core/app_core/UiPolicy.h ports/board.h ports/IClock.h ports/ILog.h ports/IPulseEngine.h | wc -l | sed 's/^/untouched_changed=/' ;;
  C1.6) grep -nE '\blegacy_runs\b|\bword_runs\b' core/app_core/Dispatch.h | grep -oE 'legacy_runs|word_runs' | sort -u | count ;;

  # ---- B2: core (G2) - U5, LoadStored, U16, stored directory ----
  U5.1) # the frozen-behaviour switch has no shipped caller
        code_hits '\blegacy_runs\b' lib src boards ports | count
        code_hits '\blegacy_runs\b' core/app_core/Dispatch.cpp | wc -l | sed 's/^/dispatch_lines=/' ;;
  U5.2) grep -nE "$RE_U5ROW" test/app_golden.h | count ;;
  U5.3) # the random and the built runs of test_app_dispatch_diff (read from the last loop C run)
        l=$(run_log test_app_dispatch_diff)
        if [ -f "$l" ]; then grep -E '^(serial streams=|u5 |json lines=|corpus lines=|golden-vs-reference)' "$l"
          fresh "$l" core/app_core/Dispatch.cpp test/test_app_dispatch_diff.cpp test/app_golden.h
        else echo "NO-ARTIFACT $l"; fi ;;
  R14.1) code_hits 'CmdType::LoadStored' core/app_core/Executor.cpp | count
         code_hits 'LoadStored' src/main.cpp src/app_bus.cpp src/exec_ports_esp.cpp | wc -l | sed 's/^/platform_hits=/' ;;
  R14.2) absent_count lib/app_exec/StoredDir.h lib/app_exec/StoredDir.cpp test/test_exec_stored.cpp ;;
  R14.3) # the executor differential still runs with its full size, against the unchanged frozen text
         m=$(grep -E '^test_app_executor_diff[[:space:]]*\|' test/native_tests.manifest)
         echo "diff_args=$(printf '%s\n' "$m" | awk -F'|' '{gsub(/^[ \t]+|[ \t]+$/, "", $4); print $4}')"
         l=$(run_log test_app_executor_diff)
         if [ -f "$l" ]; then tail -1 "$l"; fresh "$l" core/app_core/Executor.cpp test/test_app_executor_diff.cpp test/reference/ref16_manager.cpp
         else echo "NO-ARTIFACT $l"; fi ;;
  R14.8) # the long executor run of B2: $OUT/logic/test_app_executor_diff 2000 200 > $OUT/logic/test_app_executor_diff.long.log
         l="$OUT/logic/test_app_executor_diff.long.log"
         if [ -f "$l" ]; then tail -1 "$l"; fresh "$l" core/app_core/Executor.cpp test/test_app_executor_diff.cpp test/reference/ref16_manager.cpp
         else echo "NO-ARTIFACT $l"; fi ;;
  U16.1) for f in core/app_core/Executor.cpp lib/app_exec/PatternDir.cpp; do
           echo "$f $(code_hits 'lastError' "$f" | wc -l)"; done
         code_hits 'ref16_dslCompile' test/reference/ref16_manager.cpp | wc -l | sed 's/^/mirror_lines=/' ;;

  # ---- B3: LVGL-free models (G3) ----
  M.1) absent_count $UM/Metrics.h $UM/Metrics.cpp $UM/NumEntry.h $UM/NumEntry.cpp $UM/PickerModel.h $UM/PickerModel.cpp \
         $UM/Stepper.h $UM/Stepper.cpp test/test_ui_metrics.cpp test/test_ui_numentry.cpp test/test_ui_picker.cpp \
         test/test_ui_stepper.cpp test/reference/frozen17/home_picker.inc ;;
  M.2) # no LVGL, framework, bus or board name and no preprocessor conditional in the models
       code_hits "$RE_MODEL_LVGL" $UM | count
       all_hits "$RE_PPCOND" $UM | wc -l | sed 's/^/pp_conditionals=/' ;;
  M.3) # the frozen picker text is the BASE text, byte for byte
       git show "$BASE:$HOME_CPP" | picker_range | cmp - test/reference/frozen17/home_picker.inc 2>&1 | count
       git show "$BASE:$HOME_CPP" | picker_range | wc -l | sed 's/^/base_lines=/' ;;
  M.4) l=$(run_log test_ui_picker)
       if [ -f "$l" ]; then grep -E '^(picker-diff|picker rows)' "$l"; tail -1 "$l"; fresh "$l" lib/ui_model/PickerModel.cpp test/test_ui_picker.cpp
       else echo "NO-ARTIFACT $l"; fi ;;

  # ---- B4: platform (G4) ----
  R14.4) code_hits '\breadStored\b|\bsetStored\b|\btableSeq\b' src/app_bus.cpp src/app_bus_owner.h | count ;;
  R14.5) # the stored list is synchronised once in setup() before the boot block, and after every command
         for k in "$RE_STOREDSYNC" 'execBoot\(' 'execCommand\('; do
           echo "$(code_hits "$k" src/main.cpp | wc -l) $(code_hits "$k" src/main.cpp | cut -d: -f2 | tr '\n' ',' | sed 's/,$//')"
         done | awk '{c=c $1 " "; l=l ($2==""?0:$2) " "} END{print "calls=" c; print "lines=" l}' ;;
  R14.6) code_hits 'lastError|LastError|markStored|MarkStored|textAlloc|TextAlloc|storedSave|storedRemove|saveDslSafe|listPatternsBounded' src/exec_ports_esp.cpp | count ;;

  # ---- B5: Loop A (G5, G5b). Rows revised in rev 3 (plan section 20); expected values in 8.1 ----
  A.1) # simulator inventory and build rules; the driver is the one file that defines main()
       absent_count $HOSTB/board_host_sim.cpp $HOSTB/host_sim.h $SIM/CMakeLists.txt $SIM/lv_conf_sim.h $SIM/run_sim.sh \
         $SIM/fake_bus.cpp $SIM/fake_bus.h $SIM/audit.cpp $SIM/audit_baseline.txt $SIM/expected_fail.txt $SIM/sim_modules.cpp
       echo "main_defs=$(sim_main_defs $SIM $HOSTB)"
       ls $SIM/scenarios/*.cpp 2>/dev/null | wc -l | sed 's/^/scenario_files=/'
       sim_scenarios $SIM | LC_ALL=C sort -u | wc -l | sed 's/^/scenarios_registered=/'
       sim_scenarios $SIM | LC_ALL=C sort | LC_ALL=C uniq -d | wc -l | sed 's/^/scenario_name_duplicates=/'
       ui_modules_of $SIM/sim_modules.cpp | wc -l | sed 's/^/sim_modules=/'
       echo "module_set_diff=$(module_set_diff $SIM/sim_modules.cpp src/ui_modules_base.cpp)"
       sim_flags $SIM/CMakeLists.txt ;;
  A.2) # the simulator configuration is the device configuration plus named overrides, never a copy
       if [ -f $SIM/lv_conf_sim.h ]; then a2_report $SIM/lv_conf_sim.h; else echo "NO-FILE $SIM/lv_conf_sim.h"; fi ;;
  A.3) # headless and offline
       { grep -rnE "$RE_SIMSDL" $SIM $HOSTB 2>/dev/null; grep -rnE "$RE_SIMNET" $SIM $HOSTB 2>/dev/null; } | count ;;
  A.4) # the last run, cross-checked against the list files; a summary older than its inputs is not evidence
       a4_report "$OUT/sim" $SIM
       if [ -f "$OUT/sim/summary.txt" ]; then
         fresh "$OUT/sim/summary.txt" $(find $SIM $HOSTB $UI $UM include/lv_conf.h -type f 2>/dev/null); fi ;;
  A.5) # waiver ratchet: known findings of screens that are not migrated yet, per screen
       f=$SIM/audit_baseline.txt
       if [ -f "$f" ]; then
         a5_report "$f"
         if git cat-file -e "$REF:$f" 2>/dev/null; then
           comm -13 <(git show "$REF:$f" | grep -vE '^[[:space:]]*(#|$)' | sort) <(list_lines "$f" | sort) | wc -l | sed 's/^/added_since_ref=/'
         else echo "added_since_ref=NO-REF"; fi
       else echo "NO-FILE $f"; fi ;;
  A.6) f=$SIM/expected_fail.txt
       if [ -f "$f" ]; then a6_report "$f"; echo "unknown_scenarios=$(a6_unknown "$f" $SIM)"
       else echo "NO-FILE $f"; fi ;;
  A.7) a7_report tools/run_pipeline.sh ;;
  A.8) # nothing of the simulator in the device build (every board but the host board)
       { code_hits "$RE_HOSTLEAK" lib src core ports include $(ls -d boards/*/ 2>/dev/null | grep -v "^$HOSTB/"); grep -nE "$RE_HOSTLEAK" platformio.ini; } | count ;;

  # ---- B6: S1 UI (G6) ----
  P7.1) grep -c 'lv_dropdown_set_text' $HOME_CPP | sed 's/^/count=/' ;;
  P7.2) grep -c 'lv_dropdown_set_selected' $HOME_CPP | sed 's/^/count=/' ;;
  P7.3) # one function fills the closed-box buffer, and it ends by invalidating the dropdown (F2)
        body=$(sed -n '/^static void refresh_closed_text() {$/,/^}/p' $HOME_CPP)
        printf '%s\n' "$body" | sed -E 's://.*$::' | grep -c 'lv_obj_invalidate(dd_patterns)' | sed 's/^/invalidate_in_refresh=/'
        code_hits 's_dd_closed' $HOME_CPP | grep -vE 'static char s_dd_closed\[|lv_dropdown_set_text\(' |
          grep -vFf <(printf '%s\n' "$body" | grep 's_dd_closed' | sed -E 's/^[[:space:]]+//' ; echo '@@none@@') | wc -l | sed 's/^/fills_outside=/'
        code_hits 'refresh_closed_text\(\)' $HOME_CPP | wc -l | sed 's/^/refresh_lines=/'
        code_hits 'pickActiveName\(' $(ui_files) | wc -l | sed 's/^/active_name_calls=/' ;;
  P7.4) # the picker logic exists once: in the model
        code_hits "$RE_PICKER_OLD" $UI | count ;;
  P8.1) grep -c 'lv_obj_align(bm, LV_ALIGN_BOTTOM_MID' $WIDGETS | sed 's/^/count=/' ;;
  P8.2) grep -c 'lv_obj_set_size(bm, 300, 216)' $WIDGETS | sed 's/^/count=/' ;;
  P8.3) code_hits "$RE_NUMMODEL" $KEYPAD | grep -oE "$RE_NUMMODEL" | sort -u | count
        code_hits "$RE_KP_OLD" $WIDGETS $KEYPAD | wc -l | sed 's/^/old_keypad_lines=/'
        grep -c '"Cancel"' $KEYPAD 2>/dev/null | sed 's/^/cancel_keys=/' ;;
  P8.4) # the keypad holds no pixel size written as a number; its sizes come from Metrics
        if [ -f $KEYPAD ]; then
          sed -E 's://.*$::' $KEYPAD | no_fractions | grep -nE "$RE_PXLIT" | count
          code_hits 'metricsFor\(|\bMetrics\b' $KEYPAD | wc -l | sed 's/^/metrics_lines=/'
        else echo "NO-FILE $KEYPAD"; fi ;;
  R14.7) code_hits 'CmdType::LoadStored' $UI | count
         code_hits '\breadStored\(' $UI | wc -l | sed 's/^/reads=/'
         code_hits "$RE_UISTORAGE" $UI $UM | wc -l | sed 's/^/storage_names=/' ;;
  UI.1) code_hits "$RE_FRAMEWORK" $(ui_files) $UM | count ;;
  UI.2) all_hits "$RE_PPCOND" $(ui_files) | count ;;
  UI.3) code_hits "$RE_SIZELIT" $UI $UM | grep -v serial_cli | grep -v "$UM/Metrics" | count ;;
  UI.4) all_hits '^[[:space:]]*#[[:space:]]*include' $(ui_files) | sed -E 's/.*include *[<"]([^>"]+)[>"].*/\1/' | sort -u |
          grep -vE "$RE_UIHDR_OK" | count ;;
  UI.5) # the shell reaches screens only through descriptors (cycle 16 U5.14, U5.15)
        code_hits 'registryClear|min_class|\bs_screens\b|screenAt|screenById' $UI/ui_shell.cpp $WIDGETS $UI/ui_internal.h \
          $(ls $UI/screens_base/screen_*.cpp 2>/dev/null) | count
        { code_hits 'build_(home|advanced)_tab|open_(sweep|wave)_panel' $UI/ui_shell.cpp
          code_hits 'open_(sweep|wave)_panel|on_adv_row_(sweep|wave)|build_home_tab' $UI/screens_base/screen_advanced.cpp; } | wc -l | sed 's/^/direct=/' ;;

  # ---- after the cut line: one row per migrated screen ----
  RD.sweep) grep -cE "$RE_ALIGNLIT" $SWEEP_CPP | sed 's/^/literal_aligns=/'
            grep -c 'lv_obj_set_pos(' $SWEEP_CPP | sed 's/^/set_pos=/'
            grep -rhoE "$RE_SPINBOX" $UI --include='*.cpp' | wc -l | sed 's/^/spinbox_calls=/'
            code_hits 'make_value_box|KpField|s_kp_fields|s_kp_field_n' $UI | wc -l | sed 's/^/value_box_lines=/'
            grep -cE "$RE_SHADOW" $SWEEP_CPP | sed 's/^/shadows=/'
            code_hits 'make_field_card\(|make_segmented\(|lv_bar_create\(' $SWEEP_CPP | wc -l | sed 's/^/new_widgets=/' ;;
  RD.home)  grep -cE "$RE_ALIGNLIT" $HOME_CPP | sed 's/^/literal_aligns=/'
            grep -c 'lv_obj_set_pos(' $HOME_CPP | sed 's/^/set_pos=/'
            code_hits 'lv_dropdown_[a-z_]+\(|opts\[4096\]' $HOME_CPP | wc -l | sed 's/^/dropdown_lines=/'
            grep -cE "$RE_SHADOW" $HOME_CPP | sed 's/^/shadows=/'
            code_hits 'ui::step(Begin|Apply|Size)\b' $(ui_files) | wc -l | sed 's/^/stepper_calls=/'
            code_hits 'open_keypad\(' $HOME_CPP | wc -l | sed 's/^/keypad_entries=/'
            code_hits "$RE_STEPEVT" $HOME_CPP | grep -oE "$RE_STEPEVT" | sort -u | wc -l | sed 's/^/stepper_events=/' ;;
  RD.wave)  grep -cE "$RE_ALIGNLIT" $WAVE_CPP | sed 's/^/literal_aligns=/'
            grep -c 'lv_obj_set_pos(' $WAVE_CPP | sed 's/^/set_pos=/'
            absent_count $UM/WaveMeasure.h $UM/WaveMeasure.cpp $UM/WaveRaster.h $UM/WaveRaster.cpp \
              test/test_ui_wave_measure.cpp test/test_ui_wave_raster.cpp
            code_hits 'ui::wave(Clamp|ColOf|PosOf|Snap|Delta)\b' $WAVE_CPP | wc -l | sed 's/^/measure_calls=/' ;;
  RD.all)   grep -rhE "$RE_SHADOW" $UI --include='*.cpp' | wc -l | sed 's/^/shadows=/'
            grep -rhoE "$RE_SPINBOX" $UI --include='*.cpp' | wc -l | sed 's/^/spinbox_calls=/'
            for f in home sweep wave; do
              echo "$f=$(grep -cE "$RE_ALIGNLIT" $UI/screens_base/screen_$f.cpp)"; done ;;

  selftest)
    t=$(mktemp -d); pass=0; fail=0
    ctl() { # ctl <name> <regex> <line that must match>
      if printf '%s\n' "$3" | grep -qE "$2"; then echo "PASS $1"; pass=$((pass+1)); else echo "FAIL $1"; fail=$((fail+1)); fi; }
    neg() { # neg <name> <regex> <line that must NOT match>
      if printf '%s\n' "$3" | grep -qE "$2"; then echo "FAIL $1"; fail=$((fail+1)); else echo "PASS $1"; pass=$((pass+1)); fi; }
    ctl RE_FRAMEWORK     "$RE_FRAMEWORK"   '  const uint32_t now_ms = millis();'
    neg RE_FRAMEWORK_neg "$RE_FRAMEWORK"   '  lv_obj_set_size(kb_filter, w, 116); const uint32_t t = lv_tick_get();'
    ctl RE_PPCOND        "$RE_PPCOND"      '#if defined(SIGGEN_HAS_DISPLAY)'
    neg RE_PPCOND_neg    "$RE_PPCOND"      '#pragma once'
    ctl RE_SIZELIT       "$RE_SIZELIT"     'static constexpr int SCREEN_W = 1280;'
    ctl RE_MGR           "$RE_MGR"         '      case app::CmdType::LoadStored: {'
    ctl RE_MGR2          "$RE_MGR"         '  const size_t n = PatternStorage::listPatterns(keys, max);'
    neg RE_MGR_neg       "$RE_MGR"         '      (void)app_exec::storedSync(&gStored);'
    ctl RE_GPIOLIT       "$RE_GPIOLIT"     '  pinMode(21, OUTPUT);'
    ctl RE_UISTORAGE     "$RE_UISTORAGE"   '  const size_t n = PatternStorage::listPatterns(keys, 16);'
    neg RE_UISTORAGE_neg "$RE_UISTORAGE"   '  app_bus::readStored(&s_stored);'
    ctl RE_MODEL_LVGL    "$RE_MODEL_LVGL"  '#include <lvgl.h>'
    ctl RE_MODEL_LVGL2   "$RE_MODEL_LVGL"  '  lv_obj_t* o = nullptr;'
    ctl RE_MODEL_LVGL3   "$RE_MODEL_LVGL"  '  return LV_SYMBOL_UP;'
    ctl RE_MODEL_LVGL4   "$RE_MODEL_LVGL"  '  lv_label_set_text(l, t);'
    neg RE_MODEL_LVGL_neg "$RE_MODEL_LVGL" 'int pickFind(const PickModel* m, RowKind kind, int16_t index) { return level_of(m); }'
    ctl RE_PICKER_OLD    "$RE_PICKER_OLD"  'static int fuzzy_score_one(const char* hay, const char* needle) {'
    ctl RE_PICKER_OLD2   "$RE_PICKER_OLD"  '  int16_t builtin_idx = s_pattern_dd_to_builtin[sel];'
    neg RE_PICKER_OLD_neg "$RE_PICKER_OLD" '  ui::pickBuild(&s_pick, s_items, n, kSections, 5, s_pattern_filter);'
    ctl RE_NUMMODEL      "$RE_NUMMODEL"    '  ui::numDigit(&s_num, (uint8_t)(t[0] - 48));'
    ctl RE_KP_OLD        "$RE_KP_OLD"      '    long v = strtol(s_kp.buf, NULL, 10);'
    ctl RE_KP_OLD2       "$RE_KP_OLD"      '  "Back", "OK", ""'
    ctl RE_ALIGNLIT      "$RE_ALIGNLIT"    '  lv_obj_align(btn_run, LV_ALIGN_TOP_LEFT, 342, 184);'
    ctl RE_ALIGNLIT2     "$RE_ALIGNLIT"    '  lv_obj_align_to(lbl_rpm_caption, arc_rpm, LV_ALIGN_CENTER, 0, 16);'
    neg RE_ALIGNLIT_neg  "$RE_ALIGNLIT"    '  lv_obj_align(lbl, LV_ALIGN_CENTER, 0, 0);'
    ctl RE_SHADOW        "$RE_SHADOW"      '  lv_obj_set_style_shadow_width(btn_run, 8, 0);'
    neg RE_SHADOW_neg    "$RE_SHADOW"      '  lv_obj_set_style_shadow_width(bm, 0, LV_PART_ITEMS);'
    ctl RE_SPINBOX       "$RE_SPINBOX"     '  lv_spinbox_set_value(spin, initial);'
    ctl RE_SIMNET        "$RE_SIMNET"      'FetchContent_Declare(lvgl GIT_REPOSITORY https://github.com/lvgl/lvgl.git)'
    ctl RE_SIMSDL        "$RE_SIMSDL"      'find_package(SDL2 REQUIRED)'
    neg RE_SIMSDL_neg    "$RE_SIMSDL"      'pkg_check_modules(PNG REQUIRED libpng)'
    ctl RE_SIMCONF_OK    "$RE_SIMCONF_OK"  'LV_USE_OS'
    neg RE_SIMCONF_neg   "$RE_SIMCONF_OK"  'LV_FONT_MONTSERRAT_40'
    neg RE_SIMCONF_neg2  "$RE_SIMCONF_OK"  'LV_MEM_SIZE'
    ctl RE_PXLIT         "$RE_PXLIT"       '  lv_obj_set_size(bm, 296, 248);'
    ctl RE_PXLIT2        "$RE_PXLIT"       '  lv_obj_set_style_pad_all(overlay_keypad, 12, 0);'
    ctl RE_PXLIT3        "$RE_PXLIT"       '  lv_obj_set_width(col, 152);'
    neg RE_PXLIT_neg     "$RE_PXLIT"       '  lv_obj_set_style_pad_all(overlay, m.pad, 0); lv_obj_set_size(bm, w, h);'
    n=$(printf '%s\n' '  lv_obj_set_size(overlay, lv_pct(100), lv_pct(100)); static int32_t col[] = {LV_GRID_FR(1), LV_GRID_FR(2), LV_GRID_TEMPLATE_LAST};' | no_fractions | grep -cE "$RE_PXLIT")
    [ "$n" = 0 ] && { echo "PASS RE_PXLIT_fractions"; pass=$((pass+1)); } || { echo "FAIL RE_PXLIT_fractions"; fail=$((fail+1)); }
    ctl RE_STEPEVT       "$RE_STEPEVT"     '  lv_obj_add_event_cb(btn, on_step, LV_EVENT_LONG_PRESSED, NULL);'
    ctl RE_KP_OLD3       "$RE_KP_OLD"      'static void open_numeric_keypad(lv_obj_t* target_spin, const char* field_name, int32_t min, int32_t max) {'
    # fresh(): a dependency newer than the log is reported
    : > "$t/old.log"; sleep 1; : > "$t/dep.cpp"
    [ "$(fresh "$t/old.log" "$t/dep.cpp" | cut -d' ' -f1)" = "fresh=no" ] && [ "$(fresh "$t/dep.cpp" "$t/old.log")" = "fresh=yes" ] &&
      { echo "PASS fresh"; pass=$((pass+1)); } || { echo "FAIL fresh"; fail=$((fail+1)); }
    ctl RE_HOSTLEAK      "$RE_HOSTLEAK"    '#include "host_sim.h"'
    ctl RE_STOREDSYNC    "$RE_STOREDSYNC"  '      (void)app_exec::storedSync(&gStored);'
    ctl RE_U5ROW         "$RE_U5ROW"       '  add("U5 two letters and LF are refused", "nn\n", "ERR unknown command NN\n");'
    # enum_names(): the BASE header has 18 enumerators, SelectSaved last
    n=$(git show "$BASE:core/app_core/Command.h" | enum_names | wc -l)
    l=$(git show "$BASE:core/app_core/Command.h" | enum_names | tail -1)
    [ "$n" = 18 ] && [ "$l" = SelectSaved ] && { echo "PASS enum_names"; pass=$((pass+1)); } || { echo "FAIL enum_names ($n $l)"; fail=$((fail+1)); }
    # picker_range(): the BASE picker text starts at the category rule and ends with the options call
    n=$(git show "$BASE:$HOME_CPP" | picker_range | wc -l)
    a=$(git show "$BASE:$HOME_CPP" | picker_range | head -1)
    b=$(git show "$BASE:$HOME_CPP" | picker_range | grep -c 'lv_dropdown_set_options(dd_patterns, opts);')
    [ "$n" -ge 200 ] && [ "$a" = 'static const char* category_for_pattern(const PatternRef* p) {' ] && [ "$b" = 1 ] &&
      { echo "PASS picker_range ($n lines)"; pass=$((pass+1)); } || { echo "FAIL picker_range ($n)"; fail=$((fail+1)); }
    # dropped_from_base(): a removed member line shows, an added one does not
    mkdir -p "$t/core/app_core"
    n=$( { git show "$BASE:core/app_core/Command.h" | norm | sort; } | comm -23 - <(git show "$BASE:core/app_core/Command.h" | grep -v 'SelectSaved' | norm | sort) | wc -l)
    [ "$n" -ge 1 ] && { echo "PASS dropped_detects"; pass=$((pass+1)); } || { echo "FAIL dropped_detects ($n)"; fail=$((fail+1)); }
    n=$( { git show "$BASE:core/app_core/Command.h" | norm | sort; } | comm -23 - <({ git show "$BASE:core/app_core/Command.h"; echo '  LoadStored'; } | norm | sort) | wc -l)
    [ "$n" = 0 ] && { echo "PASS dropped_additive"; pass=$((pass+1)); } || { echo "FAIL dropped_additive ($n)"; fail=$((fail+1)); }
    # mgr_hits(): the port installation is wiring; a settings write next to it still counts
    n=$(printf '%s\n' 'src/main.cpp:130:  NvsStore::setPorts(&gLog, &gClock);' | mgr_hits | wc -l)
    [ "$n" = 0 ] && { echo "PASS mgr_ports_neg"; pass=$((pass+1)); } || { echo "FAIL mgr_ports_neg ($n)"; fail=$((fail+1)); }
    n=$(printf '%s\n' 'src/main.cpp:131:  NvsStore::setPorts(&gLog, &gClock); NvsStore::saveAll(s);' | mgr_hits | wc -l)
    [ "$n" = 1 ] && { echo "PASS mgr_ports_mixed"; pass=$((pass+1)); } || { echo "FAIL mgr_ports_mixed ($n)"; fail=$((fail+1)); }
    # code_hits(): a match inside a // comment is not a hit
    printf '// lv_spinbox_set_value(a, 1);\nint x; // fuzzy_score\n  int s = fuzzy_score(p, f, t);\n' > "$t/a.cpp"
    n=$(code_hits "$RE_PICKER_OLD" "$t" | wc -l)
    [ "$n" = 1 ] && { echo "PASS code_hits"; pass=$((pass+1)); } || { echo "FAIL code_hits ($n)"; fail=$((fail+1)); }
    # count(): one stream, the count last, also when stdout is a file
    printf 'a\nb\n' | count > "$t/c.txt"
    [ "$(tail -1 "$t/c.txt")" = "count=2" ] && [ "$(wc -l < "$t/c.txt")" = 3 ] &&
      { echo "PASS count_file"; pass=$((pass+1)); } || { echo "FAIL count_file"; fail=$((fail+1)); }
    [ "$(printf '' | count)" = "count=0" ] && { echo "PASS count_empty"; pass=$((pass+1)); } || { echo "FAIL count_empty"; fail=$((fail+1)); }
    # list_lines(): comments and blank lines are not entries
    printf '# known findings\n\ntarget_min home|lv_dropdown|-|212x34\n  # note\ngap sweep|lv_button|STOP|120x40\n' > "$t/base.txt"
    n=$(list_lines "$t/base.txt" | wc -l)
    [ "$n" = 2 ] && { echo "PASS list_lines"; pass=$((pass+1)); } || { echo "FAIL list_lines ($n)"; fail=$((fail+1)); }
    # ---- Loop A rows (rev 3): every changed row on a seeded good input and on seeded bad ones ----
    eq() { # eq <name> <actual> <expected>
      if [ "$2" = "$3" ]; then echo "PASS $1"; pass=$((pass+1)); else echo "FAIL $1 (got '$2', want '$3')"; fail=$((fail+1)); fi; }
    # A.1: one file defines main(); a second main, or none, shows whatever the files are called
    mkdir -p "$t/s1/scenarios" "$t/s2" "$t/s0"
    printf 'int main(int argc, char** argv) {\n  return 0;\n}\n' > "$t/s1/main.cpp"
    printf '// int main() lives in main.cpp\nstatic int domain(int x);\n' > "$t/s1/harness.cpp"
    cp "$t/s1/main.cpp" "$t/s2/main.cpp"; cp "$t/s1/main.cpp" "$t/s2/sim_main.cpp"
    printf 'void helper() {}\n' > "$t/s0/sim_main.cpp"
    eq A1_main_one       "$(sim_main_defs "$t/s1")" 1
    eq A1_main_two_neg   "$(sim_main_defs "$t/s2")" 2
    eq A1_main_none_neg  "$(sim_main_defs "$t/s0")" 0
    printf '  static const std::vector<Scenario> v = {\n    {"audit_all_screens", audit_all_screens}, {"sweep_roundtrip", sweep_roundtrip},\n    {"wave_smoke", wave_smoke}};\n  expectCmd("Start");\n' > "$t/s1/scenarios/scenarios.cpp"
    eq A1_scenarios          "$(sim_scenarios "$t/s1" | LC_ALL=C sort -u | wc -l)" 3
    eq A1_scenarios_none_neg "$(sim_scenarios "$t/s0" | wc -l)" 0
    printf 'void registerUiModules() { ui_base_register(); }\n' > "$t/m_dev.cpp"
    printf 'void registerUiModules() { ui_base_register(); ui_ecu_register(); }\n' > "$t/m_more.cpp"
    printf '// ui_base_register();\nvoid registerUiModules() {}\n' > "$t/m_none.cpp"
    eq A1_modules_same        "$(module_set_diff "$t/m_dev.cpp" "$t/m_dev.cpp")" 0
    eq A1_modules_diff_neg    "$(module_set_diff "$t/m_dev.cpp" "$t/m_more.cpp")" 1
    eq A1_modules_comment_neg "$(ui_modules_of "$t/m_none.cpp" | wc -l)" 0
    cm_ok='target_compile_options(lvgl_sim PRIVATE -w -std=gnu11)
target_compile_options(sim_lvgl PRIVATE -std=gnu++17 -Wall -Wextra -Werror)
# -Wno-error=sign-compare was considered and not used
set_source_files_properties("${REPO}/lib/ui_lvgl/screens_base/screen_home.cpp" PROPERTIES
  COMPILE_OPTIONS "-Wno-error=unused-function;-Wno-error=unused-variable")'
    printf '%s\n' "$cm_ok" > "$t/cm.txt"
    eq A1_flags_b5 "$(sim_flags "$t/cm.txt" | tr '\n' ' ')" 'werror=1 werror_exceptions=2 werror_unapproved=0 '
    printf '%s\n' "$cm_ok" | head -3 > "$t/cm.txt"
    eq A1_flags_b6 "$(sim_flags "$t/cm.txt" | tr '\n' ' ')" 'werror=1 werror_exceptions=0 werror_unapproved=0 '
    printf '%s\n' "$cm_ok" | sed 's/screen_home\.cpp/screen_sweep.cpp/' > "$t/cm.txt"
    eq A1_flags_other_file_neg "$(sim_flags "$t/cm.txt" | key werror_unapproved)" 1
    printf '%s\n' "$cm_ok" | sed 's/-Wno-error=unused-variable/-Wno-error=sign-compare/' > "$t/cm.txt"
    eq A1_flags_other_flag_neg "$(sim_flags "$t/cm.txt" | key werror_unapproved)" 1
    printf '%s\n' "$cm_ok" | sed 's/-Wno-error=unused-variable/-Wno-error/' > "$t/cm.txt"
    eq A1_flags_blanket_neg "$(sim_flags "$t/cm.txt" | key werror_unapproved)" 1
    printf '%s\n' "$cm_ok" | sed 's/ -Werror)/)/' > "$t/cm.txt"
    eq A1_flags_no_werror_neg "$(sim_flags "$t/cm.txt" | key werror)" 0
    printf '%s\n' "$cm_ok" | sed 's/-Wall -Wextra -Werror/-w/' > "$t/cm.txt"
    eq A1_flags_warnings_off_neg "$(sim_flags "$t/cm.txt" | tr '\n' ' ')" 'werror=0 werror_exceptions=2 werror_unapproved=1 '
    # A.2: the approved overrides give zeros; a removed setting, a lowered switch, a hanging handler and a second include show
    conf_ok='#ifndef LV_CONF_SIM_H
#define LV_CONF_SIM_H
#include "../../include/lv_conf.h"
#undef LV_USE_OS
#define LV_USE_OS LV_OS_NONE
#undef LV_BUILD_EXAMPLES
#define LV_BUILD_EXAMPLES 0
// An LVGL assertion aborts the run
#undef LV_ASSERT_HANDLER_INCLUDE
#undef LV_ASSERT_HANDLER
#define LV_ASSERT_HANDLER_INCLUDE <stdlib.h>
#define LV_ASSERT_HANDLER abort();
#endif'
    conf_with() { { printf '%s\n' "$conf_ok" | grep -v '^#endif'; printf '%s\n' "$1"; echo '#endif'; } > "$t/conf.h"; }
    printf '%s\n' "$conf_ok" > "$t/conf.h"
    eq A2_g5 "$(a2_report "$t/conf.h" | tr '\n' ' ')" 'device_conf_includes=1 other_includes=0 count=0 undef_only=0 bad_values=0 '
    conf_with '#undef LV_FONT_MONTSERRAT_14'
    eq A2_undef_only_neg "$(a2_report "$t/conf.h" | grep -E '^(count|undef_only)=' | tr '\n' ' ')" 'count=1 undef_only=1 '
    conf_with '#define LV_MEM_SIZE (128 * 1024)'
    eq A2_pool_neg "$(a2_report "$t/conf.h" | key count)" 1
    conf_with '#define LV_USE_ASSERT_NULL 0'
    eq A2_lowered_switch_neg "$(a2_report "$t/conf.h" | grep -E '^(count|bad_values)=' | tr '\n' ' ')" 'count=0 bad_values=1 '
    printf '%s\n' "$conf_ok" | sed 's/abort();/while(1);/' > "$t/conf.h"
    eq A2_hanging_handler_neg "$(a2_report "$t/conf.h" | key bad_values)" 1
    conf_with '#include <SDL2/SDL.h>'
    eq A2_other_include_neg "$(a2_report "$t/conf.h" | key other_includes)" 1
    printf '%s\n' "$conf_ok" | sed 's:^#include:// #include:' > "$t/conf.h"
    eq A2_copy_neg "$(a2_report "$t/conf.h" | key device_conf_includes)" 0
    # A.5: only the approved exact line is an exception; any other line of a rule that cannot be waived counts
    base_ok='# known findings
gap home|dropdown&textarea|-&-|4x0
target_min home|btn|START|113x30
target_min keyboard|btnmatrix:key| |166x23
target_min keypad|btnmatrix:key|0|93x35
offscreen home|dropdown-list|-|475x182'
    base_with() { { printf '%s\n' "$base_ok"; printf '%s\n' "$1"; } > "$t/b.txt"; }
    a5_keys() { a5_report "$t/b.txt" | grep -E "^($1)=" | tr '\n' ' '; }
    printf '%s\n' "$base_ok" > "$t/b.txt"
    eq A5_approved "$(a5_keys 'home|keypad|keyboard|other|nonplan_waivers|not_waivable|malformed|duplicates|waivers')" \
      'home=3 keypad=1 keyboard=1 other=0 nonplan_waivers=1 not_waivable=0 malformed=0 duplicates=0 waivers=5 '
    printf '%s\n' "$base_ok" | sed 's/475x182/476x182/' > "$t/b.txt"
    eq A5_other_size_neg   "$(a5_keys 'nonplan_waivers|not_waivable')" 'nonplan_waivers=0 not_waivable=1 '
    base_with 'offscreen sweep|dropdown-list|-|475x182'
    eq A5_other_screen_neg "$(a5_keys 'nonplan_waivers|not_waivable')" 'nonplan_waivers=1 not_waivable=1 '
    base_with 'covered home|btn|START|113x30'
    eq A5_covered_neg      "$(a5_keys 'not_waivable')" 'not_waivable=1 '
    base_with 'text_clipped home|label|RPM|40x12'
    eq A5_clipped_neg      "$(a5_keys 'not_waivable')" 'not_waivable=1 '
    base_with '  offscreen home|dropdown-list|-|475x182'
    eq A5_indented_neg     "$(a5_keys 'not_waivable|malformed')" 'not_waivable=1 malformed=1 '
    base_with 'offscreen home|dropdown-list|-|475x182'
    eq A5_twice_neg        "$(a5_keys 'duplicates')" 'duplicates=1 '
    base_with 'target_min bench|btn|GO|20x20'
    eq A5_unknown_screen_neg "$(a5_keys 'other')" 'other=1 '
    base_with 'target_min home btn'
    eq A5_malformed_neg    "$(a5_keys 'malformed')" 'malformed=1 '
    # A.6: a third field is a run size that overrides the line without one; anything else is malformed
    xf_ok='# <scenario> <assertion id> [<size>]
home_closed_text closed_name_after_filter
keypad_readout readout_unoccluded
keypad_readout keys_primary_target 1280x800'
    xf_keys() { a6_report "$t/x.txt" | grep '=' | tr '\n' ' '; }
    printf '%s\n' "$xf_ok" > "$t/x.txt"
    eq A6_b5 "$(xf_keys)" 'lines=3 expected_fail=2 xfail_1280x800=2 malformed=0 duplicates=0 sized_without_default=0 sized_before_default=0 reserved_ids=0 '
    : > "$t/x.txt"
    eq A6_b6_empty "$(xf_keys)" 'lines=0 expected_fail=0 xfail_1280x800=0 malformed=0 duplicates=0 sized_without_default=0 sized_before_default=0 reserved_ids=0 '
    printf 'keypad_readout readout_unoccluded\nkeypad_readout keys_primary_target 800x480\n' > "$t/x.txt"
    eq A6_unknown_size_neg "$(a6_report "$t/x.txt" | key malformed)" 1
    printf 'keypad_readout readout_unoccluded smoke\n' > "$t/x.txt"
    eq A6_word_field_neg   "$(a6_report "$t/x.txt" | key malformed)" 1
    printf 'keypad_readout readout_unoccluded 1280x800 always\n' > "$t/x.txt"
    eq A6_four_fields_neg  "$(a6_report "$t/x.txt" | key malformed)" 1
    printf 'keypad_readout\n' > "$t/x.txt"
    eq A6_one_field_neg    "$(a6_report "$t/x.txt" | key malformed)" 1
    printf 'wave_smoke zoom_narrows 1280x800\n' > "$t/x.txt"
    eq A6_sized_only_neg   "$(a6_report "$t/x.txt" | key sized_without_default)" 1
    printf 'keypad_readout keys_primary_target 1280x800\nkeypad_readout readout_unoccluded\n' > "$t/x.txt"
    eq A6_order_neg        "$(a6_report "$t/x.txt" | key sized_before_default)" 1
    printf 'keypad_readout readout_unoccluded\nkeypad_readout keys_primary_target\n' > "$t/x.txt"
    eq A6_duplicate_neg    "$(a6_report "$t/x.txt" | key duplicates)" 1
    printf 'wave_smoke crash\n' > "$t/x.txt"
    eq A6_crash_neg        "$(a6_report "$t/x.txt" | key reserved_ids)" 1
    printf 'wave_smoke zoom_narrows\n' > "$t/x.txt"
    eq A6_known_scenario   "$(a6_unknown "$t/x.txt" "$t/s1")" 0
    printf '%s\n' "$xf_ok" > "$t/x.txt"
    eq A6_unknown_scenario_neg "$(a6_unknown "$t/x.txt" "$t/s1")" 2
    # A.4: the summary must agree with the scenario table and the two list files
    mkdir -p "$t/art/480x272" "$t/art/1280x800"
    printf '%s\n' "$base_ok" > "$t/s1/audit_baseline.txt"; printf 'wave_smoke zoom_narrows\n' > "$t/s1/expected_fail.txt"
    mk_sum() { # <scenarios> <xfail> <waived> <nonplan> <smoke xfail>
      printf 'status=PASS\nscenarios=%s\nfailed=0\nxfail=%s\nfindings=0\nwaived=%s\nstale_waivers=0\n' "$1" "$2" "$3" > "$t/art/summary.txt"
      printf 'xfail=%s\nnonplan_waivers=%s\n' "$2" "$4" > "$t/art/480x272/summary.txt"
      printf 'failed=0\nxfail=%s\n' "$5" > "$t/art/1280x800/summary.txt"; }
    mk_sum 3 1 5 1 1; eq A4_consistent          "$(a4_report "$t/art" "$t/s1" | key consistent)" yes
    eq A4_nonplan_shown "$(a4_report "$t/art" "$t/s1" | key nonplan_waivers)" 1
    mk_sum 3 1 5 0 1; eq A4_nonplan_hidden_neg  "$(a4_report "$t/art" "$t/s1" | key consistent)" 'no (nonplan_waivers)'
    mk_sum 5 1 5 1 1; eq A4_scenarios_neg       "$(a4_report "$t/art" "$t/s1" | key consistent)" 'no (scenarios)'
    mk_sum 3 2 5 1 1; eq A4_xfail_neg           "$(a4_report "$t/art" "$t/s1" | key consistent)" 'no (xfail)'
    mk_sum 3 1 5 1 0; eq A4_smoke_xfail_neg     "$(a4_report "$t/art" "$t/s1" | key consistent)" 'no (smoke_xfail)'
    mk_sum 3 1 4 1 1; eq A4_waived_neg          "$(a4_report "$t/art" "$t/s1" | key consistent)" 'no (waived)'
    eq A4_no_artifact_neg "$(a4_report "$t/none" "$t/s1" | cut -d' ' -f1)" NO-ARTIFACT
    # A.7: a comment that names the runner is not the runner
    printf '# Loop A runs sim/lvgl/run_sim.sh (plan 17)\nrun_loop A sim stub "loop not built (Phase 2)"\n' > "$t/rp.sh"
    eq A7_comment_neg "$(a7_report "$t/rp.sh" | tr '\n' ' ')" 'stub_lines=1 runner_lines=0 studio_stub_lines=0 '
    printf 'run_loop_a() { "$ROOT/sim/lvgl/run_sim.sh" "$1"; }\n' > "$t/rp.sh"
    eq A7_runner "$(a7_report "$t/rp.sh" | tr '\n' ' ')" 'stub_lines=0 runner_lines=1 studio_stub_lines=0 '
    # A.8: the simulator's names as G5 wrote them
    ctl RE_HOSTLEAK2     "$RE_HOSTLEAK"    '#include "fake_bus.h"'
    ctl RE_HOSTLEAK3     "$RE_HOSTLEAK"    '  -DLV_CONF_PATH=sim/lv_conf_sim.h'
    ctl RE_HOSTLEAK4     "$RE_HOSTLEAK"    '  fakebus::setState(s);'
    neg RE_HOSTLEAK_neg  "$RE_HOSTLEAK"    '  if (!app_bus::submit(c)) ui_show_error("busy");  // host simulation is elsewhere'
    rm -rf "$t"; echo "selftest pass=$pass fail=$fail" ;;

  *) echo "unknown id: $id" >&2; exit 2 ;;
esac
