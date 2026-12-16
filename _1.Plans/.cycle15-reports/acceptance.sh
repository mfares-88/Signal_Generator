#!/usr/bin/env bash
# Cycle 15 acceptance checks (plan 15 rev 2, section 8). The commands live here so that
# nothing is copied out of a markdown table (refuter finding removal F3).
#
#   acceptance.sh <ID> [args]   run one check; prints its output lines, then "count=<n>"
#   acceptance.sh selftest      positive control: every pattern must match its seeded line
#   acceptance.sh list          print the IDs
#
# A check never decides PASS/FAIL itself: the expected output is stated in the plan.
# BASE is the baseline commit; REF is the commit of the previous barrier where one is needed.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
BASE=1659031
REP=_1.Plans/.cycle15-reports
ELF=.pio/build/esp32-s3-n4r8/firmware.elf
export PATH="$HOME/.platformio/packages/toolchain-xtensa-esp-elf/bin:$PATH"

RE_FRAMEWORK='#include *[<"](Arduino|freertos|esp_|lvgl|driver/|nvs|LittleFS)'
RE_OLDBUS='gCtrlQ|xQueueSend|CtrlMsg|MSG_[A-Z_]+|ctrl_msg\.h|NvsStore|PatternStorage::(load|delete|save)|\bg_(rpm|pattern_key|sweep_|invert_mask|dsl_error)'
RE_GLOBALS='\bg_(rpm|pattern_key|invert_mask|sweep_low_rpm|sweep_high_rpm|sweep_mode|sweep_interval_us|dsl_error|loopback_error)\b|gCtrlQ|MSG_[A-Z_]+|CtrlMsg|ctrl_msg\.h|loadAllToGlobals|saveAllFromGlobals'
RE_ADAPTER_CALLS='PatternStorage::|NvsStore::|LittleFS|sweepSet|sweepInit|sweepSetBaseRpm|gGen\.'
RE_PARSE='strcmp|sscanf|strtol|toupper'
RE_PINDEF='#define +PIN_|isValidEsp32S3OutputPin'
RE_PINLIT='#define +[A-Z0-9_]*PIN[A-Z0-9_]* +[0-9]+|GPIO_NUM_[0-9]+|\b[A-Za-z_]*([Pp]in|PIN|[Gg]pio|GPIO)[A-Za-z0-9_]* *(=|\{) *[0-9]+\b|\b(begin|captureStart|pinMode|digitalWrite|digitalRead|gpio_set_level|gpio_set_direction|gpio_reset_pin)\( *[0-9]+ *[,)]'
RE_EXTERN='^[[:space:]]*extern\b'
RE_OLDDIR='sweep_compression|SweepCompression'

SRC=(--include='*.h' --include='*.cpp')

# Lines that match outside // comments.
code_hits() {
  local re=$1; shift
  grep -rnE "$re" "$@" "${SRC[@]}" 2>/dev/null |
    RE="$re" perl -ne '($f,$l,$t)=split(/:/,$_,3); $t=~s{//.*$}{}; print if $t=~/$ENV{RE}/'
}
all_hits() { local re=$1; shift; grep -rnE "$re" "$@" "${SRC[@]}" 2>/dev/null; }
count() { tee /dev/stderr | wc -l | sed 's/^/count=/'; } 2>&1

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

id=${1:-list}; shift || true
case "$id" in
  list) grep -oE '^  [A-Za-z0-9.]+\)' "$0" | tr -d ' )' | tr '\n' ' '; echo ;;

  # ---- ISR (every firmware barrier) ----
  ISR.1) isr_code < lib/ckp_gen/TableCkpGenerator.cpp | diff - $REP/onAlarm.base.src | count ;;
  ISR.2) isr_listing $ELF | diff - $REP/onAlarm.base.dis | count ;;
  ISR.3) xtensa-esp-elf-nm -S $ELF | grep onAlarm ;;
  ISR.4) xtensa-esp-elf-size -A $ELF | grep -E '^\.iram0\.text ' ;;

  # ---- B1 / B2 ----
  A1.3) git diff $BASE -- test/check_core_purity.py | grep -E '^[-+][^-+]' | count ;;
  A1.6) { grep -rnw 'virtual' core/ 2>/dev/null; all_hits "$RE_FRAMEWORK" core ports; } | count ;;
  A1.8) for f in lib/ui_lvgl/serial_cli.cpp lib/wifi_link/cmd_dispatch.cpp lib/ui_lvgl/ctrl_msg.h \
                 lib/ui_lvgl/serial_cli.h lib/wifi_link/cmd_dispatch.h; do
          git show $BASE:$f | cmp - "test/reference/frozen/$(basename $f)" || echo "DIFF $f"
        done
        git show $BASE:lib/ckp_gen/TableCkpGenerator.cpp | sed -n '35,93p' |
          cmp - test/reference/frozen/pin_rules_1659031.inc || echo "DIFF pin_rules"
        ;;
  A2.4) git diff $BASE --stat -- lib src ;;
  A2.5) git diff $BASE -- lib/ckp_gen/TableCkpGenerator.h | grep -E '^[-+][^-+]' |
          grep -vE '^[-+][[:space:]]*//' | count ;;
  A2.6) git diff $BASE --numstat -- platformio.ini
        git diff $BASE -- platformio.ini | grep -E '^[-+][^-+]' ;;
  A2.7) grep -nE '12\.5' tools/capture/README.md tools/capture/pico_capture.py | count
        git diff $BASE --numstat -- tools/capture/pico_capture.py ;;

  # ---- B3a ----
  A3a.1) git diff "${1:?REF}" -- platformio.ini | grep -E '^[-+][^-+]' ;;
  A3a.4) sed -n '/BEGIN pin rules/,/END pin rules/p' boards/jc4827w543/board_jc4827w543.cpp |
           grep -vE 'BEGIN pin rules|END pin rules' | sed -E 's://.*$::; s/"[^"]*"//g' |
           grep -oE '\b[0-9]+\b' | tr '\n' ' '; echo ;;
  A3a.4base) git show $BASE:lib/ckp_gen/TableCkpGenerator.cpp | sed -n '35,93p' |
           sed -E 's://.*$::; s/"[^"]*"//g' | grep -oE '\b[0-9]+\b' | tr '\n' ' '; echo ;;
  A3a.5) grep -nE 'ckp_out|cam1_out|cam2_out|capture_in|\{ *17 *, *9 *, *14 *, *18 *\}' \
           boards/jc4827w543/board_jc4827w543.cpp ;;
  A3a.6) all_hits "$RE_PINDEF" src lib | count ;;
  A3a.7) grep -n 'Serial' lib/ckp_gen/*.cpp lib/ckp_gen/*.h | count ;;
  A3a.8) # format strings of the generator: baseline list vs new sources (pin lines rebuilt)
        git show $BASE:lib/ckp_gen/TableCkpGenerator.cpp | grep -oE '"\[gen\][^"]*"' | sort > /tmp/c15.gen.base
        { grep -ohE '"\[gen\][^"]*"' lib/ckp_gen/*.cpp | grep -v '"\[gen\] pin %d %s\\n"'
          sed -n '/BEGIN pin rules/,/END pin rules/p' boards/jc4827w543/board_jc4827w543.cpp |
            grep -oE '"[^"]+"' | sed -E 's/^"(.*)"$/"[gen] pin %d \1\\n"/'
        } | sort > /tmp/c15.gen.new
        diff /tmp/c15.gen.base /tmp/c15.gen.new | count ;;
  A3a.9) grep -nE 'lastError\(\)' src/main.cpp lib/sweep*/*.cpp | count ;;
  A3a.11) # pin literals outside boards/ (I5). Known exceptions are printed, not hidden.
        # Two named false positives are filtered here, in the open: a baud rate and a DSL bit mask.
        all_hits "$RE_PINLIT" src lib core ports |
          grep -vE 'Serial\.begin\(921600\)|lib/dsl/Validator\.cpp:[0-9]+: *uint8_t pin_seen_mask = 0;' | count ;;

  # ---- B3b ----
  A3b.1) ls lib/sweep_compression 2>&1 | head -1; ls lib/storage lib/sweep ;;
  A3b.2) git diff -M "${1:?REF}" --stat -- lib/storage lib/sweep lib/sweep_compression ;;
  A3b.6) grep -nE '^[a-z].* app_bus::(submit|call|textAlloc|textFree|readState|readNotes)\(' src/*.cpp | count ;;

  # ---- B4 ----
  A4.1) all_hits "$RE_OLDBUS" lib/ui_lvgl/serial_cli.cpp lib/ui_lvgl/serial_cli.h \
          lib/wifi_link/cmd_dispatch.cpp lib/wifi_link/cmd_dispatch.h lib/ui_lvgl/ui_lvgl.cpp lib/app_host | count ;;
  A4.2) grep -cE "$RE_PARSE" lib/ui_lvgl/serial_cli.cpp lib/wifi_link/cmd_dispatch.cpp ;;
  A4.3) wc -l lib/ui_lvgl/serial_cli.cpp lib/wifi_link/cmd_dispatch.cpp ;;
  A4.8) xtensa-esp-elf-nm -S $ELF | grep -E 'dispatch_text|legacy_opcode' | count ;;

  # ---- B6 ----
  A6.1) all_hits "$RE_EXTERN" src lib | grep -v 'extern "C"' | count ;;
  A6.2) all_hits "$RE_GLOBALS" src lib | count ;;
  A6.3) code_hits "$RE_ADAPTER_CALLS" lib/ui_lvgl lib/wifi_link lib/app_host | count ;;
  A6.3b) code_hits 'sweepCurrentRpm' lib/ui_lvgl lib/wifi_link lib/app_host | count ;;
  A6.4) ls lib/ui_lvgl/ctrl_msg.h lib/sweep/SweepCompression.h 2>&1 ;;
  A6.5) grep -n 'portENTER_CRITICAL' src/*.cpp | count ;;
  A6.8) git show $BASE:src/main.cpp | grep -oE '"[^"]*\\n"' | sort > /tmp/c15.main.base
        grep -ohE '"[^"]*\\n"' src/*.cpp | sort > /tmp/c15.main.new
        diff /tmp/c15.main.base /tmp/c15.main.new | count ;;
  A6.9) git show $BASE:lib/sweep_compression/NvsStore.cpp | grep -c 'NVS\] loaded: key='
        grep -c "\[NVS\] loaded: key='%s' rpm=%u inv=0x%02x sweep=(%u,%u,m=%u,%u)" lib/storage/NvsStore.cpp ;;
  A6.10) # tel key: the hook returns storage that outlives the call
        sed -n '/wlActivePatternKey()/,/^}/p' src/main.cpp ;;
  A6.11) # every Settings field has a writer in the manager (races 5)
        grep -nE 'settings\.(rpm|pattern_key|invert_mask|sweep_low_rpm|sweep_high_rpm|sweep_mode|sweep_interval_us) *=|settings\.pattern_key *,' src/main.cpp | count ;;
  A6.12) grep -rnE 'app_bus::call\(' src lib "${SRC[@]}" | count ;;

  # ---- G8 ----
  A8.1) grep -rnE "$RE_OLDDIR" src lib core ports boards test tools _0.Overview-Diagram platformio.ini \
          --include='*.h' --include='*.cpp' --include='*.py' --include='*.md' --include='*.ini' \
          --include='*.manifest' --include='*.sh' 2>/dev/null | count ;;

  selftest)
    rc=0
    t() { if printf '%s\n' "$2" | grep -qE "$1"; then echo "PASS $3"; else echo "FAIL $3"; rc=1; fi; }
    n() { if printf '%s\n' "$2" | grep -qE "$1"; then echo "FAIL $3 (matched)"; rc=1; else echo "PASS $3"; fi; }
    t "$RE_FRAMEWORK" '#include <Arduino.h>' framework-arduino
    t "$RE_FRAMEWORK" '#include "freertos/FreeRTOS.h"' framework-freertos
    n "$RE_FRAMEWORK" '#include <stdint.h>' framework-negative
    t "$RE_OLDBUS" '  if (gCtrlQ) (void)xQueueSend(gCtrlQ, &m, 0);' oldbus-queue
    t "$RE_OLDBUS" '  m.type = MSG_SET_SWEEP;' oldbus-msg
    t "$RE_OLDBUS" '  Serial.println((unsigned long)g_rpm);' oldbus-global
    n "$RE_OLDBUS" '  app_bus::submit(c, false);' oldbus-negative
    t "$RE_GLOBALS" 'extern uint8_t  g_sweep_mode;' globals-sweep
    t "$RE_GLOBALS" '    NvsStore::saveAllFromGlobals();' globals-saveall
    n "$RE_GLOBALS" '  settings.sweep_mode = (uint8_t)cfg.mode;' globals-negative
    t "$RE_ADAPTER_CALLS" '    if (!PatternStorage::loadDsl(name, buf, sizeof(buf))) {' adapter-storage
    t "$RE_PARSE" '  if (strcmp(cmd, "LIST") == 0) {' parse-strcmp
    t "$RE_PINDEF" '#define PIN_CKP_OUT        17' pindef
    t "$RE_PINLIT" '#define PIN_CKP_OUT        17' pinlit-define
    t "$RE_PINLIT" 'constexpr int kCapturePin = 18;' pinlit-constexpr
    t "$RE_PINLIT" '  capRX.begin(18);' pinlit-call
    t "$RE_PINLIT" '  gpio_set_level(GPIO_NUM_17, 1);' pinlit-gpionum
    n "$RE_PINLIT" '  bool begin(int pin_crank, int pin_cam1 = -1, int pin_cam2 = -1);' pinlit-negative
    t "$RE_EXTERN" 'extern uint32_t g_rpm;' extern
    t "$RE_OLDDIR" '// lib/sweep_compression/NvsStore.h' olddir
    exit $rc ;;
  *) echo "unknown id: $id" >&2; exit 2 ;;
esac
