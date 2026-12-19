#!/usr/bin/env bash
# Builds, or verifies, studio/wasm/siggen_core.wasm (plan 18, section 6.6).
#   build.sh            build the module and write studio/wasm/siggen_core.inputs.sha256
#   build.sh --verify   both hash lines must match; with the pinned em++ present, a rebuild in a
#                       temporary directory must also be byte-equal
# Exit: 0 ok; 1 stale or failed; 2 usage; 3 pinned em++ missing (build); 4 wrong em++ version;
#       10 verified by hash only (no pinned em++).
# The inputs hash is the SHA-256 of "<path>\n<sha256>\n" for each input file, paths in LC_ALL=C order:
# tools/wasm/EMSCRIPTEN_VERSION, tools/wasm/build.sh, contracts/editor/wasm_abi.json, adapters/wasm/*,
# and every .h and .cpp under core/sig_model, core/sig_codec, core/sig_compile, core/sig_edit.
set -u
export LC_ALL=C
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd) || exit 1
cd "$ROOT" || exit 1

OUT=studio/wasm/siggen_core.wasm
HASHFILE=studio/wasm/siggen_core.inputs.sha256
ABI=contracts/editor/wasm_abi.json
EMXX=${EMSDK:-$HOME/emsdk}/upstream/emscripten/em++
PIN=$(tr -d ' \r\n' < tools/wasm/EMSCRIPTEN_VERSION)

SOURCES=(
  adapters/wasm/siggen_core.cpp core/sig_model/Profile.cpp core/sig_codec/Crc32.cpp
  core/sig_codec/Record.cpp core/sig_codec/ProfileJson.cpp core/sig_compile/Events.cpp
  core/sig_compile/Compile.cpp core/sig_edit/Ops.cpp core/sig_edit/Session.cpp
  core/sig_edit/View.cpp core/sig_edit/Tool.cpp
)

sha_of() { sha256sum "$1" | cut -d' ' -f1; }

inputs_hash() {
  {
    printf '%s\n' tools/wasm/EMSCRIPTEN_VERSION tools/wasm/build.sh "$ABI"
    find adapters/wasm -type f
    find core/sig_model core/sig_codec core/sig_compile core/sig_edit -type f \( -name '*.h' -o -name '*.cpp' \)
  } | sort | while IFS= read -r f; do printf '%s\n%s\n' "$f" "$(sha_of "$f")"; done | sha256sum | cut -d' ' -f1
}

export_list() {
  sed -n 's/^.*{"name": "\(sg_[a-z_0-9]*\)".*$/_\1/p' "$ABI" | paste -sd, -
}

have_emxx() { [ -x "$EMXX" ]; }

version_ok() { "$EMXX" --version 2>/dev/null | head -n 1 | grep -qF "$PIN"; }

# build_to <output file>
build_to() {
  local exports
  exports=$(export_list)
  [ -n "$exports" ] || { echo "WASM failed: no exports in $ABI" >&2; return 1; }
  "$EMXX" -std=c++17 -O2 -fno-exceptions -fno-rtti -Wall -Wextra -Werror -Icore \
    "${SOURCES[@]}" \
    --no-entry -sSTANDALONE_WASM=1 -sINITIAL_MEMORY=2097152 -sSTACK_SIZE=65536 \
    -sALLOW_MEMORY_GROWTH=0 "-sEXPORTED_FUNCTIONS=$exports" -o "$1"
}

case "${1:-}" in
  "")
    have_emxx || { echo "WASM not built: pinned em++ missing at $EMXX" >&2; exit 3; }
    version_ok || { echo "WASM not built: em++ is not version $PIN" >&2; exit 4; }
    mkdir -p studio/wasm || exit 1
    build_to "$OUT" || { echo "WASM build failed" >&2; exit 1; }
    printf 'inputs %s\nwasm %s\n' "$(inputs_hash)" "$(sha_of "$OUT")" > "$HASHFILE"
    echo "WASM built sha256=$(sha_of "$OUT") bytes=$(wc -c < "$OUT" | tr -d ' ')"
    exit 0 ;;
  --verify)
    [ -f "$OUT" ] && [ -f "$HASHFILE" ] || { echo "WASM stale: module or hash file missing"; exit 1; }
    want_in=$(sed -n 's/^inputs \([0-9a-f]\{64\}\)$/\1/p' "$HASHFILE")
    want_wasm=$(sed -n 's/^wasm \([0-9a-f]\{64\}\)$/\1/p' "$HASHFILE")
    [ -n "$want_in" ] && [ -n "$want_wasm" ] || { echo "WASM stale: hash file is malformed"; exit 1; }
    [ "$(inputs_hash)" = "$want_in" ] || { echo "WASM stale: inputs hash differs from $HASHFILE"; exit 1; }
    [ "$(sha_of "$OUT")" = "$want_wasm" ] || { echo "WASM stale: module hash differs from $HASHFILE"; exit 1; }
    size=$(wc -c < "$OUT" | tr -d ' ')
    if have_emxx; then
      version_ok || { echo "WASM stale: em++ is not version $PIN"; exit 4; }
      tmp=$(mktemp -d) || exit 1
      if ! build_to "$tmp/siggen_core.wasm" > "$tmp/build.log" 2>&1; then
        echo "WASM stale: rebuild failed: $(grep -m1 -E 'error' "$tmp/build.log")"; rm -rf -- "$tmp"; exit 1
      fi
      if ! cmp -s "$tmp/siggen_core.wasm" "$OUT"; then
        echo "WASM stale: rebuild differs ($(sha_of "$tmp/siggen_core.wasm") vs $want_wasm)"; rm -rf -- "$tmp"; exit 1
      fi
      rm -rf -- "$tmp"
      echo "WASM rebuilt sha256=$want_wasm bytes=$size"
      exit 0
    fi
    echo "WASM committed sha256=$want_wasm bytes=$size"
    exit 10 ;;
  *)
    echo "usage: tools/wasm/build.sh [--verify]" >&2
    exit 2 ;;
esac
