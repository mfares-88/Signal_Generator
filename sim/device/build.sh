#!/usr/bin/env bash
# Builds sim/device/build/sim_device (plan 20 section 6.7). Exit 0 built, 1 build failed, 3 a tool is missing.
set -u
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
for t in cmake c++; do command -v "$t" >/dev/null 2>&1 || { echo "sim_device NOT-RUN: $t missing"; exit 3; }; done
GEN=()
command -v ninja >/dev/null 2>&1 && GEN=(-G Ninja)
mkdir -p "$HERE/build" || exit 1
if ! cmake "${GEN[@]}" -DCMAKE_BUILD_TYPE=Debug -S "$HERE" -B "$HERE/build" >"$HERE/build/cmake.log" 2>&1; then
  tail -n 5 "$HERE/build/cmake.log"; exit 1
fi
if ! cmake --build "$HERE/build" >"$HERE/build/build.log" 2>&1; then
  grep -E 'error|Error' "$HERE/build/build.log" | head -n 10; tail -n 3 "$HERE/build/build.log"; exit 1
fi
echo "sim_device built: $HERE/build/sim_device"
