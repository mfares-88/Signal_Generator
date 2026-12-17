#!/usr/bin/env bash
# Cycle 19 acceptance checks (plan 19 rev 2, section 8). The commands live here so that nothing is
# copied out of a markdown table.
#
#   acceptance.sh <ID> [REF]             run one check; prints its output lines, then "count=<n>" or key=value lines
#   acceptance.sh O.1 <from> <to> <gate> files a gate's commits touch outside its own list
#   acceptance.sh selftest               positive and negative controls for the patterns defined in this file
#   acceptance.sh list                   print the IDs
#
# A check never decides PASS/FAIL itself: the expected output is stated in the plan (section 8).
# Rows that are unchanged from cycle 17 are run by the cycle-17 script (C17 below), so their command
# text is not copied. BASE is the cycle baseline tag. Loop results are read from the artifact
# directory of tools/run_pipeline.sh (PIPELINE_OUT, default .pipeline): run the loop first, with the
# same PIPELINE_OUT. A row whose artifact is absent prints NO-ARTIFACT; that is never a pass.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
BASE=${C19_BASE:-c19-base}
git rev-parse -q --verify "$BASE^{commit}" >/dev/null 2>&1 || BASE=6e621a7
REF=${2:-$BASE}
TO=${3:-HEAD}
GATE=${4:-}
OUT=${PIPELINE_OUT:-.pipeline}
C17=_1.Plans/.cycle17-reports/acceptance.sh
IDF=${IDF_PATH:-$HOME/esp/esp-idf-v6.0.2}

UI=lib/ui_lvgl
UM=lib/ui_model
SIM=sim/lvgl
PICKER=$UI/ui_picker.cpp
HOME_CPP=$UI/screens_base/screen_home.cpp
SWEEP_CPP=$UI/screens_base/screen_sweep.cpp
WAVE_CPP=$UI/screens_base/screen_wave.cpp
WIDGETS=$UI/ui_widgets.cpp
CONF=include/lv_conf.h
SP=spikes
S3=$SP/idf_s3_jc4827w543
P4=$SP/idf_p4_waveshare10
SCEN_ALL="audit_all_screens sweep_roundtrip wave_smoke home_closed_text keypad_readout keypad_edges saved_stored picker_select home_rpm_entry stored_refused wave_cursors wave_flush_area"
# Expectation ids that the reconciled scenarios must contain (plan 4.6).
STEP_IDS="picker_stale_payload picker_row_min_target picker_kb_after_close stepper_refused_owner_rpm refused_retry_sent wave_table_change_repaint wave_flush_band stepper_drain_owner_rpm arc_refused_drain_owner_rpm"
SPIKE_FILES="$SP/README.md $SP/build_spikes.sh $SP/flash_spike.sh $SP/verify_s3_regions.sh $SP/common/spike_screen.h $SP/common/spike_screen.c
  $S3/CMakeLists.txt $S3/sdkconfig.defaults $S3/dependencies.lock $S3/main/CMakeLists.txt $S3/main/idf_component.yml $S3/main/main.c $S3/main/spike_pins.h $S3/main/nv3041_init.h
  $P4/CMakeLists.txt $P4/sdkconfig.defaults $P4/dependencies.lock $P4/main/CMakeLists.txt $P4/main/idf_component.yml $P4/main/Kconfig.projbuild $P4/main/main.c $P4/main/spike_pins.h $P4/main/jd9365_init.h"

# ---- patterns ---------------------------------------------------------------------------------
RE_MEMSIZE='^[[:space:]]*#define[[:space:]]+LV_MEM_SIZE[[:space:]]+\(96 \* 1024U\)'
RE_PXLIT='lv_obj_set_(size|width|height|pos|x|y|content_width|content_height)\([^;]*[ (,]-?[1-9][0-9]*[,)]|lv_obj_set_style_(pad|margin|min_|max_|width|height|radius)[a-z_]*\([^,]+, *[1-9]|lv_obj_align(_to)?\([^;]*, *-?[1-9][0-9]*\)'
# Rev 2 (board M1, M2): the size rule also covers table column widths, font symbols, pane constants,
# arithmetic on the screen size and dimensions initialised from a number.
RE_PXLIT19="$RE_PXLIT"'|lv_table_set_(column|col)_width\([^;]*, *[1-9][0-9]*\)'
# G9 UI-1 (ruling G9-C1): an align x offset whatever the y; width-type and translate style setters; lv_style_set_*
# with a number; the extended click area. A width of 1 (a hairline) is not counted as a size.
RE_PXLIT19="$RE_PXLIT19"'|lv_obj_align(_to)?\([^;]*,[[:space:]]*-?[1-9][0-9]*[[:space:]]*,[^,;()]*\)'
RE_PXLIT19="$RE_PXLIT19"'|lv_obj_set_style_(border|outline|line|arc|shadow)_width\([^,]+,[[:space:]]*([2-9]|[1-9][0-9]+)\b'
RE_PXLIT19="$RE_PXLIT19"'|lv_obj_set_style_(outline_pad|translate_[xy]|transform_(width|height))\([^,]+,[[:space:]]*-?[1-9]'
RE_PXLIT19="$RE_PXLIT19"'|lv_style_set_[a-z_]*(width|height|pad|margin|radius|gap|translate|size)[a-z_]*\([^,]+,[[:space:]]*-?([2-9]|[1-9][0-9]+)\b'
RE_PXLIT19="$RE_PXLIT19"'|lv_obj_set_ext_click_area\([^,]+,[[:space:]]*[1-9]'
RE_FONTLIT='&lv_font_[a-z0-9_]+'
RE_PANE='\b(LEFT|RIGHT)_(X|Y|W|H)\b'
RE_DIMLIT='s_screen_[wh]\)?[[:space:]]*[-+*/][[:space:]]*[0-9]+|[0-9]+[[:space:]]*[-+*/][[:space:]]*(\(int\))?s_screen_[wh]|\b[A-Za-z_]*(cw|ch|_w|_h|width|height)[[:space:]]*=[[:space:]]*[0-9]{2,}\b'
RE_GRIDLIT='[{,][[:space:]]*[0-9]+[[:space:]]*[,}]'
# Spike safety (plan 5.4): nothing that reads, writes or erases NVS, a file system or raw flash; no radio.
RE_SPIKE_FORBID='\b(nvs_flash_(init|erase)[a-z_]*|nvs_open[a-z_]*|nvs_(set|get|commit|erase)[a-z0-9_]*|esp_rom_spiflash_(write|erase)[a-z_]*|bootloader_flash_(write|erase)[a-z_]*|esp_phy_[a-z_]+|esp_vfs_(spiffs|littlefs|fat)[a-z_]*|esp_littlefs_[a-z_]+|esp_spiffs_[a-z_]+|esp_partition_(write|erase_range)[a-z_]*|esp_flash_(write|erase)[a-z_]*|spi_flash_(write|erase)[a-z_]*|esp_wifi_[a-z_]+|esp_ota_[a-z_]+)\b'
RE_ERASE='erase[-_](flash|region)|--erase-all'
# G9 F4 (ruling G9-C2): linked code of a spike ELF that can write or erase flash, or start NVS, a file system or the
# radio. Matched against the symbol name; only code symbols (T, t, W, w) count as forbidden.
RE_ELF_FORBID='^(nvs_(flash_[a-z0-9_]+|open[a-z0-9_]*|close|commit|set_[a-z0-9_]+|get_[a-z0-9_]+|erase_[a-z0-9_]+)|esp_wifi_[a-z0-9_]+|esp_flash_(write|erase)[a-z0-9_]*|spi_flash_(write|erase)[a-z0-9_]*|esp_partition_(write|erase)[a-z0-9_]*|bootloader_flash_(write|erase)[a-z0-9_]*|esp_rom_spiflash_(write|erase)[a-z0-9_]*|esp_ota_(begin|write|end|set_boot_partition|mark_app)[a-z0-9_]*|esp_littlefs[a-z0-9_]*|esp_spiffs[a-z0-9_]*|esp_vfs_(fat|spiffs|littlefs)[a-z0-9_]*|esp_phy_(enable|load_cal|store_cal|erase_cal)[a-z0-9_]*)([.][A-Za-z0-9_.]+)?$'
RE_ELF_ROMOPS='^_?esp_rom_spiflash_(write|erase)[a-z0-9_]*$'
RE_ELF_DRIVER='^spi_flash_chip_[a-z0-9_]*(write|erase|program)[a-z0-9_]*$'
# A read-flash whose output file is not named *.bin (storage F9: captures/**/*.bin is what git ignores).
RE_READFLASH='read[-_]flash'
RE_BINOUT='\.bin["'"'"']?[[:space:]]*(\\|;|&&|\|\||\)|$)'
# A version that is not an exact pin: any operator other than "==", a wildcard, or a bare range.
RE_VERRANGE='version:[[:space:]]*"?[[:space:]]*([<>~^*]|>=|<=|!=)|version:[^#]*[,*]'
RE_PINDEF='^[[:space:]]*#[[:space:]]*define[[:space:]]+PIN_[A-Z0-9_]+[[:space:]]+\(?-?[0-9]+\)?'
RE_GPIOLIT='\bGPIO_NUM_[0-9]+\b|\bgpio_(set_level|get_level|set_direction|reset_pin|set_pull_mode)\( *[0-9]+\b'
# Rev 2 (board M3): a GPIO written as a number in a designated initialiser.
RE_GPIOFIELD='\.[a-z0-9_]*(io_num|gpio_num|_gpio|_io)[[:space:]]*=[[:space:]]*-?[0-9]+|\.(sclk|mosi|miso|cs|dc|sda|scl|rst|bl|int|data[0-7])(_io_num|_gpio_num|_pin|_io)?[[:space:]]*=[[:space:]]*-?[0-9]+'
RE_S3_SIGNAL='^[[:space:]]*#[[:space:]]*define[[:space:]]+PIN_[A-Z0-9_]+[[:space:]]+\(?(9|14|17|18)\)?[[:space:]]*(/[/*].*)?$'
RE_P4_SIGNAL='^[[:space:]]*#[[:space:]]*define[[:space:]]+PIN_[A-Z0-9_]+[[:space:]]+\(?(28|29|30|31|32|49|50|51|52)\)?[[:space:]]*(/[/*].*)?$'
RE_MAINTREE_INC='#[[:space:]]*include[[:space:]]*[<"]([./]*/)?(core|ports|lib|src|boards|include|contracts|sim)/'
# Rev 2 (board M4): a build or configuration file of a spike that reaches out of spikes/.
RE_BUILDESC='\.\./\.\.|/home/|\$ENV\{'
RE_OK_CSV='^[^:]*:[0-9]+:CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="\.\./\.\./partitions_signalgen\.csv"[[:space:]]*$'
# Architect ruling (plan 19 section 17, P.7-R1): the standard ESP-IDF project line points into the
# IDF install, not the main tree. Exempt only as a whole line of a spike's top-level CMakeLists.txt.
RE_OK_IDF='^spikes/[^/:]+/CMakeLists\.txt:[0-9]+:include\(\$ENV\{IDF_PATH\}/tools/cmake/project\.cmake\)[[:space:]]*$'
RE_BUILDESC_OK="$RE_OK_CSV|$RE_OK_IDF"
# Gate file lists (plan 7), for row O.1.
OK_U0='^include/lv_conf\.h$'
# Ruling D1b-R1 (plan 19 section 17): the pool moves to PSRAM; gate U0b owns these four files.
OK_U0B='^(include/lv_conf\.h|include/lv_pool_alloc\.h|src/lv_pool_alloc\.cpp|src/main\.cpp)$'
RE_POOLGUARD='^[[:space:]]*#[[:space:]]*ifdef[[:space:]]+BOARD_HAS_PSRAM\b'
RE_POOLDEF='^[[:space:]]*#[[:space:]]*define[[:space:]]+LV_MEM_POOL_(INCLUDE[[:space:]]+"lv_pool_alloc\.h"|ALLOC[[:space:]]+sg_lv_pool_alloc)[[:space:]]*(/\*.*)?$'
RE_POOLUNDEF='^[[:space:]]*#[[:space:]]*undef[[:space:]]+LV_MEM_POOL_(INCLUDE|ALLOC)\b'
POOL_H=include/lv_pool_alloc.h
POOL_CPP=src/lv_pool_alloc.cpp
ELF=.pio/build/esp32-s3-n4r8/firmware.elf
export PATH="$HOME/.platformio/packages/toolchain-xtensa-esp-elf/bin:$PATH"
OK_UI='^(lib/ui_lvgl/(ui_widgets\.cpp|ui_internal\.h|ui_keypad\.cpp|ui_picker\.cpp|screens_base/screen_(sweep|home|wave)\.cpp)|sim/lvgl/(scenarios/[^/]+|scenarios\.h|audit_baseline\.txt|harness\.(h|cpp)|fake_bus\.(h|cpp))|boards/host_sim/[^/]+)$'
OK_R3A='^(lib/ui_model/Wave(Measure|Raster)\.(h|cpp)|test/test_ui_wave_(measure|raster)\.cpp|test/reference/frozen19/.+|test/native_tests\.manifest)$'
OK_P='^(spikes/.+|\.gitignore)$'
OK_REPORTS='^_1\.Plans/\.cycle19-reports/'

# ---- helpers ----------------------------------------------------------------------------------
count() { local n=0 l; while IFS= read -r l; do printf '%s\n' "$l"; n=$((n+1)); done; echo "count=$n"; }
c17() { if [ -f "$C17" ]; then bash "$C17" "$@"; else echo "NO-FILE $C17"; fi; }
kv() { [ -f "$1" ] && awk -F= -v k="$2" '$1==k{print $2; exit}' "$1"; }
nocomment() { sed -E 's@//.*$@@; s@/\*.*\*/@@g' "$@"; }           # C/C++ line comments and one-line blocks
# A percentage, a grid fraction or a small factor of a named size (2 * m.pad) is not a pixel size.
nopct() { sed -E 's/(lv_pct|LV_PCT|LV_GRID_FR)\([0-9]+\)/PCT/g; s/\b[0-9][[:space:]]*\*[[:space:]]*([A-Za-z_])/\1/g'; }
# ../../common/ is the spikes' own shared directory when written in a main/ component file.
cfg_esc() { sed -E 's@(^|[^./])\.\./\.\./common/@\1COMMON/@g' | grep -E "$RE_BUILDESC"; }
esc_lines() { grep -n '' "$1" | cfg_esc | sed "s|^|$2:|" | grep -vE "$RE_BUILDESC_OK"; }  # <file> <shown name>: lines that leave spikes/, minus the two allowed lines
hits() { nocomment "$1" 2>/dev/null | nopct | grep -cE "$2"; }      # <file> <regex>: matching code lines (0 when the file is absent)
grid_lits() { # <file>: grid descriptor arrays that hold a bare number
  nocomment "$1" 2>/dev/null | tr '\n' ' ' | grep -oE '[A-Za-z_0-9]*dsc[A-Za-z_0-9]*\[[^]]*\][[:space:]]*=[[:space:]]*\{[^}]*\}' | nopct | grep -cE "$RE_GRIDLIT"; }
spike_src() { find "$1" -type f \( -name '*.c' -o -name '*.h' -o -name '*.cpp' \) -not -path '*/build/*' -not -path '*/managed_components/*' 2>/dev/null; }
spike_cfg() { find "$1" -type f \( -name 'CMakeLists.txt' -o -name '*.cmake' -o -name '*.yml' -o -name '*.yaml' -o -name 'sdkconfig.defaults*' -o -name 'Kconfig*' \) -not -path '*/build/*' -not -path '*/managed_components/*' 2>/dev/null; }
tick_range() { sed -n '/^static void on_wave_tick(lv_timer_t\* t) {/,/^}/p'; }
PY_FLASH='
import json, os, sys
d = json.load(open(sys.argv[1])); base = os.path.dirname(sys.argv[1]); lim = {int(k, 16): int(v, 16) for k, v in (p.split(":") for p in sys.argv[2].split(","))}
offs = sorted(int(k, 16) for k in d["flash_files"]); print("offsets=" + ",".join(hex(o) for o in offs))
bad = []
for k, rel in d["flash_files"].items():
    o = int(k, 16); p = os.path.join(base, rel)
    if o not in lim or not os.path.isfile(p) or o + os.path.getsize(p) > lim[o]: bad.append(hex(o))
print("fit=" + ("ok" if not bad else "BAD " + ",".join(sorted(bad))))'
flash_report() { # <prefix> <flasher_args.json> <offset:end,...>
  if [ -f "$2" ]; then python3 -I -c "$PY_FLASH" "$2" "$3" 2>/dev/null | sed "s/^/$1_/" || echo "$1_offsets=PARSE-ERROR"
  else echo "$1_offsets=NO-ARTIFACT"; echo "$1_fit=NO-ARTIFACT"; fi; }
pp() { # <header> [cpp flags]: what the pool macros expand to in that configuration (preprocessor only)
  printf '#include "%s"\nPOOL_ALLOC=LV_MEM_POOL_ALLOC\nMEM_SIZE=LV_MEM_SIZE\nMEM_ADR=LV_MEM_ADR\n' "$1" |
    gcc -E -P -x c -I. -Iinclude "${@:2}" - 2>/dev/null | grep -E '^(POOL_ALLOC|MEM_SIZE|MEM_ADR)=' | tr -s ' '; }
pool_in_bss() { # bytes of the LVGL pool that the device build keeps as a static array
  if [ "$(pp $CONF -DBOARD_HAS_PSRAM | awk -F= '$1=="POOL_ALLOC"{print $2}')" = sg_lv_pool_alloc ]; then echo 0
  else grep -E '^[[:space:]]*#define[[:space:]]+LV_MEM_SIZE' $CONF | grep -oE '[0-9]+ \* 1024' | awk '{print $1*1024}'; fi; }
bench_u0b() { # <capture>: counts and heap figures of one boot capture; prints numbers only
  echo "banners=$(grep -c '\[boot\] === ESP32-S3 Signal Generator ===' "$1")"
  echo "crash_lines=$(grep -cE 'abort\(\)|Backtrace|Rebooting|Guru Meditation|lock_init' "$1")"
  echo "softap_lines=$(grep -c 'SoftAP up' "$1")"
  echo "stat_lines=$(grep -cE '^STAT run=' "$1")"
  echo "wifi_skipped_lines=$(grep -c '\[boot\] wifi:    skipped' "$1")"
  awk '
    function val(k,   i, kv) { for (i = 1; i <= NF; i++) { split($i, kv, "="); if (kv[1] == k) return kv[2] } return "" }
    /\[boot\] heap:/ && hi == "" { hi = val("free_internal"); hp = val("free_psram") }
    /\[boot\] lvgl:/ && li == "" { li = val("free_internal"); lp = val("free_psram"); pool = val("pool"); pb = val("bytes") }
    END {
      print "heap_free_internal=" (hi == "" ? "MISSING" : hi); print "heap_free_psram=" (hp == "" ? "MISSING" : hp)
      print "pool=" (pool == "" ? "MISSING" : pool); print "pool_bytes=" (pb == "" ? "MISSING" : pb)
      print "lvgl_free_internal=" (li == "" ? "MISSING" : li); print "lvgl_free_psram=" (lp == "" ? "MISSING" : lp)
      if (hi != "" && li != "") print "ui_internal_cost=" hi - li; else print "ui_internal_cost=MISSING"
      if (hp != "" && lp != "") print "psram_drop=" hp - lp; else print "psram_drop=MISSING"
    }' "$1"; }
elf_report() { # <prefix> <elf> <nm>: forbidden linked code, and two informational counts
  if [ ! -f "$2" ]; then echo "$1_elf=NO-ARTIFACT"; return; fi
  if [ ! -x "$3" ]; then echo "$1_elf=NO-TOOL"; return; fi
  "$3" "$2" 2>/dev/null | awk -v p="$1" -v f="$RE_ELF_FORBID" -v r="$RE_ELF_ROMOPS" -v d="$RE_ELF_DRIVER" '
    NF == 3 { ty = $2; n = $3 } NF == 2 { ty = $1; n = $2 } NF < 2 { next }
    { if (ty ~ /^[TtWw]$/ && n ~ f) { bad++; print p "_forbidden " ty " " n }
      if (ty == "A" && n ~ r) rom++
      if (ty ~ /^[Tt]$/ && n ~ d) drv++ }
    END { print p "_forbidden_code=" bad + 0; print p "_rom_address_defs=" rom + 0; print p "_chip_driver_table=" drv + 0 }'; }
field() { printf '%s\n' "$1" | tr ' ' '\n' | awk -F= -v k="$2" '$1==k{print $2; exit}'; }

id=${1:-list}
case "$id" in
  list) grep -oE '^  [A-Za-z0-9.|]+\)' "$0" | tr -d ' )' | tr '|' ' ' | tr '\n' ' '; echo ;;

  # ---- unchanged cycle-17 rows ----
  ISR.1|ISR.2|ISR.3|ISR.4|K.4|K.5|M.2|UI.1|UI.2|UI.3|UI.4|UI.5|RD.sweep|RD.home|RD.wave|RD.all|A.2|A.3|A.4|A.6|A.8)
       c17 "$id" ;;
  A.5) c17 A.5 "$REF" ;;

  # ---- build figures (after tools/run_pipeline.sh --firmware) ----
  SIZE) f="$OUT/firmware/esp32-s3-n4r8.size.txt"
        if [ -f "$f" ]; then grep -E '^(ram_used|flash_used|image_bytes|warnings)=' "$f"
          pool=$(pool_in_bss)
          awk -F= -v p="${pool:-0}" '$1=="ram_used"{print "ram_delta=" $2-141472; print "pool_in_bss=" p; print "ram_nonpool=" $2-p}
                                     $1=="image_bytes"{print "image_delta=" $2-1621264}' "$f"
        else echo "NO-ARTIFACT $f"; fi ;;

  # ---- U0 ----
  U0.1) # lv_conf.h against BASE: the pool size line, and (ruling D1b-R1) the PSRAM guard block: five added lines
        git diff "$BASE" --numstat -- $CONF | awk '{a+=$1; d+=$2} END{print "added=" a+0; print "removed=" d+0}'
        grep -cE "$RE_MEMSIZE" $CONF | sed 's/^/mem_size_line=/'
        grep -cE '^[[:space:]]*#define[[:space:]]+LV_MEM_ADR[[:space:]]+0\b' $CONF | sed 's/^/mem_adr_zero=/'
        grep -cE "$RE_POOLGUARD" $CONF | sed 's/^/pool_guard_lines=/'
        grep -cE "$RE_POOLDEF" $CONF | sed 's/^/pool_alloc_defines=/'
        grep -cE "$RE_POOLUNDEF" $CONF | sed 's/^/pool_undef_lines=/'
        g='^[[:space:]]*#[[:space:]]*(if|ifdef|ifndef|elif)\b.*(ESP_PLATFORM|ARDUINO|CONFIG_IDF|__XTENSA__|SIM|HOST)'
        grep -cE "$g" $CONF | sed 's/^/other_platform_guards=/'
        git show "$BASE:$CONF" | grep -cE "$g" | sed 's/^/other_platform_guards_base=/' ;;
  U0.3) # after --firmware: the static pool array is gone from the image and the allocator is linked
        if [ -f "$ELF" ]; then n=$(xtensa-esp-elf-nm "$ELF" 2>/dev/null)
          printf '%s\n' "$n" | grep -c 'work_mem_int' | sed 's/^/work_mem_int_syms=/'
          printf '%s\n' "$n" | grep -cE '[[:space:]]sg_lv_pool_alloc$' | sed 's/^/pool_alloc_syms=/'
        else echo "NO-ARTIFACT $ELF"; fi ;;
  U0.4) # the host simulator keeps the static array of the same size; the device configuration selects the allocator
        pp $SIM/lv_conf_sim.h | sed 's/^/host_/'
        pp $CONF -DBOARD_HAS_PSRAM | sed 's/^/device_/'
        pp $CONF | sed 's/^/nopsram_/'
        grep -rn 'BOARD_HAS_PSRAM' $SIM boards/host_sim test/native_tests.manifest 2>/dev/null | wc -l | sed 's/^/sim_psram_defines=/' ;;
  U0.5) # the allocator files and the one boot line (gate U0b)
        n=0; for f in $POOL_H $POOL_CPP; do [ -f "$f" ] && n=$((n+1)); done; echo "files=$n"
        echo "header_extern_c=$(cat $POOL_H 2>/dev/null | grep -c 'extern "C"')"
        echo "header_decl=$(cat $POOL_H 2>/dev/null | grep -cE 'void[[:space:]]*\*[[:space:]]*sg_lv_pool_alloc\(size_t')"
        echo "spiram_calls=$(hits $POOL_CPP 'MALLOC_CAP_SPIRAM')"
        echo "internal_fallback=$(hits $POOL_CPP 'MALLOC_CAP_INTERNAL')"
        git diff "$BASE" --numstat -- src/main.cpp | awk '{a+=$1; d+=$2} END{print "main_added=" a+0; print "main_removed=" d+0}'
        echo "boot_lvgl_lines=$(grep -c '\[boot\] lvgl:' src/main.cpp)"
        # ruling G9-R2: with the pool in internal RAM the WiFi link is not started, and the serial port says so
        echo "wifi_skip_lines=$(grep -c '\[boot\] wifi:' src/main.cpp)"
        echo "wifi_skip_guard=$(nocomment src/main.cpp | grep -cE 'sg_lv_pool_where\(\)[[:space:]]*(==|!=)[[:space:]]*[12]')"
        echo "force_internal_hook=$(cat $POOL_CPP 2>/dev/null | grep -cE '^[[:space:]]*#[[:space:]]*if(def|ndef)?[[:space:]]+.*SG_LV_POOL_FORCE_INTERNAL')"
        echo "force_internal_in_ini=$(grep -c 'SG_LV_POOL_FORCE_INTERNAL' platformio.ini)"
        echo "allocator_users=$(grep -rlE 'sg_lv_pool_(alloc|where|bytes)' src lib boards core ports 2>/dev/null | grep -vE '^(src/lv_pool_alloc\.cpp|src/main\.cpp)$' | wc -l)" ;;
  U0.2) f="$OUT/sim/summary.txt"
        if [ -f "$f" ]; then echo "status=$(kv "$f" status)"; echo "pool_peak_pct=$(kv "$f" pool_peak_pct)"; else echo "NO-ARTIFACT $f"; fi ;;

  B.U0b) # [capture]: the figures of bench rows B-U0b.1 to B-U0b.3b, read from a serial capture (rulings D1b-R1, D1b-R2)
        f=${2:-captures/cycle19/C19-B-U0b.1-boot.log}
        if [ -f "$f" ]; then bench_u0b "$f"; else echo "NO-ARTIFACT $f"; fi ;;

  # ---- whole cycle: things that must not change ----
  K.1) # locked areas (lv_conf.h is row U0.1)
       git diff "$BASE" --numstat -- partitions_signalgen.csv boards/esp32-s3-n4r8.json boards/jc4827w543 | count ;;
  K.2) # no contract, core, port, wiring, engine, storage, link, build or pipeline change; frozen references of earlier cycles
       # (ruling D1b-R1: src/lv_pool_alloc.cpp and src/main.cpp belong to gate U0b; rows U0.5 and O.1 judge them)
       git diff "$BASE" --numstat -- core ports contracts src ':(exclude)src/lv_pool_alloc.cpp' ':(exclude)src/main.cpp' platformio.ini tools/run_pipeline.sh \
         lib/app_exec lib/app_host lib/ckp_gen lib/ckp_capture lib/sweep lib/dsl lib/wifi_link lib/patterns lib/storage \
         $UI/serial_cli.cpp $UI/serial_cli.h $UI/Registry.cpp $UI/Registry.h $UI/ui_lvgl.h $UI/ui_shell.cpp \
         $UM/Metrics.h $UM/Metrics.cpp $UM/NumEntry.h $UM/NumEntry.cpp $UM/PickerModel.h $UM/PickerModel.cpp $UM/Stepper.h $UM/Stepper.cpp \
         test/reference/frozen test/reference/frozen16 test/reference/frozen17 | count ;;
  K.3) # Loop A gates are not loosened: runner, driver, audit, configuration and the expected-failure list are unchanged,
       # and the 75 % pool test is still in the harness
       git diff "$BASE" --numstat -- $SIM/run_sim.sh $SIM/main.cpp $SIM/audit.cpp $SIM/lv_conf_sim.h $SIM/expected_fail.txt $SIM/CMakeLists.txt | count
       grep -cE 'if \(pct > 75\)' $SIM/harness.cpp | sed 's/^/pool_gate_lines=/' ;;
  O.1) # <from> <to> <gate>: every file between two commits belongs to the gate (plan 6.4 rule 4, plan 7)
       case "$GATE" in
         U0) ok=$OK_U0 ;; U0b) ok=$OK_U0B ;; R1|R2|R3b) ok=$OK_UI ;; R3a) ok=$OK_R3A ;; P0|P1|P2) ok=$OK_P ;;
         *) echo "usage: acceptance.sh O.1 <from> <to> <U0|U0b|R1|R2|R3a|R3b|P0|P1|P2>" >&2; exit 2 ;;
       esac
       echo "range=$REF..$TO gate=$GATE files=$(git diff --name-only "$REF" "$TO" | wc -l)"
       git diff --name-only "$REF" "$TO" | grep -vE "$ok" | grep -vE "$OK_REPORTS" | count ;;

  # ---- R3a ----
  W.1) f=test/reference/frozen19/wave_tick.inc
       git show "$BASE:$WAVE_CPP" | tick_range | wc -l | sed 's/^/base_lines=/'
       if [ -f "$f" ]; then git show "$BASE:$WAVE_CPP" | tick_range | cmp - "$f" 2>&1 | count; else echo "NO-FILE $f"; echo "count=1"; fi ;;

  # ---- size rule of the migrated screens (rev 2) ----
  RD.px) for n in sweep home wave picker; do
           case $n in sweep) f=$SWEEP_CPP ;; home) f=$HOME_CPP ;; wave) f=$WAVE_CPP ;; picker) f=$PICKER ;; esac
           echo "${n}_px=$(hits "$f" "$RE_PXLIT19") ${n}_grid=$(grid_lits "$f") ${n}_fonts=$(hits "$f" "$RE_FONTLIT") ${n}_pane=$(hits "$f" "$RE_PANE") ${n}_dim=$(hits "$f" "$RE_DIMLIT")"
         done
         hits $UI/ui_internal.h "constexpr[[:space:]]+int[[:space:]]+(LEFT|RIGHT)_(X|Y|W|H)\b" | sed 's/^/pane_defs=/'
         echo "widgets_px=$(hits $WIDGETS "$RE_PXLIT19")"
         echo "widgets_px_base=$(git show "$BASE:$WIDGETS" 2>/dev/null | nocomment | nopct | grep -cE "$RE_PXLIT19")" ;;

  # ---- R2 ----
  RD.picker)
       if [ -f $PICKER ]; then echo "file=1"; else echo "file=0"; fi
       echo "table_calls=$(hits $PICKER 'lv_table_create\(')"
       echo "model_calls=$(hits $PICKER '\bui::pick(Build|Find|NextSelectable)\b')"
       echo "px_literals=$(hits $PICKER "$RE_PXLIT19")"
       echo "wait_release=$(hits $PICKER 'lv_indev_wait_release\(')"
       echo "kb_hide_calls=$(hits $PICKER '\bkb_hide\(')"
       echo "refresh_calls_home=$(hits $HOME_CPP '\bpicker_refresh\(')"
       cat $UI/*.cpp $UI/screens_base/*.cpp | nocomment | grep -cE 'lv_dropdown_[a-z_]+\(' | sed 's/^/dropdown_calls_ui=/' ;;

  # ---- Loop A scenario table and the reconciled steps ----
  S.1) f=$SIM/scenarios/scenarios.cpp; n=0; miss=""
       for s in $SCEN_ALL; do if grep -qE "\{\"$s\", *$s\}" "$f"; then n=$((n+1)); else miss="$miss $s"; fi; done
       echo "present=$n"; echo "missing=${miss:- -}" | tr -s ' ' ;;
  S.2) n=0; miss=""
       for s in $STEP_IDS; do if cat $SIM/scenarios/*.cpp | nocomment | grep -qE "\"$s\""; then n=$((n+1)); else miss="$miss $s"; fi; done
       echo "present=$n"; echo "missing=${miss:- -}" | tr -s ' ' ;;

  # ---- Track P ----
  P.0) for f in $SPIKE_FILES; do [ -f "$f" ] || echo "$f"; done | count ;;
  P.1) find $SP -name '*.csv' -not -path '*/build/*' -not -path '*/managed_components/*' 2>/dev/null | wc -l | sed 's/^/csv_copies=/'
       cat $S3/sdkconfig.defaults 2>/dev/null | grep -cE '^CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="\.\./\.\./partitions_signalgen\.csv"' | sed 's/^/csv_ref=/'
       b=$S3/build/partition_table/partition-table.bin; g=$IDF/components/partition_table/gen_esp32part.py
       if [ ! -f "$b" ]; then echo "NO-ARTIFACT $b"; elif [ ! -f "$g" ]; then echo "NO-TOOL $g"; else
         t=$(mktemp); python3 -I "$g" -q --flash-size 4MB partitions_signalgen.csv "$t" 2>&1; cmp "$t" "$b" 2>&1 | count; rm -f "$t"; fi ;;
  P.2) { for f in $(spike_src $SP); do nocomment "$f" | grep -nE "$RE_SPIKE_FORBID" | sed "s|^|$f:|"; done
         for f in $SP/*.sh; do [ -f "$f" ] && grep -vE '^[[:space:]]*#' "$f" | grep -nE "$RE_ERASE|$RE_SPIKE_FORBID" | sed "s|^|$f:|"; done; } | count
       { for f in $SP/*.sh; do [ -f "$f" ] && grep -vE '^[[:space:]]*#' "$f" | grep -E "$RE_READFLASH" | grep -vE "$RE_BINOUT"; done; } | wc -l | sed 's/^/nonbin_outputs=/' ;;
  P.3) flash_report s3 $S3/build/flasher_args.json 0x0:0x8000,0x8000:0x9000,0x10000:0x300000
       flash_report p4 $P4/build/flasher_args.json 0x2000:0x8000,0x8000:0x9000,0x10000:0x110000 ;;
  P.4) echo "# defaults"; cat $P4/sdkconfig.defaults 2>/dev/null | grep -E '^CONFIG_ESP32P4_(SELECTS_REV_LESS_V3|REV_MIN_[0-9]+)='
       echo "# generated"
       if [ -f $P4/sdkconfig ]; then grep -E '^CONFIG_ESP32P4_(SELECTS_REV_LESS_V3|REV_MIN_[0-9]+|REV_MIN_FULL|REV_MAX_FULL)=' $P4/sdkconfig
         grep -cE '^CONFIG_ESP32P4_REV_MIN_30[01]=y' $P4/sdkconfig | sed 's/^/rev_min_3xx=/'
       else echo "NO-ARTIFACT $P4/sdkconfig"; fi ;;
  P.5) cat $S3/main/idf_component.yml $P4/main/idf_component.yml 2>/dev/null | grep -vE '^[[:space:]]*#' | grep -cE "$RE_VERRANGE" | sed 's/^/ranges=/'
       n=0; for f in $S3/dependencies.lock $P4/dependencies.lock; do git ls-files --error-unmatch "$f" >/dev/null 2>&1 && n=$((n+1)); done; echo "lock_tracked=$n"
       for f in $S3/dependencies.lock $P4/dependencies.lock; do [ -f "$f" ] && awk -v f="$f" '
         /^  [A-Za-z0-9_\/-]+:$/ {name=$1; sub(/:$/,"",name)} /^    version:/ {print f ": " name " " $2}' "$f"; done ;;
  P.6) # hard limits: S3 app0 3,080,192 and bootloader 32,768; P4 factory 1,048,576 and bootloader 24,576
       over=0
       for b in s3 p4; do f=$SP/.out/$b.result
         if [ -f "$f" ]; then l=$(head -n 1 "$f"); echo "$l"
           case $b in s3) la=3080192; lb=32768 ;; p4) la=1048576; lb=24576 ;; esac
           a=$(field "$l" app_bytes); bl=$(field "$l" bootloader_bytes)
           { [ -n "$a" ] && [ "$a" -le "$la" ] && [ -n "$bl" ] && [ "$bl" -le "$lb" ]; } 2>/dev/null || over=$((over+1))
         else echo "NO-ARTIFACT $f"; over=$((over+1)); fi; done
       echo "over_or_missing=$over" ;;
  P.7) { for f in $(spike_src $SP); do grep -nE "$RE_MAINTREE_INC" "$f" | sed "s|^|$f:|"; done; } | wc -l | sed 's/^/main_tree_includes=/'
       { for f in $(spike_cfg $SP); do esc_lines "$f" "$f"; done; } | wc -l | sed 's/^/build_escapes=/'
       { for f in $(spike_cfg $SP); do grep -n '' "$f" | sed "s|^|$f:|" | grep -E "$RE_OK_IDF"; done; } | wc -l | sed 's/^/idf_project_includes=/'
       grep -rnE '\bspikes/' platformio.ini tools/run_pipeline.sh $SIM/CMakeLists.txt $SIM/run_sim.sh test/native_tests.manifest 2>/dev/null | wc -l | sed 's/^/refs_from_main_tree=/'
       { for f in $(spike_src $SP); do case "$f" in */spike_pins.h) ;; *) nocomment "$f" | grep -nE "$RE_GPIOLIT|$RE_PINDEF" | sed "s|^|$f:|" ;; esac; done; } | wc -l | sed 's/^/gpio_outside_pins=/'
       { for f in $(spike_src $SP); do nocomment "$f" | grep -nE "$RE_GPIOFIELD" | sed "s|^|$f:|"; done; } | wc -l | sed 's/^/gpio_field_literals=/'
       { cat $S3/main/spike_pins.h 2>/dev/null | grep -nE "$RE_S3_SIGNAL"; cat $P4/main/spike_pins.h 2>/dev/null | grep -nE "$RE_P4_SIGNAL"; } | wc -l | sed 's/^/signal_pins=/'
       for f in $S3/main/spike_pins.h $P4/main/spike_pins.h; do [ -f "$f" ] && echo "$f: pins=$(grep -cE "$RE_PINDEF" "$f")"; done ;;
  P.8) cat $S3/main/nv3041_init.h 2>/dev/null | grep -ciE 'provenance:.*(Arduino_GFX|GFX Library for Arduino)' | sed 's/^/provenance_s3=/'
       cat $P4/main/jd9365_init.h 2>/dev/null | grep -ciE 'provenance:.*waveshare' | sed 's/^/provenance_p4=/' ;;
  P.9) # S3 start-up data of plan 5.5 (board M5): each named value once, each start-up step named
       for d in 'LCD_MADCTL 0xC0' 'LCD_INVERT 1' 'TOUCH_I2C_ADDR 0x5D' 'TOUCH_SWAP_XY 0' 'TOUCH_MIRROR_X 0' 'TOUCH_MIRROR_Y 0'; do
         k=${d% *}; v=${d#* }
         echo "s3_$k=$(cat $S3/main/spike_pins.h 2>/dev/null | grep -ciE "^[[:space:]]*#[[:space:]]*define[[:space:]]+$k[[:space:]]+\(?$v\)?([[:space:]]|$)")"; done
       echo "s3_swreset_lines=$(cat $S3/main/nv3041_init.h $S3/main/main.c 2>/dev/null | grep -cE 'SWRESET')"
       echo "s3_invon_lines=$(cat $S3/main/nv3041_init.h $S3/main/main.c 2>/dev/null | grep -cE 'INVON')"
       echo "s3_touch_provenance=$(cat $S3/main/spike_pins.h 2>/dev/null | grep -ciE 'provenance:.*(TAMC_GT911|display_jc4827w543)')"
       echo "p4_touch_addr_defs=$(cat $P4/main/spike_pins.h 2>/dev/null | grep -cE '^[[:space:]]*#[[:space:]]*define[[:space:]]+TOUCH_I2C_ADDR[[:space:]]+0x[0-9A-Fa-f]+')" ;;
  P.10) # linked symbols of both spike ELFs (G9 F4): no code that writes or erases flash, starts NVS, a file system or the radio
       XN=$(ls "$HOME"/.espressif/tools/xtensa-esp-elf/*/xtensa-esp-elf/bin/xtensa-esp-elf-nm 2>/dev/null | head -n 1)
       RN=$(ls "$HOME"/.espressif/tools/riscv32-esp-elf/*/riscv32-esp-elf/bin/riscv32-esp-elf-nm 2>/dev/null | head -n 1)
       elf_report s3 "$(ls $S3/build/*.elf 2>/dev/null | head -n 1)" "${XN:-/nonexistent}"
       elf_report p4 "$(ls $P4/build/*.elf 2>/dev/null | head -n 1)" "${RN:-/nonexistent}" ;;
  P.FE) { grep -nE '^#+ *Build front-end' $SP/README.md 2>/dev/null; } | count ;;

  selftest)
    pass=0; fail=0
    ctl() { if printf '%s\n' "$3" | grep -qE "$2"; then echo "PASS $1"; pass=$((pass+1)); else echo "FAIL $1"; fail=$((fail+1)); fi; }
    neg() { if printf '%s\n' "$3" | grep -qE "$2"; then echo "FAIL $1"; fail=$((fail+1)); else echo "PASS $1"; pass=$((pass+1)); fi; }
    eqv() { if [ "$2" = "$3" ]; then echo "PASS $1"; pass=$((pass+1)); else echo "FAIL $1 (got $2, want $3)"; fail=$((fail+1)); fi; }
    ctl memsize.96      "$RE_MEMSIZE" '    #define LV_MEM_SIZE (96 * 1024U)          /*[bytes]*/'
    neg memsize.64      "$RE_MEMSIZE" '    #define LV_MEM_SIZE (64 * 1024U)          /*[bytes]*/'
    ctl pool.guard      "$RE_POOLGUARD" '        #ifdef BOARD_HAS_PSRAM      /* device build only */'
    neg pool.guard.esp  "$RE_POOLGUARD" '        #ifdef ESP_PLATFORM'
    ctl pool.def.inc    "$RE_POOLDEF" '            #define LV_MEM_POOL_INCLUDE "lv_pool_alloc.h"'
    ctl pool.def.alloc  "$RE_POOLDEF" '            #define LV_MEM_POOL_ALLOC   sg_lv_pool_alloc'
    neg pool.def.other  "$RE_POOLDEF" '            #define LV_MEM_POOL_ALLOC   ps_malloc'
    ctl pool.undef      "$RE_POOLUNDEF" '        #undef LV_MEM_POOL_ALLOC'
    ctl gate.u0b.conf   "$OK_U0B" 'include/lv_conf.h'
    ctl gate.u0b.cpp    "$OK_U0B" 'src/lv_pool_alloc.cpp'
    neg gate.u0b.bus    "$OK_U0B" 'src/app_bus.cpp'
    neg gate.u0b.ui     "$OK_U0B" 'lib/ui_lvgl/ui_widgets.cpp'
    ctl forbid.nvs      "$RE_SPIKE_FORBID" '  ESP_ERROR_CHECK(nvs_flash_init());'
    ctl forbid.littlefs "$RE_SPIKE_FORBID" '  esp_vfs_littlefs_register(&conf);'
    ctl forbid.wifi     "$RE_SPIKE_FORBID" '  esp_wifi_start();'
    ctl forbid.partwr   "$RE_SPIKE_FORBID" '  esp_partition_erase_range(p, 0, 4096);'
    neg forbid.lcd      "$RE_SPIKE_FORBID" '  esp_lcd_new_panel_st77916(io, &cfg, &panel);'
    neg forbid.i2c      "$RE_SPIKE_FORBID" '  i2c_new_master_bus(&bus_cfg, &bus);'
    ctl erase.flash     "$RE_ERASE" 'esptool --chip esp32s3 erase-flash'
    ctl erase.region    "$RE_ERASE" 'esptool erase_region 0x9000 0x5000'
    neg erase.write     "$RE_ERASE" 'esptool --chip esp32s3 -p "$port" write-flash 0x0 bootloader.bin'
    ctl binout.bin      "$RE_BINOUT" '  "$ESPTOOL" --after no-reset read-flash 0x9000 0x7000 "$dir/s3-pre-spike-$ts-nvs.bin"'
    ctl binout.cont     "$RE_BINOUT" '  read-flash 0 0x400000 "$full.bin" \'
    neg binout.img      "$RE_BINOUT" '  "$ESPTOOL" read-flash 0x9000 0x7000 "$dir/nvs.img"'
    neg binout.raw      "$RE_BINOUT" '  esptool read-flash 0x300000 0x100000 fs_region'
    ctl range.ge        "$RE_VERRANGE" '    version: ">=2.12,<3.0"'
    ctl range.tilde     "$RE_VERRANGE" '    version: "~1.2.0"'
    ctl range.star      "$RE_VERRANGE" '    version: "9.2.*"'
    neg range.exact     "$RE_VERRANGE" '    version: "==9.2.2"'
    neg range.bare      "$RE_VERRANGE" '    version: "2.9.3"'
    ctl pin.def         "$RE_PINDEF" '#define PIN_LCD_CS 45'
    ctl s3.signal       "$RE_S3_SIGNAL" '#define PIN_DEBUG 17'
    ctl s3.signal.cmt   "$RE_S3_SIGNAL" '#define PIN_X (9)  // not allowed'
    neg s3.ok           "$RE_S3_SIGNAL" '#define PIN_LCD_SCLK 47'
    neg s3.ok.bl        "$RE_S3_SIGNAL" '#define PIN_BACKLIGHT 1'
    ctl p4.signal       "$RE_P4_SIGNAL" '#define PIN_TEST 49'
    neg p4.ok           "$RE_P4_SIGNAL" '#define PIN_LCD_RST 27'
    ctl gpio.lit        "$RE_GPIOLIT" '  gpio_set_level(26, 1);'
    ctl gpio.num        "$RE_GPIOLIT" '  .scl_io_num = GPIO_NUM_8,'
    neg gpio.named      "$RE_GPIOLIT" '  gpio_set_level(PIN_BACKLIGHT, 1);'
    ctl field.sda       "$RE_GPIOFIELD" '    .sda_io_num = 8,'
    ctl field.data0     "$RE_GPIOFIELD" '    .data0_io_num = 21,'
    ctl field.gpio      "$RE_GPIOFIELD" '    .gpio_num = 28,'
    ctl field.cs        "$RE_GPIOFIELD" '    .cs_gpio_num = 45, .dc_gpio_num = -1,'
    ctl field.unused    "$RE_GPIOFIELD" '    .reset_gpio_num = -1,'
    ctl field.short     "$RE_GPIOFIELD" '    .sclk = 47,'
    neg field.named     "$RE_GPIOFIELD" '    .sda_io_num = PIN_TOUCH_SDA,'
    neg field.flag      "$RE_GPIOFIELD" '    .flags.cs_high_active = 1,'
    neg field.speed     "$RE_GPIOFIELD" '    .scl_speed_hz = 400000, .pclk_hz = LCD_PCLK_HZ, .lcd_cmd_bits = 32,'
    neg field.level     "$RE_GPIOFIELD" '    .rst_active_level = 0, .bits_per_pixel = 16, .dev_addr = TOUCH_I2C_ADDR,'
    ctl inc.main        "$RE_MAINTREE_INC" '#include "../../../core/app_core/Command.h"'
    neg inc.local       "$RE_MAINTREE_INC" '#include "spike_pins.h"'
    neg inc.idf         "$RE_MAINTREE_INC" '#include "esp_lcd_panel_io.h"'
    ctl esc.components  "$RE_BUILDESC" 'set(EXTRA_COMPONENT_DIRS ../../lib/ui_model)'
    ctl esc.include     "$RE_BUILDESC" '    INCLUDE_DIRS "." "${CMAKE_CURRENT_LIST_DIR}/../../../include")'
    ctl esc.home        "$RE_BUILDESC" 'set(X /home/user/project/core)'
    eqv esc.common "$(printf '%s\n' 'idf_component_register(SRCS "main.c" "../../common/spike_screen.c" INCLUDE_DIRS "." "../../common/")' | cfg_esc | wc -l)" 0
    eqv esc.deeper "$(printf '%s\n' 'set(X "../../../common/x.c")' 'set(Y ../../commonx/y.c)' | cfg_esc | wc -l)" 2
    ctl esc.ok.csv      "$RE_BUILDESC_OK" 'spikes/idf_s3_jc4827w543/sdkconfig.defaults:5:CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="../../partitions_signalgen.csv"'
    neg esc.ok.other    "$RE_BUILDESC_OK" 'spikes/idf_s3_jc4827w543/CMakeLists.txt:3:set(EXTRA_COMPONENT_DIRS ../../lib/ui_model)'
    ctl esc.ok.idf      "$RE_BUILDESC_OK" 'spikes/idf_s3_jc4827w543/CMakeLists.txt:4:include($ENV{IDF_PATH}/tools/cmake/project.cmake)'
    neg esc.idf.home    "$RE_BUILDESC_OK" 'spikes/idf_s3_jc4827w543/CMakeLists.txt:4:include($ENV{HOME}/project/core/x.cmake)'
    neg esc.idf.tail    "$RE_BUILDESC_OK" 'spikes/idf_s3_jc4827w543/CMakeLists.txt:4:include($ENV{IDF_PATH}/tools/cmake/project.cmake) # ../../lib'
    neg esc.idf.up      "$RE_BUILDESC_OK" 'spikes/idf_s3_jc4827w543/CMakeLists.txt:6:set(EXTRA_COMPONENT_DIRS $ENV{IDF_PATH}/../../lib/ui_model)'
    neg esc.idf.other   "$RE_BUILDESC_OK" 'spikes/idf_s3_jc4827w543/CMakeLists.txt:6:include($ENV{IDF_PATH}/tools/cmake/other.cmake)'
    neg esc.idf.nested  "$RE_BUILDESC_OK" 'spikes/idf_s3_jc4827w543/main/CMakeLists.txt:2:include($ENV{IDF_PATH}/tools/cmake/project.cmake)'
    neg esc.idf.yml     "$RE_BUILDESC_OK" 'spikes/idf_s3_jc4827w543/main/idf_component.yml:2:include($ENV{IDF_PATH}/tools/cmake/project.cmake)'
    ctl px.lit          "$RE_PXLIT19" '  lv_obj_set_size(o, 120, 40);'
    ctl px.table        "$RE_PXLIT19" '  lv_table_set_column_width(t, 0, 464);'
    ctl px.align.x      "$RE_PXLIT19" '  lv_obj_align(arc_rpm, LV_ALIGN_LEFT_MID, 14, 0);'
    ctl px.align.xy     "$RE_PXLIT19" '  lv_obj_align(arc, LV_ALIGN_RIGHT_MID, -16, -8);'
    ctl px.alignto.x    "$RE_PXLIT19" '  lv_obj_align_to(l, base, LV_ALIGN_OUT_RIGHT_MID, 6, 0);'
    neg px.align.zero   "$RE_PXLIT19" '  lv_obj_align(o, LV_ALIGN_CENTER, 0, 0);'
    neg px.align.metric "$RE_PXLIT19" '  lv_obj_align(o, LV_ALIGN_LEFT_MID, m.pad, 0);'
    ctl px.arc.width    "$RE_PXLIT19" '  lv_obj_set_style_arc_width(arc_rpm, 18, LV_PART_INDICATOR);'
    ctl px.border.2     "$RE_PXLIT19" '  lv_obj_set_style_border_width(card, 2, 0);'
    neg px.border.1     "$RE_PXLIT19" '  lv_obj_set_style_border_width(wave_canvas_cont, 1, 0);'
    neg px.border.0     "$RE_PXLIT19" '  lv_obj_set_style_border_width(o, 0, 0);'
    ctl px.outline      "$RE_PXLIT19" '  lv_obj_set_style_outline_width(b, 3, LV_STATE_FOCUSED);'
    ctl px.translate    "$RE_PXLIT19" '  lv_obj_set_style_translate_y(b, -4, LV_STATE_PRESSED);'
    ctl px.style.radius "$RE_PXLIT19" '  lv_style_set_radius(&s_card, 8);'
    ctl px.style.pad    "$RE_PXLIT19" '  lv_style_set_pad_all(&style_btn, 12);'
    neg px.style.hair   "$RE_PXLIT19" '  lv_style_set_border_width(&s_card, 1);'
    neg px.style.metric "$RE_PXLIT19" '  lv_style_set_radius(&s_card, m.radius);'
    neg px.style.color  "$RE_PXLIT19" '  lv_style_set_bg_color(&s_card, lv_color_hex(0x202020));'
    ctl px.extclick     "$RE_PXLIT19" '  lv_obj_set_ext_click_area(btn, 10);'
    neg px.extclick.m   "$RE_PXLIT19" '  lv_obj_set_ext_click_area(btn, m.gap);'
    ctl elf.nvs         "$RE_ELF_FORBID" 'nvs_flash_init'
    ctl elf.flashwr     "$RE_ELF_FORBID" 'esp_flash_write'
    ctl elf.erase       "$RE_ELF_FORBID" 'esp_flash_erase_region'
    ctl elf.partwr      "$RE_ELF_FORBID" 'esp_partition_write'
    ctl elf.boot        "$RE_ELF_FORBID" 'bootloader_flash_write'
    ctl elf.rom         "$RE_ELF_FORBID" 'esp_rom_spiflash_write'
    ctl elf.wifi        "$RE_ELF_FORBID" 'esp_wifi_init_internal'
    ctl elf.part0       "$RE_ELF_FORBID" 'esp_flash_write.part.0'
    neg elf.ota.read    "$RE_ELF_FORBID" 'esp_ota_get_running_partition'
    neg elf.nvs.marker  "$RE_ELF_FORBID" 'nvs_sec_provider_include_impl'
    ctl elf.nvs.set     "$RE_ELF_FORBID" 'nvs_set_blob'
    ctl elf.nvs.open    "$RE_ELF_FORBID" 'nvs_open_from_partition'
    neg elf.phy.marker  "$RE_ELF_FORBID" 'include_esp_phy_override'
    neg elf.driver      "$RE_ELF_FORBID" 'spi_flash_chip_generic_write'
    neg elf.read        "$RE_ELF_FORBID" 'esp_flash_read'
    ctl elf.drv.table   "$RE_ELF_DRIVER" 'spi_flash_chip_generic_page_program'
    ctl elf.romops      "$RE_ELF_ROMOPS" '_esp_rom_spiflash_erase_sector'
    ctl forbid.rom      "$RE_SPIKE_FORBID" '  esp_rom_spiflash_write(0x9000, buf, 16);'
    ctl forbid.bootwr   "$RE_SPIKE_FORBID" '  bootloader_flash_write(addr, buf, len, false);'
    ctl forbid.nvsset   "$RE_SPIKE_FORBID" '  nvs_set_u32(h, "k", 1);'
    neg px.metric       "$RE_PXLIT19" '  lv_obj_set_height(o, m.primary_target);'
    neg px.table.var    "$RE_PXLIT19" '  lv_table_set_column_width(t, 0, col_w);'
    ctl font.lit        "$RE_FONTLIT" '  lv_obj_set_style_text_font(t, &lv_font_montserrat_20, 0);'
    neg font.lookup     "$RE_FONTLIT" '  lv_obj_set_style_text_font(t, ui_font(m.font_body), 0);'
    ctl pane.use        "$RE_PANE" '  lv_obj_set_pos(p, RIGHT_X, RIGHT_Y);'
    ctl dim.canvas      "$RE_DIMLIT" '  const int ch = 144;                // lane_h = 48'
    ctl dim.screen      "$RE_DIMLIT" '  const int cw = (int)s_screen_w - 2 * 8;'
    neg dim.small       "$RE_DIMLIT" '  const int lane_h = ch / lanes;'
    t=$(mktemp)
    printf 'static int32_t col_dsc[] = {300, 164, LV_GRID_TEMPLATE_LAST};\nstatic int32_t row_dsc[] = {LV_GRID_FR(1),\n  LV_GRID_FR(2), LV_GRID_TEMPLATE_LAST};\n' > "$t"
    eqv grid.literal "$(grid_lits "$t")" 1
    printf 'int32_t col_dsc[3] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};\nrow_dsc[0] = m.min_target;\n' > "$t"
    eqv grid.clean "$(grid_lits "$t")" 0
    printf '  lv_obj_set_size(o, lv_pct(100), LV_SIZE_CONTENT);\n  lv_obj_set_width(o, 212);  // old\n' > "$t"
    eqv hits.pct "$(hits "$t" "$RE_PXLIT19")" 1
    printf '  const int cw = (int)s_screen_w - 2 * m.pad;\n  const int ch = lanes * lane_h;\n' > "$t"
    eqv dim.metric "$(hits "$t" "$RE_DIMLIT")" 0
    printf '  const int cw = (int)s_screen_w - 2 * 8;\n  const int ch = 144;\n' > "$t"
    eqv dim.literal "$(hits "$t" "$RE_DIMLIT")" 2
    # the whole P.7 path: the two allowed lines are not counted, every other escape still is
    printf '%s\n' 'cmake_minimum_required(VERSION 3.22)' 'include($ENV{IDF_PATH}/tools/cmake/project.cmake)' 'project(x)' > "$t"
    eqv esc.path.clean "$(esc_lines "$t" spikes/idf_x/CMakeLists.txt | wc -l)" 0
    printf '%s\n' 'include($ENV{IDF_PATH}/tools/cmake/project.cmake)' 'set(A $ENV{HOME}/proj/core)' 'set(EXTRA_COMPONENT_DIRS ../../lib/ui_model)' \
      'include($ENV{IDF_PATH}/tools/cmake/project.cmake) # x' 'set(B $ENV{IDF_PATH}/../../include)' 'set(C "../../common/spike_screen.c")' > "$t"
    eqv esc.path.counted "$(esc_lines "$t" spikes/idf_x/CMakeLists.txt | wc -l)" 4
    eqv esc.path.nested "$(esc_lines "$t" spikes/idf_x/main/CMakeLists.txt | wc -l)" 5
    # U0.4's preprocessor probe: a guarded configuration gives the allocator to the device build only
    d=$(mktemp -d); mkdir -p "$d/include"
    printf '#define LV_MEM_SIZE (96 * 1024U)\n#define LV_MEM_ADR 0\n#if LV_MEM_ADR == 0\n#ifdef BOARD_HAS_PSRAM\n#define LV_MEM_POOL_INCLUDE "lv_pool_alloc.h"\n#define LV_MEM_POOL_ALLOC sg_lv_pool_alloc\n#else\n#undef LV_MEM_POOL_INCLUDE\n#undef LV_MEM_POOL_ALLOC\n#endif\n#endif\n' > "$d/include/c.h"
    eqv pp.device "$(cd "$d" && pp include/c.h -DBOARD_HAS_PSRAM | tr '\n' ' ')" 'POOL_ALLOC=sg_lv_pool_alloc MEM_SIZE=(96 * 1024U) MEM_ADR=0 '
    eqv pp.host   "$(cd "$d" && pp include/c.h | tr '\n' ' ')" 'POOL_ALLOC=LV_MEM_POOL_ALLOC MEM_SIZE=(96 * 1024U) MEM_ADR=0 '
    rm -rf "$d"
    printf '%s\n' '[boot] === ESP32-S3 Signal Generator ===' '[boot] heap:    free_internal=281380 free_psram=8386096' \
      '[boot] lvgl:    pool=psram bytes=98304 free_internal=171812 free_psram=8284572' '[wifi_link] SoftAP up : ssid="x"' 'STAT run=1 rpm=1000' > "$t"
    eqv bench.good "$(bench_u0b "$t" | tr '\n' ' ')" 'banners=1 crash_lines=0 softap_lines=1 stat_lines=1 wifi_skipped_lines=0 heap_free_internal=281380 heap_free_psram=8386096 pool=psram pool_bytes=98304 lvgl_free_internal=171812 lvgl_free_psram=8284572 ui_internal_cost=109568 psram_drop=101524 '
    printf '%s\n' '[boot] === ESP32-S3 Signal Generator ===' '[boot] heap:    free_internal=181356 free_psram=8386096' 'abort() was called at PC 0x403775f3 on core 0' \
      'Rebooting...' '[boot] === ESP32-S3 Signal Generator ===' '[boot] heap:    free_internal=181356 free_psram=8386096' > "$t"
    eqv bench.loop "$(bench_u0b "$t" | grep -E '^(banners|crash_lines|pool|ui_internal_cost)=' | tr '\n' ' ')" 'banners=2 crash_lines=2 pool=MISSING ui_internal_cost=MISSING '
    printf '%s\n' '[boot] heap:    free_internal=281380 free_psram=8386096' '[boot] lvgl:    pool=internal bytes=98304 free_internal=73508 free_psram=8382876' > "$t"
    eqv bench.fallback "$(bench_u0b "$t" | grep -E '^(pool|ui_internal_cost|psram_drop)=' | tr '\n' ' ')" 'pool=internal ui_internal_cost=207872 psram_drop=3220 '
    printf '%s\n' '[boot] === ESP32-S3 Signal Generator ===' '[boot] heap:    free_internal=281380 free_psram=8386096' \
      '[boot] lvgl:    pool=internal bytes=98304 free_internal=73508 free_psram=8382876' \
      '[boot] wifi:    skipped: LVGL pool is in internal RAM (PSRAM missing or short)' 'STAT run=1 rpm=1000' > "$t"
    eqv bench.nowifi "$(bench_u0b "$t" | grep -E '^(banners|crash_lines|softap_lines|stat_lines|wifi_skipped_lines|pool)=' | tr '\n' ' ')" 'banners=1 crash_lines=0 softap_lines=0 stat_lines=1 wifi_skipped_lines=1 pool=internal '
    rm -f "$t"
    echo "selftest pass=$pass fail=$fail"; [ "$fail" = 0 ] ;;

  *) echo "unknown id: $id (try: list)" >&2; exit 2 ;;
esac
