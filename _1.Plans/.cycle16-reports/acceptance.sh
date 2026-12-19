#!/usr/bin/env bash
# Cycle 16 acceptance checks (plan 16 rev 2, section 8; rev 3 rows: section 20). The commands live
# here so that nothing is copied out of a markdown table.
#
#   acceptance.sh <ID> [REF]    run one check; prints its output lines, then "count=<n>"
#   acceptance.sh selftest      positive control: every pattern must match its seeded line
#   acceptance.sh list          print the IDs
#
# A check never decides PASS/FAIL itself: the expected output is stated in the plan.
# BASE is the cycle baseline. REF is the commit of an earlier barrier where one is needed
# (U5.8: the B4 commit, tag c16-B4; E6.3, E8.2, E8.7: the B5 commit, tag c16-B5).
# DSP.0 and U5.9 always compare against BASE: the locked panel and touch code is proven against
# the bench-verified baseline, never against an intermediate commit.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
BASE=010f615
REF=${2:-$BASE}
REP=_1.Plans/.cycle16-reports
ISRBASE=_1.Plans/.cycle15-reports
ELF=.pio/build/esp32-s3-n4r8/firmware.elf
export PATH="$HOME/.platformio/packages/toolchain-xtensa-esp-elf/bin:$PATH"

UI=lib/ui_lvgl
DSP=boards/jc4827w543/display_jc4827w543.cpp
SRC=(--include='*.h' --include='*.cpp')

RE_BUILDER='\bcb_[a-z_0-9]+|on_cb_|render_custom_step|build_custom_tab|tab_custom|\bs_cb(_prev_step)?\b|\bCb(State|Params|Sub|Run)\b|\bCB_[A-Z_]+|"CUSTOM"|rebuild_step_strip|builder_commit|kStepNames|kSubNames'
RE_KPOUT='int32_t\* *out\b|s_kp\.out|f->out\b|\bout; *\} *s_kp|const char\* name; int32_t\* out'
RE_STALE='CUSTOM|[Bb]uilder|DSL editor|DSL EDITOR|DSL textarea|Cycle 6\.a|M5\.7'
RE_BUILDER_SYM=' (cb_|on_cb_|render_custom_step|build_custom_tab|rebuild_step_strip|s_cb$|s_cb_prev_step)'
RE_UIDSL='LoadDsl|readNotes|dsl_error'
RE_HOOKS='ui_get_active_pattern_for_wave|ui_get_edge_counter|sweepCurrentRpm|__attribute__\(\(weak\)\)'
RE_USERTIER='userCount|userByIndex|forEach|findByKey|registerUserPattern|unregisterUser'
RE_UIHDR='#include *[<"](Sweep|PatternRef|CkpGenerator|NvsStore|PatternStorage|Dsl|wifi_link|serial_cli)\.h'
RE_FRAMEWORK='#include *[<"](Arduino|Wire|freertos|esp_|driver/|Arduino_GFX|PINS_|TAMC_)|\b(Serial|millis|micros|delay|yield|heap_caps_[a-z_]+|port[A-Z][A-Za-z_]*|portMUX_[A-Z_]+|task(ENTER|EXIT|YIELD)[A-Z_]*|x(Task|Queue|Semaphore|Timer|EventGroup|PortGetCoreID)[A-Za-z]*|v(Task|Queue|Semaphore)[A-Za-z]*|ux[A-Z][A-Za-z]*|pd(MS_TO_TICKS|TRUE|FALSE|PASS)|(Tick|Base|UBase)Type_t|(Task|Queue|Semaphore)Handle_t|[ID]RAM_ATTR|esp_[a-z0-9_]+|ESP_[A-Z0-9_]+|gpio_[a-z_]+|GPIO_NUM_[0-9]+|pinMode|digitalWrite|digitalRead|constrain|String)\b'
RE_PPCOND='^[[:space:]]*#[[:space:]]*(if|ifdef|ifndef|elif|else|endif)\b'
RE_PANEL='\bgfx\b|Arduino_GFX|PINS_JC4827W543|TAMC_GT911|touchController|GFX_BL|Wire\.|\bI2C_S(DA|CL)\b|TOUCH_(INT|RES)\b'
RE_PANELSEQ='gfx->|touchController|GFX_BL|Wire\.|kTouch[A-Z]|kPanel[A-Z]|kDisplayRotation|ROTATION_'
RE_SIZELIT='\b(480|272)\b'
RE_HASDISPLAY='SIGGEN_HAS_DISPLAY'
RE_UICB='on_ui_(rpm|pattern|run|invert)\b|ui_on_(rpm|pattern|run|invert)_cb|ui_get_active_pattern_for_wave|ui_get_edge_counter'
RE_SCRATCH='cleanupScratchDsl|s_scratch_active'
RE_EDITOR='sig::edit|sig4edit|ui_editor_register|screens_editor'
RE_MGR='switch *\(c\.type\)|case app::CmdType::|PatternLibrary::[A-Za-z]+\(|NvsStore::(set|save|tick)[A-Za-z]*\(|dslCompile|dslFree|PatternStorage::|sweepSet|sweepCurrentRpm|captureStart|captureFetchPattern|\.(applyR|setRpmR|startR|stopR|apply|setRpm|start|stop|setInverted|getInverted|healthPoll|debugFreezeTimer|getEdgeCounter|getCycleDurationUs|getCycleStartUs)\('
RE_OFFERED='registryClear|min_class|\bs_screens\b|screenAt|screenById'
RE_PRINTLN='(Serial\.println|DBG_PRINTLN)\((F\()?"[^"]*"'
RE_CTRL='\b(if|for|while|switch|do)\b'
RE_GENCLOCK='\bmicros\(\)|\bmillis\(\)|#include *<Arduino\.h>'
RE_SERIAL='\bSerial\.'
RE_LOGFMT='"(\[gen\]|\[main\]|\[boot\]|STAT |ERR ISRCOST)[^"]*"'
# rev 3 (plan 16 section 20)
RE_SEAM='registerUserPattern|unregisterUser|userByIndex|userCount|savedAdd|savedSetActive|intOrDash|"captured_%|"scratch_dsl"|"(\[gen\]|\[main\]|\[boot\]|STAT |ERR ISRCOST)'
RE_REALBIND='app_exec::(dirCompile|dirDiscard|dirAdopt|dirDropPrevious|dirCaptureStopAndRegister|savedFillFor|fillSavedThunk|execLogOps|engineOps|clockOps|patternOps)\b'
RE_THIRDPARTY='\.pio/libdeps/|/\.platformio/|framework-arduinoespressif32'
RE_COMPILED='^Compiling '
# The four project objects of WARN's key_units. Anchored on the build directory: the Arduino
# framework has its own main.cpp (FrameworkArduino/main.cpp.o), which must not count.
RE_KEYUNIT='^Compiling \.pio/build/[^/]+/(src/main|core/app_core/Executor|lib[0-9a-f]+/ui_lvgl/ui_shell|lib[0-9a-f]+/ckp_gen/TableCkpGenerator)\.cpp\.o[[:space:]]*$'
DIFFT=(test/exec16_ports.h test/test_app_executor_diff.cpp)
# rev 3b (plan 16 section 20.12). The one settings-module call that is wiring, not manager work:
# the port installation section 6.10 and E8.5 require. RE_MGR keeps its wide NvsStore net.
RE_MGR_OK='NvsStore::setPorts\('
RE_ENGCALL='\bgEngine\.[A-Za-z]+\('
# rev 3c (plan 16 section 20.13, G9 rulings)
RE_DSPSTATE='^static (bool +s_wave_drag_coalesce_off|lv_display_t\* s_disp|lv_indev_t\* s_indev|lv_color_t\* s_draw_buf|uint32_t s_draw_buf_px|uint32_t s_screen_w|uint32_t s_screen_h)\b'
RE_GPIOLIT='\b(pinMode|digitalWrite|digitalRead|analogRead|analogWrite|ledc[A-Za-z]+|attachInterrupt|detachInterrupt|gpio_(set_level|get_level|set_direction|reset_pin|config|set_pull_mode|isr_handler_add))\( *[0-9]+\b|\bGPIO_NUM_[0-9]+\b'
RE_EXECREAD='\bgExec\.[a-z_]+'
FW=${PIPELINE_OUT:-.pipeline}/firmware

# Lines that match outside // comments.
code_hits() {
  local re=$1; shift
  grep -rnHE "$re" "$@" "${SRC[@]}" 2>/dev/null |
    RE="$re" perl -ne '($f,$l,$t)=split(/:/,$_,3); $t=~s{//.*$}{}; print if $t=~/$ENV{RE}/'
}
all_hits() { local re=$1; shift; grep -rnHE "$re" "$@" "${SRC[@]}" 2>/dev/null; }
# stdin: lines. Prints those that still match RE_MGR once // comments and the allowed wiring
# call (RE_MGR_OK) are removed, so a line holding both an allowed and a manager call still counts.
mgr_hits() { RE="$RE_MGR" OK="$RE_MGR_OK" perl -ne '$t=$_; $t=~s{//.*$}{}; $t=~s/$ENV{OK}//g; print if $t=~/$ENV{RE}/'; }
count() { tee /dev/stderr | wc -l | sed 's/^/count=/'; } 2>&1
ui_files() { find $UI -type f \( -name '*.h' -o -name '*.cpp' \) ! -name 'serial_cli.*' | sort; }
# Code lines, comment-free, leading "static " and indentation removed, brace-only lines dropped.
norm() {
  sed -E 's://.*$::; s/^[[:space:]]+//; s/[[:space:]]+$//; s/^static //' |
    grep -v '^$' | grep -vE '^[][{}();,]*$'
}
ref_ui() { git show "$REF:$UI/ui_lvgl.cpp" 2>/dev/null; }
base_ui() { git show "$BASE:$UI/ui_lvgl.cpp"; }
# The panel, touch and LVGL bring-up blocks of ui_lvgl.cpp (stdin), in file order.
dsp_blocks() {
  local t; t=$(mktemp); cat > "$t"
  sed -n '/^static constexpr uint8_t  kTouchSda/,/^static constexpr bool kArcReverse/p' "$t"
  grep -E '^TAMC_GT911 touchController' "$t"
  for f in 'static void my_print' 'static uint32_t millis_cb' 'static void my_disp_flush' \
           'static void my_touchpad_read' 'static uint8_t pick_display_rotation() {' 'bool ui_init'; do
    F="$f" perl -ne 'BEGIN{$f=quotemeta($ENV{F})} $in=1 if /^$f/; print if $in; $in=0 if $in && /^}/' "$t"
  done
  rm -f "$t"
}
# The whole locked panel, touch and LVGL bring-up code, in file order (stdin: ui_lvgl.cpp of BASE,
# or the display adapter): the constants without kArcReverse, the GT911 object, the move-filter
# flag and the display state, the five callbacks whole, and the bring-up statements from
# gfx->begin() through lv_indev_set_display(). Comments, trailing blanks and empty lines removed;
# nothing else is normalised, so a changed number, flag, order or indentation is a difference.
locked_seq() {
  local t; t=$(mktemp); cat > "$t"
  {
    sed -n '/^static constexpr uint8_t  kTouchSda/,/^static constexpr uint16_t kTouchHeight/p' "$t"
    grep -E '^TAMC_GT911 touchController' "$t"
    grep -E "$RE_DSPSTATE" "$t"
    for f in 'static void my_print' 'static uint32_t millis_cb' 'static void my_disp_flush' \
             'static void my_touchpad_read' 'static uint8_t pick_display_rotation() {'; do
      F="$f" perl -ne 'BEGIN{$f=quotemeta($ENV{F})} $in=1 if /^$f/; print if $in; $in=0 if $in && /^}/' "$t"
    done
    sed -n '/^  if (!gfx->begin()) {/,/^  lv_indev_set_display(s_indev, s_disp);/p' "$t"
  } | sed -E 's://.*$::; s/[[:space:]]+$//' | grep -v '^[[:space:]]*$'
  rm -f "$t"
}
# String literals of println-style calls (they end in CR LF on the wire), one per line.
println_texts() { grep -ohE "$RE_PRINTLN" | sed -E 's/^[^"]*"//; s/"$//' | sort -u; }
new_ui() { { ui_files; [ -f $DSP ] && echo $DSP; } | xargs -r cat; }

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

id=${1:-list}
case "$id" in
  list) grep -oE '^  [A-Za-z0-9.]+\)' "$0" | tr -d ' )' | tr '\n' ' '; echo ;;

  # ---- ISR and build (every firmware barrier, after the loop D build) ----
  ISR.1) isr_code < lib/ckp_gen/TableCkpGenerator.cpp | diff - $ISRBASE/onAlarm.base.src | count ;;
  ISR.2) isr_listing $ELF | diff - $ISRBASE/onAlarm.base.dis | count ;;
  ISR.3) xtensa-esp-elf-nm -S $ELF | grep onAlarm ;;
  ISR.4) xtensa-esp-elf-size -A $ELF | grep -E '^\.iram0\.text ' ;;
  SIZE)  ls -l .pio/build/esp32-s3-n4r8/firmware.bin | awk '{print "image=" $5}'
         echo "ram and flash: read the LOOP D line of tools/run_pipeline.sh --firmware" ;;

  # ---- whole cycle: things that must not change ----
  K.1) git diff $BASE --numstat -- platformio.ini partitions_signalgen.csv boards/esp32-s3-n4r8.json include/lv_conf.h | count ;;
  K.2) git diff $BASE --numstat -- core/app_core/Dispatch.cpp core/app_core/Dispatch.h core/app_core/Text.cpp \
         core/app_core/Json.cpp lib/dsl lib/storage/PatternStorage.h lib/storage/PatternStorage.cpp \
         lib/wifi_link/wifi_link.cpp lib/wifi_link/cmd_dispatch.cpp lib/ui_lvgl/serial_cli.cpp \
         $(git ls-tree -r --name-only $BASE test/reference) test/app_golden.h test/test_dsl_lexer.cpp test/test_dsl_validator.cpp \
         test/test_dsl_compiler.cpp test/test_dsl_profile_parity.cpp | count ;;
  K.3) # the 27 pin-rule literals and the four signal pins of the board file (cycle 15 A3a.4)
       git diff $BASE -- boards/jc4827w543/board_jc4827w543.cpp | grep -E '^[-+][^-+]' |
         grep -vE '^[-+][[:space:]]*//' | count ;;
  K.4) git diff $BASE --numstat -- lib/ckp_gen/TableCkpGenerator.h lib/ckp_gen/SlotPeriod.h lib/ckp_gen/StallDetect.h ;;
  K.5) grep -c . test/native_tests.manifest | sed 's/^/manifest_lines=/'
       grep -vE '^#|^$' test/native_tests.manifest | cut -d'|' -f1 | tr -d ' ' | sort | tr '\n' ' '; echo ;;

  # ---- B1: contract gate ----
  C1.1) grep -nE 'display_diag_mm|uiRuntimeStart|uiRuntimePump|uiRuntimeLock|uiRuntimeUnlock|touchFineMoves|pixelAlloc|pixelFree' ports/board.h | count
        grep -cE 'lv_|lvgl' ports/board.h | sed 's/^/lvgl_names=/' ;;
  C1.2) for f in core/app_core/UiPolicy.h core/app_core/UiPolicy.cpp core/app_core/Saved.h core/app_core/Saved.cpp \
                 test/test_app_ui_policy.cpp test/test_app_saved.cpp; do
          [ -f "$f" ] && echo "present $f" || echo "ABSENT $f"; done | grep -c ABSENT | sed 's/^/count=/' ;;
  C1.3) grep -nE 'SelectSaved' core/app_core/Command.h | count ;;
  C1.4) grep -nE 'readSaved|readLive|readActiveTable' ports/AppBus.h | count ;;
  C1.5) grep -nE '^\s*109,' boards/jc4827w543/board_jc4827w543.cpp | count ;;
  C1.6) { grep -rnw 'virtual' core/ 2>/dev/null
          all_hits '#include *[<"](Arduino|freertos|esp_|lvgl|driver/|nvs|LittleFS)' core ports; } | count ;;

  # ---- B2: CUSTOM builder removed (R-1), warnings ----
  R2.1) code_hits "$RE_BUILDER" $UI | count ;;
  R2.2) code_hits "$RE_UIDSL" $UI | count ;;
  R2.3) xtensa-esp-elf-nm -C $ELF | grep -E "$RE_BUILDER_SYM" | count ;;
  R2.4) git diff $BASE --numstat -- $UI/ui_lvgl.cpp ;;
  R2.5) code_hits 'lv_tabview_add_tab' $UI | count ;;
  R2.6) code_hits 'LV_PART_[A-Z]+ *\| *LV_STATE_' $UI | count ;;
  R2.7) code_hits "$RE_KPOUT" $UI | count ;;
  R2.8) all_hits "$RE_STALE" $(ui_files) | count ;;
  DSP.0) # locked panel/touch/bring-up blocks still equal to BASE (B2 and B4: ui_lvgl.cpp exists)
         diff <(base_ui | dsp_blocks) <(dsp_blocks < $UI/ui_lvgl.cpp) | grep -E '^[<>]' | count ;;

  # ---- B3: bus side (saved list, live values, table copy), scratch lifetime ----
  B3.1) code_hits "$RE_SCRATCH" src | count ;;
  B3.2) code_hits 'readSaved|readLive|readActiveTable|setActiveTable|commitSaved' src/app_bus.cpp src/app_bus_owner.h | count ;;
  B3.3) code_hits 'SelectSaved' src | count ;;
  B3.4) code_hits 'publish_dsl_error|notesDslErrorFn|notesSetDslError|s_wl_dsl_error' src | count ;;

  # ---- B4: UI reads ports, SAVED category (still one file) ----
  U4.1) code_hits "$RE_HOOKS" $UI | count ;;
  U4.2) code_hits "$RE_USERTIER" $UI | count ;;
  U4.3) code_hits 'readSaved|SelectSaved|"SAVED"|readLive|readActiveTable' $UI | count ;;
  U4.4) all_hits "$RE_UIHDR" $(ui_files) | count ;;
  U4.5) code_hits 's_wave_table_seq *= *0' $UI | count ;;

  # ---- B5: split ----
  U5.1) for f in $UI/Registry.h $UI/Registry.cpp $UI/ui_shell.cpp $UI/ui_widgets.cpp $UI/ui_internal.h \
                 $UI/screens_base/screens_base.h $UI/screens_base/screens_base.cpp \
                 $UI/screens_base/screen_home.cpp $UI/screens_base/screen_advanced.cpp \
                 $UI/screens_base/screen_sweep.cpp $UI/screens_base/screen_wave.cpp \
                 $DSP src/ui_modules_base.cpp test/test_ui_registry.cpp; do
          [ -f "$f" ] && echo "present $f" || echo "ABSENT $f"; done
        [ -f $UI/ui_lvgl.cpp ] && echo "STILL $UI/ui_lvgl.cpp" ;;
  U5.2) code_hits "$RE_FRAMEWORK" $(ui_files) | count ;;
  U5.3) all_hits "$RE_PPCOND" $UI/screens_base $UI/Registry.h $UI/Registry.cpp | count ;;
  U5.3b) all_hits "$RE_PPCOND" $(ui_files) | count ;;
  U5.4) code_hits "$RE_PANEL" lib src core ports | count ;;
  U5.5) code_hits "$RE_SIZELIT" $UI | grep -v serial_cli | count ;;
  U5.6) all_hits "$RE_HASDISPLAY" lib src core ports boards | count ;;
  U5.7) ls src/ui_modules_*.cpp 2>/dev/null | count
        xtensa-esp-elf-nm -C $ELF | grep -cE ' T registerUiModules' | sed 's/^/symbols=/' ;;
  U5.8) # move check against REF (the B4 commit): code lines dropped from / added to the UI
        ref_ui | norm | sort > /tmp/c16.old.$$; new_ui | norm | sort > /tmp/c16.new.$$
        comm -23 /tmp/c16.old.$$ /tmp/c16.new.$$ > $REP/U5.8.dropped.txt
        comm -13 /tmp/c16.old.$$ /tmp/c16.new.$$ > $REP/U5.8.added.txt
        echo "dropped=$(wc -l < $REP/U5.8.dropped.txt) added=$(wc -l < $REP/U5.8.added.txt)"
        rm -f /tmp/c16.old.$$ /tmp/c16.new.$$ ;;
  U5.9) # the WHOLE locked block, in order: BASE ui_lvgl.cpp against the display adapter (rev 3c)
        diff <(base_ui | locked_seq) <(locked_seq < $DSP 2>/dev/null) > /tmp/c16.u59.$$
        grep -E '^[<>]' /tmp/c16.u59.$$
        echo "base_lines=$(base_ui | locked_seq | wc -l)"
        echo "dropped=$(grep -c '^<' /tmp/c16.u59.$$) added=$(grep -c '^>' /tmp/c16.u59.$$)"
        rm -f /tmp/c16.u59.$$
        # statements of uiRuntimeStart() outside the compared range (its signature, `return true;`, `}`)
        w=$(F='bool uiRuntimeStart() {' perl -ne 'BEGIN{$f=quotemeta($ENV{F})} $in=1 if /^$f/; print if $in; $in=0 if $in && /^}/' $DSP 2>/dev/null |
              sed -E 's://.*$::; s/[[:space:]]+$//' | grep -vc '^[[:space:]]*$')
        r=$(sed -n '/^  if (!gfx->begin()) {/,/^  lv_indev_set_display(s_indev, s_disp);/p' $DSP 2>/dev/null |
              sed -E 's://.*$::; s/[[:space:]]+$//' | grep -vc '^[[:space:]]*$')
        echo "start_wrapper_lines=$((w - r))" ;;
  U5.9a) # rev 2 measure, kept so that the B5 report can be reproduced: statements that name the panel or the touch only
        diff <(base_ui | sed -E 's://.*$::' | grep -E "$RE_PANELSEQ" | sed -E 's/^[[:space:]]+//; s/[[:space:]]+$//; s/^static //') \
             <(sed -E 's://.*$::' $DSP 2>/dev/null | grep -E "$RE_PANELSEQ" | sed -E 's/^[[:space:]]+//; s/[[:space:]]+$//; s/^static //') |
          grep -E '^[<>]' | count ;;
  U5.10) code_hits "$RE_UICB" src $UI | count ;;
  U5.11) all_hits '^[[:space:]]*#[[:space:]]*include' $(ui_files) | sed -E 's/.*include *[<"]([^>"]+)[>"].*/\1/' | sort -u |
           grep -vE '^(lvgl\.h|string\.h|stdio\.h|stdlib\.h|stdint\.h|stddef\.h|limits\.h|ctype\.h|app_core/[A-Za-z]+\.h|AppBus\.h|board\.h|PatternLibrary\.h|ui_lvgl\.h|ui_internal\.h|Registry\.h|screens_base/screens_base\.h|screens_base\.h)$' | count ;;
  U5.12) xtensa-esp-elf-nm -C $ELF | grep -E "$RE_EDITOR" | count ;;
  U5.13) all_hits '#include *[<"](freertos/|Arduino\.h)' $(ui_files) | count ;;
  U5.14) # only offered screens: nothing but Registry.* and the descriptor file sees the table or min_class
         code_hits "$RE_OFFERED" $UI/ui_shell.cpp $UI/ui_widgets.cpp $UI/ui_internal.h $(ls $UI/screens_base/screen_*.cpp 2>/dev/null) | count
         code_hits 'registryStart\(' $(ui_files | grep -v Registry) | wc -l | sed 's/^/starts=/'
         code_hits 'registryStart\(app::uiClassFor\(' $(ui_files | grep -v Registry) | wc -l | sed 's/^/starts_from_caps=/' ;;

  U5.15) # the shell reaches screens only through descriptors; ADVANCED lists only offered pages
         { code_hits 'build_(home|advanced)_tab|open_(sweep|wave)_panel' $UI/ui_shell.cpp
           code_hits 'open_(sweep|wave)_panel|on_adv_row_(sweep|wave)|build_home_tab' $UI/screens_base/screen_advanced.cpp; } | wc -l | sed 's/^/direct=/'
         code_hits 'offeredAt\(' $UI/ui_shell.cpp | wc -l | sed 's/^/offeredAt_shell=/'
         code_hits 'offeredAt\(' $UI/screens_base/screen_advanced.cpp | wc -l | sed 's/^/offeredAt_adv=/' ;;

  # ---- B6 / B7: executor in core ----
  E6.1) for f in core/app_core/Engine.h core/app_core/Executor.h core/app_core/Executor.cpp ports/IPulseEngine.h ports/IClock.h \
                 lib/app_exec/ExecBind.h lib/app_exec/ExecBind.cpp lib/app_exec/ExecLog.h lib/app_exec/ExecLog.cpp \
                 lib/app_exec/PatternDir.h lib/app_exec/PatternDir.cpp lib/app_exec/TelHooks.h lib/app_exec/TelHooks.cpp \
                 test/test_app_executor.cpp test/test_app_executor_diff.cpp test/test_exec_log.cpp test/test_exec_bind.cpp \
                 test/test_exec_patterns.cpp test/test_tel_hooks.cpp test/test_ref16_harness.cpp test/exec16_ports.h \
                 test/reference/frozen16/manager.inc test/reference/frozen16/boot.inc; do
          [ -f "$f" ] && echo "present $f" || echo "ABSENT $f"; done | grep -c ABSENT | sed 's/^/count=/' ;;
  E6.3) # the frozen manager and boot block equal those of REF (the B5 commit), byte for byte
        git show "$REF:src/main.cpp" 2>/dev/null |
          sed -n '/^static const char\* genErrorString/,/^\/\/ Cycle 7 — WiFi link telemetry hooks/p' |
          cmp - test/reference/frozen16/manager.inc 2>&1 | count
        git show "$REF:src/main.cpp" 2>/dev/null |
          sed -n '/^  \/\/ ---- Restore last applied pattern from NVS ----/,/^  \/\/ ---- Serial CLI ----/p' |
          cmp - test/reference/frozen16/boot.inc 2>&1 | count ;;

  # ---- B8: main.cpp is wiring ----
  E8.1) code_hits "$RE_MGR" src/main.cpp | mgr_hits | count
        wc -l < src/main.cpp | sed 's/^/main_lines=/' ;;
  E8.2) # log format strings: REF manager against the executor log and the wiring
        diff <(git show "$REF:src/main.cpp" | grep -oE "$RE_LOGFMT" | sort -u) \
             <(cat lib/app_exec/*.cpp src/*.cpp 2>/dev/null | grep -oE "$RE_LOGFMT" | sort -u) | grep -E '^[<>]' | count ;;
  E8.3) code_hits "$RE_GENCLOCK" lib/ckp_gen | count
        code_hits "$RE_SERIAL" lib/storage | wc -l | sed 's/^/storage_serial=/'
        code_hits "$RE_SERIAL" src/main.cpp | wc -l | sed 's/^/main_serial=/' ;;
  E8.4) code_hits 'app_bus_owner::|ui_update_|ui_show_error' lib/app_exec core | count ;;
  E8.5) # ports are installed before their first user in setup()
        grep -nE 'setLog\(|setClock\(|setPorts\(|littleFsSetLog\(' src/main.cpp | tail -1 | cut -d: -f1 | sed 's/^/last_port_setup_line=/'
        grep -nE 'initLittleFS\(|NvsStore::begin\(|\.begin\(pins' src/main.cpp | head -1 | cut -d: -f1 | sed 's/^/first_user_line=/' ;;
  E8.6) code_hits "$RE_CTRL" src/exec_ports_esp.cpp | count ;;
  E8.7) # every println text of REF (storage and main) is still written, followed by CR LF
        { git show "$REF:lib/storage/NvsStore.cpp"; git show "$REF:lib/storage/LittleFSInit.cpp"; git show "$REF:src/main.cpp"; } |
          println_texts > /tmp/c16.pl.$$
        while IFS= read -r t; do
          grep -rqF -- "\"$t\\r\\n\"" lib/storage src lib/app_exec 2>/dev/null || echo "MISSING $t"
        done < /tmp/c16.pl.$$ | count
        rm -f /tmp/c16.pl.$$ ;;

  # ---- rev 3 (plan 16 section 20): B7 rows, the loop D warning measure, the first commit ----
  E7.1) # the differential test holds no test-local copy of the pattern directory or the log formatter
        { for f in "${DIFFT[@]}"; do [ -f "$f" ] || echo "ABSENT $f"; done
          code_hits "$RE_SEAM" "${DIFFT[@]}"; } | count ;;
  E7.2) # ... it is bound to the real lib/app_exec code, and its manifest line links that code
        code_hits "$RE_REALBIND" "${DIFFT[@]}" | grep -oE "$RE_REALBIND" | sort -u | count
        m=$(grep -E '^test_app_executor_diff[[:space:]]*\|' test/native_tests.manifest)
        n=0
        for f in core/app_core/Executor.cpp lib/app_exec/ExecBind.cpp lib/app_exec/ExecLog.cpp lib/app_exec/PatternDir.cpp \
                 lib/patterns/PatternLibrary.cpp lib/dsl/Compiler.cpp; do
          printf '%s\n' "$m" | grep -qF -- "$f" && n=$((n+1)); done
        echo "diff_sources=$n"
        echo "diff_args=$(printf '%s\n' "$m" | awk -F'|' '{gsub(/^[ \t]+|[ \t]+$/, "", $4); print $4}')"
        grep -E '^test_app_executor_diff ' "${PIPELINE_OUT:-.pipeline}/logic/summary.txt" 2>/dev/null | sed -E 's/.* last=/last_run: /' ;;
  E7.3) find test/pending -type f 2>/dev/null | count ;;
  E7.4) # log format strings of the frozen manager and boot text against lib/app_exec (sets)
        diff <(cat test/reference/frozen16/manager.inc test/reference/frozen16/boot.inc | grep -oE "$RE_LOGFMT" | sort -u) \
             <(cat lib/app_exec/*.cpp 2>/dev/null | grep -oE "$RE_LOGFMT" | sort -u) | grep -E '^[<>]' | count ;;
  WARN) # the 0-warning measure of loop D. Valid only after PIPELINE_CLEAN=1 tools/run_pipeline.sh --firmware:
        # an incremental build prints warnings only for the units it recompiles (compiled_units shows which case).
        log=$(ls -t "$FW"/esp32-s3-n4r8.build*.log 2>/dev/null | head -1)
        if [ -z "$log" ]; then echo "NO-LOG $FW"; else
          grep -F 'warning:' "$log" | grep -vE "$RE_THIRDPARTY" | sed 's/^/PROJECT /'
          grep -F 'warning:' "$log" | grep -E "$RE_THIRDPARTY" | sed 's/^/THIRD-PARTY /' | head -20
          grep -E '^warnings=' "$FW/esp32-s3-n4r8.size.txt" 2>/dev/null || echo "warnings=MISSING"
          echo "log_warning_lines=$(grep -cF 'warning:' "$log")"
          echo "project_warnings=$(grep -F 'warning:' "$log" | grep -vcE "$RE_THIRDPARTY")"
          echo "compiled_units=$(grep -cE "$RE_COMPILED" "$log")"
          echo "key_units=$(grep -cE "$RE_KEYUNIT" "$log")"
          if [ "$log" -nt "$ELF" ] || [ ! "$ELF" -nt "$log" ]; then echo "log_matches_elf=yes"; else echo "log_matches_elf=no"; fi
        fi ;;
  E8.8) # the first state commit of setup(): bus, execLoad, manager task, execBoot - once each, in this order
        for k in 'app_bus_owner::begin\(' 'execLoad\(' 'xTaskCreatePinnedToCore\(' 'execBoot\('; do
          echo "$(code_hits "$k" src/main.cpp | wc -l) $(code_hits "$k" src/main.cpp | head -1 | cut -d: -f2)"
        done | awk '{c=c $1 " "; l=l ($2==""?0:$2) " "} END{print "calls=" c; print "lines=" l}' ;;
  E8.9) # direct reads of the engine port and of the executor's state in the wiring (plan 16 section 20.12):
        # only the five first values handed to the UI at the end of setup()
        code_hits "$RE_ENGCALL" src/main.cpp | count
        code_hits "$RE_EXECREAD" src/main.cpp | wc -l | sed 's/^/exec_field_lines=/' ;;
  E8.10) # the manager task runs the executor only after setup() has finished execBoot (plan 16 section 20.13, G9-3)
         for k in 'ulTaskNotifyTake\(' 'app_bus_owner::receive\(' 'execBoot\(' 'xTaskNotifyGive\('; do
           echo "$(code_hits "$k" src/main.cpp | wc -l) $(code_hits "$k" src/main.cpp | head -1 | cut -d: -f2)"
         done | awk '{c=c $1 " "; l=l ($2==""?0:$2) " "} END{print "calls=" c; print "lines=" l}' ;;
  G.1) # a GPIO number written as a literal outside boards/ (plan 16 section 20.13, G9-4). Limit: a pin held in a
       # named constant is not seen; the rule itself is AGENTS.md section 2.
       code_hits "$RE_GPIOLIT" src lib core ports | count ;;

  selftest)
    t=$(mktemp -d); pass=0; fail=0
    ctl() { # ctl <name> <regex> <line that must match>
      if printf '%s\n' "$3" | grep -qE "$2"; then echo "PASS $1"; pass=$((pass+1)); else echo "FAIL $1"; fail=$((fail+1)); fi; }
    ctl RE_BUILDER     "$RE_BUILDER"     '  cb_free_canvas();'
    ctl RE_BUILDER2    "$RE_BUILDER"     '  tab_custom = lv_tabview_add_tab(tabview, "CUSTOM");'
    ctl RE_BUILDER_SYM "$RE_BUILDER_SYM" '4200abcd t cb_render_step3()'
    ctl RE_UIDSL       "$RE_UIDSL"       '  c.type = app::CmdType::LoadDsl;'
    ctl RE_HOOKS       "$RE_HOOKS"       '__attribute__((weak)) uint16_t ui_get_edge_counter() { return 0; }'
    ctl RE_USERTIER    "$RE_USERTIER"    '  const PatternRef* p = PatternLibrary::userByIndex(i);'
    ctl RE_UIHDR       "$RE_UIHDR"       '#include "Sweep.h"'
    ctl RE_FRAMEWORK   "$RE_FRAMEWORK"   '  const uint32_t now_ms = millis();'
    ctl RE_FRAMEWORK2  "$RE_FRAMEWORK"   '#include <Arduino_GFX_Library.h>'
    ctl RE_FRAMEWORK3  "$RE_FRAMEWORK"   'static portMUX_TYPE s_ui_mux = portMUX_INITIALIZER_UNLOCKED;'
    ctl RE_FRAMEWORK4  "$RE_FRAMEWORK"   '  taskENTER_CRITICAL(&m);'
    ctl RE_FRAMEWORK5  "$RE_FRAMEWORK"   '  vTaskDelay(pdMS_TO_TICKS(10));'
    ctl RE_FRAMEWORK6  "$RE_FRAMEWORK"   'static void IRAM_ATTR f() { x = xTaskGetTickCount(); }'
    ctl RE_BUILDER3    "$RE_BUILDER"     'static int s_cb_prev_step = -1;'
    ctl RE_BUILDER4    "$RE_BUILDER"     'struct CbParams {'
    ctl RE_KPOUT       "$RE_KPOUT"       '                           int digit_count, int32_t* out) {'
    ctl RE_STALE       "$RE_STALE"       '// 3-tab navigation (Cycle 6.a D1). HOME = index 0 (default),'
    ctl RE_OFFERED     "$RE_OFFERED"     '  if (d->min_class <= c) add_row(d);'
    ctl RE_PRINTLN     "$RE_PRINTLN"     '            Serial.println("[NVS] flash needs erase; reformatting");'
    ctl RE_MGR3        "$RE_MGR"         'static uint16_t    wlEdgeCounter()      { return gGen.getEdgeCounter(); }'
    ctl RE_PPCOND      "$RE_PPCOND"      '#if defined(SIGGEN_HAS_DISPLAY)'
    ctl RE_PANEL       "$RE_PANEL"       '  gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t*)px_map, w, h);'
    ctl RE_PANELSEQ    "$RE_PANELSEQ"    '  touchController.setRotation(kTouchRotation);'
    ctl RE_SIZELIT     "$RE_SIZELIT"     'static constexpr int SCREEN_W = 480;'
    ctl RE_UICB        "$RE_UICB"        'static void on_ui_rpm(uint32_t rpm) {'
    ctl RE_SCRATCH     "$RE_SCRATCH"     '      cleanupScratchDsl();'
    ctl RE_EDITOR      "$RE_EDITOR"      '42001234 T ui_editor_register()'
    ctl RE_MGR         "$RE_MGR"         '      case app::CmdType::SetRpm: {'
    ctl RE_MGR2        "$RE_MGR"         '        const GenError err = gGen.setRpmR(clamped);'
    # RE_MGR must not match the boot wiring that stays in main.cpp
    if printf '%s\n' '  const bool genOk = gGen.begin(pins.ckp_out, pins.cam1_out, pins.cam2_out);' | grep -qE "$RE_MGR"; then
      echo "FAIL RE_MGR_boot"; fail=$((fail+1)); else echo "PASS RE_MGR_boot"; pass=$((pass+1)); fi
    # RE_FRAMEWORK must not match plain LVGL or C code
    if printf '%s\n' '  lv_obj_set_size(kb_filter, w, 116); const uint32_t t = lv_tick_get();' | grep -qE "$RE_FRAMEWORK"; then
      echo "FAIL RE_FRAMEWORK_neg"; fail=$((fail+1)); else echo "PASS RE_FRAMEWORK_neg"; pass=$((pass+1)); fi
    ctl RE_GENCLOCK    "$RE_GENCLOCK"    '    _cycle_start_us = (uint32_t)micros();'
    ctl RE_SERIAL      "$RE_SERIAL"      '        Serial.printf("[NVS] commit failed (%s): 0x%x\n", tag, (unsigned)e);'
    ctl RE_LOGFMT      "$RE_LOGFMT"      '      Serial.printf("[gen] STALL-END n=%lu cause=%s\n", (unsigned long)h.stall_count, cause);'
    # rev 3
    ctl RE_SEAM        "$RE_SEAM"        '  (void)PatternLibrary::registerUserPattern(key, captured);'
    ctl RE_SEAM2       "$RE_SEAM"        '    case app::LogId::StallEnd: n = snprintf(b, sizeof b, "[gen] STALL-END n=%lu cause=%s\n", (unsigned long)a.u0, a.text);'
    ctl RE_SEAM3       "$RE_SEAM"        '  snprintf(keys[idx], sizeof keys[0], "captured_%lu", (unsigned long)w16::millisRead());'
    # RE_SEAM must not match the test-local bus around the real fill
    if printf '%s\n' '  app::savedInit(&l); app::savedBegin(&l); app_exec::fillSavedThunk(&l, &a); w16::ownSaved(l);' | grep -qE "$RE_SEAM"; then
      echo "FAIL RE_SEAM_neg"; fail=$((fail+1)); else echo "PASS RE_SEAM_neg"; pass=$((pass+1)); fi
    ctl RE_REALBIND    "$RE_REALBIND"    '  p.log = app_exec::execLogOps(&sink);'
    ctl RE_THIRDPARTY  "$RE_THIRDPARTY"  '.pio/libdeps/esp32-s3-n4r8/lvgl/src/core/lv_obj.c:10:3: warning: unused variable'
    if printf '%s\n' 'lib/ui_lvgl/ui_shell.cpp:120:14: warning: unused variable' | grep -qE "$RE_THIRDPARTY"; then
      echo "FAIL RE_THIRDPARTY_neg"; fail=$((fail+1)); else echo "PASS RE_THIRDPARTY_neg"; pass=$((pass+1)); fi
    ctl RE_COMPILED    "$RE_COMPILED"    'Compiling .pio/build/esp32-s3-n4r8/src/main.cpp.o'
    ctl RE_KEYUNIT     "$RE_KEYUNIT"     'Compiling .pio/build/esp32-s3-n4r8/src/main.cpp.o'
    ctl RE_KEYUNIT2    "$RE_KEYUNIT"     'Compiling .pio/build/esp32-s3-n4r8/core/app_core/Executor.cpp.o'
    ctl RE_KEYUNIT3    "$RE_KEYUNIT"     'Compiling .pio/build/esp32-s3-n4r8/lib139/ui_lvgl/ui_shell.cpp.o'
    ctl RE_KEYUNIT4    "$RE_KEYUNIT"     'Compiling .pio/build/esp32-s3-n4r8/lib880/ckp_gen/TableCkpGenerator.cpp.o'
    # RE_KEYUNIT must not count the Arduino framework's own main.cpp
    if printf '%s\n' 'Compiling .pio/build/esp32-s3-n4r8/FrameworkArduino/main.cpp.o' | grep -qE "$RE_KEYUNIT"; then
      echo "FAIL RE_KEYUNIT_neg"; fail=$((fail+1)); else echo "PASS RE_KEYUNIT_neg"; pass=$((pass+1)); fi
    # rev 3b: E8.1 does not count the port installation, and still counts every settings write
    n=$(printf '%s\n' 'src/main.cpp:130:  NvsStore::setPorts(&gLog, &gClock);   // [NVS] lines, RPM debounce clock' | mgr_hits | wc -l)
    [ "$n" = 0 ] && { echo "PASS RE_MGR_ports_neg"; pass=$((pass+1)); } || { echo "FAIL RE_MGR_ports_neg ($n)"; fail=$((fail+1)); }
    n=$(printf '%s\n' 'src/main.cpp:600:          (void)NvsStore::setPatternKey(key);' | mgr_hits | wc -l)
    [ "$n" = 1 ] && { echo "PASS RE_MGR_setter"; pass=$((pass+1)); } || { echo "FAIL RE_MGR_setter ($n)"; fail=$((fail+1)); }
    n=$(printf '%s\n' 'src/main.cpp:131:  NvsStore::setPorts(&gLog, &gClock); NvsStore::saveAll(s);' | mgr_hits | wc -l)
    [ "$n" = 1 ] && { echo "PASS RE_MGR_ports_mixed"; pass=$((pass+1)); } || { echo "FAIL RE_MGR_ports_mixed ($n)"; fail=$((fail+1)); }
    ctl RE_ENGCALL     "$RE_ENGCALL"     '                     gEngine.invert());'
    if printf '%s\n' '  app_exec::engineOps(&gEngine),' | grep -qE "$RE_ENGCALL"; then
      echo "FAIL RE_ENGCALL_neg"; fail=$((fail+1)); else echo "PASS RE_ENGCALL_neg"; pass=$((pass+1)); fi
    ctl RE_EXECREAD    "$RE_EXECREAD"    '  ui_update_rpm(gExec.cfg_rpm);'
    if printf '%s\n' '  app::execLoad(&gExec, gPorts, loaded);' | grep -qE "$RE_EXECREAD"; then
      echo "FAIL RE_EXECREAD_neg"; fail=$((fail+1)); else echo "PASS RE_EXECREAD_neg"; pass=$((pass+1)); fi
    # rev 3c: U5.9 compares the whole locked block. Each mutation of the BASE text must show; a
    # change outside the block must not.
    lk() { # lk <name> <expected: some|none> <sed -E script applied to the BASE file>
      local n; n=$(diff <(base_ui | locked_seq) <(base_ui | sed -E "$3" | locked_seq) | grep -cE '^[<>]')
      if { [ "$2" = some ] && [ "$n" -gt 0 ]; } || { [ "$2" = none ] && [ "$n" -eq 0 ]; }; then
        echo "PASS $1"; pass=$((pass+1)); else echo "FAIL $1 ($n)"; fail=$((fail+1)); fi; }
    n=$(base_ui | locked_seq | wc -l)
    [ "$n" -ge 100 ] && { echo "PASS LOCK_extract ($n lines)"; pass=$((pass+1)); } || { echo "FAIL LOCK_extract ($n)"; fail=$((fail+1)); }
    lk LOCK_identity   none 's/^$//'
    lk LOCK_filter_ms  some 's/\(now_ms - last_ms\) < 50/(now_ms - last_ms) < 60/'
    lk LOCK_filter_px  some 's/\(dx \* dx \+ dy \* dy\) < 9/(dx * dx + dy * dy) < 16/'
    lk LOCK_rows       some 's/\{40, 20, 10, 5\}/{40, 20, 10}/'
    lk LOCK_heapcaps   some 's/MALLOC_CAP_INTERNAL \| MALLOC_CAP_8BIT/MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT/'
    lk LOCK_rendermode some 's/LV_DISPLAY_RENDER_MODE_PARTIAL/LV_DISPLAY_RENDER_MODE_FULL/'
    lk LOCK_tick       some '/^  lv_tick_set_cb\(millis_cb\);/d'
    lk LOCK_lvinit     some '/^  lv_init\(\);/d'
    lk LOCK_display    some 's/lv_display_create\(s_screen_w, s_screen_h\)/lv_display_create(s_screen_h, s_screen_w)/'
    lk LOCK_indev      some 's/LV_INDEV_TYPE_POINTER/LV_INDEV_TYPE_ENCODER/'
    lk LOCK_state      some 's/^static uint32_t s_screen_w = 480;/static uint32_t s_screen_w = 320;/'
    lk LOCK_rotation   some 's/kTouchRotation = ROTATION_INVERTED/kTouchRotation = ROTATION_NORMAL/'
    lk LOCK_outside    none 's/^static constexpr bool kArcReverse = false;/static constexpr bool kArcReverse = true;/; s/^  init_styles\(\);/  init_styles2();/'
    ctl RE_GPIOLIT     "$RE_GPIOLIT"     '  pinMode(21, OUTPUT);'
    ctl RE_GPIOLIT2    "$RE_GPIOLIT"     '  gpio_set_level(GPIO_NUM_4, 1);'
    if printf '%s\n' '  pinMode(GFX_BL, OUTPUT); gpio_set_level((gpio_num_t)pins.ckp_out, 1);' | grep -qE "$RE_GPIOLIT"; then
      echo "FAIL RE_GPIOLIT_neg"; fail=$((fail+1)); else echo "PASS RE_GPIOLIT_neg"; pass=$((pass+1)); fi
    # norm(): a moved line with and without "static" must compare equal
    a=$(printf '  static void on_wave_tick(lv_timer_t* t) {  // x\n' | norm)
    b=$(printf 'void on_wave_tick(lv_timer_t* t) {\n' | norm)
    [ "$a" = "$b" ] && { echo "PASS norm"; pass=$((pass+1)); } || { echo "FAIL norm"; fail=$((fail+1)); }
    # code_hits(): a match inside a // comment is not a hit
    printf '// cb_free_canvas();\nint x; // tab_custom\n  cb_free_canvas();\n' > "$t/a.cpp"
    n=$(code_hits "$RE_BUILDER" "$t" | wc -l)
    [ "$n" = 1 ] && { echo "PASS code_hits"; pass=$((pass+1)); } || { echo "FAIL code_hits ($n)"; fail=$((fail+1)); }
    rm -rf "$t"; echo "selftest pass=$pass fail=$fail" ;;

  *) echo "unknown id: $id" >&2; exit 2 ;;
esac
