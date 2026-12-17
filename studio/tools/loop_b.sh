#!/usr/bin/env bash
# Loop B runner (plan 18 section 6.9; plan 20 section 6.9). Never installs or downloads. Writes
# <artifact dir>/summary.txt (status=, exit=, keys=, msg=) and exits 0 whenever it wrote it.
# PASS needs the editor scope and the link scope: editor tests (project editor), protocol fixtures
# over ws and tcp against sim_device, link tests (project link, never link-board), the nine
# protocol-2 verbs counted by the simulator, and the named screenshots. Web Serial, a real board
# and the firmware store are hardware-deferred and are not part of this result.
set -u
if [ $# -ne 1 ] || [ "${1#/}" = "$1" ]; then
  echo "usage: loop_b.sh <absolute artifact dir>" >&2
  exit 2
fi
dir=$1
mkdir -p -- "$dir" || exit 2
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd) || exit 2
cd -- "$root" || exit 2

status=FAIL; code=1; keys=""; msg=""; scope_keys="scope=editor link=NOT-RUN"
finish() {
  {
    echo "status=$status"
    echo "exit=$code"
    echo "keys=$scope_keys${keys:+ $keys}"
    echo "msg=$msg"
  } > "$dir/summary.txt"
  echo "loop B: $status $scope_keys${keys:+ $keys}${msg:+ ($msg)}"
  exit 0
}
last_line() { grep -v '^[[:space:]]*$' "$1" 2>/dev/null | tail -n 1; }
first_fail() { grep -m1 '^FAIL' "$1" 2>/dev/null || last_line "$1"; }
# Playwright JSON stats of one report: prints "expected unexpected skipped flaky total", or nothing.
pw_stats() {
  node -e '
    const s = JSON.parse(require("fs").readFileSync(process.argv[1], "utf8")).stats;
    const f = ["expected", "unexpected", "skipped", "flaky"];
    if (!s || !f.every((k) => Number.isInteger(s[k]) && s[k] >= 0)) process.exit(1);
    const t = f.reduce((a, k) => a + s[k], 0);
    console.log(f.map((k) => s[k]).join(" ") + " " + t);' "$1" 2>/dev/null
}
# A device-link step failed: the scope says so.
link_fail() { scope_keys="scope=editor link=FAIL"; status=FAIL; code=1; msg=$1; finish; }

# 1. Node 20 or newer
node_major=$(node -p 'process.versions.node.split(".")[0]' 2>/dev/null || echo 0)
case $node_major in ''|*[!0-9]*) node_major=0 ;; esac
if [ "$node_major" -lt 20 ]; then
  status=NOT-RUN; code=-; msg="node 20 or newer not installed"; finish
fi

# 2. the committed module is the module of the committed sources
rc=0; bash tools/wasm/build.sh --verify > "$dir/wasm.log" 2>&1 || rc=$?
case $rc in
  0)  keys="wasm=rebuilt" ;;
  10) keys="wasm=committed" ;;
  *)  status=FAIL; code=$rc; msg=$(last_line "$dir/wasm.log"); finish ;;
esac

# 3. the fixtures through the module, without a page
rc=0; node tools/wasm/run_fixtures.mjs > "$dir/fixtures.log" 2>&1 || rc=$?
tail_line=$(last_line "$dir/fixtures.log")
if [ "$rc" -ne 0 ]; then
  status=FAIL; code=$rc; msg=$tail_line; finish
fi
fails=$(printf '%s\n' "$tail_line" | sed -n 's/.*failures=\([0-9][0-9]*\).*/\1/p')
total=0
for n in $(printf '%s\n' "$tail_line" | grep -oE '[a-z]+=[0-9]+' | grep -v '^failures=' | cut -d= -f2); do total=$((total + n)); done
keys="$keys fixtures=$(( total - ${fails:-0} ))/$total"

# 4. dependencies and 5. browser, both installed beforehand
if [ ! -d studio/node_modules/@playwright/test ]; then
  status=NOT-RUN; code=-; msg="studio dependencies missing (npm --prefix studio ci)"; finish
fi
chromium=$(cd studio && node -e '
  try { const { chromium } = require("@playwright/test"); process.stdout.write(chromium.executablePath()); } catch (e) {}' 2>/dev/null)
if [ -z "$chromium" ] || [ ! -e "$chromium" ]; then
  status=NOT-RUN; code=-; msg="Playwright Chromium not installed (cd studio && npx playwright install chromium)"; finish
fi

# The suite size is pinned in one file; fewer tests than that (test.only, a dropped spec) is FAIL.
min_tests=$(tr -d '[:space:]' < studio/tools/min_tests.txt 2>/dev/null)
case $min_tests in ''|*[!0-9]*) status=FAIL; code=1; msg="studio/tools/min_tests.txt missing or not a number"; finish ;; esac
min_link=$(tr -d '[:space:]' < studio/tools/min_link_tests.txt 2>/dev/null)
case $min_link in ''|*[!0-9]*) status=FAIL; code=1; msg="studio/tools/min_link_tests.txt missing or not a number"; finish ;; esac

# 6. the editor page tests (project editor only): JSON report, output under the artifact dir
rc=0
( cd studio && PLAYWRIGHT_JSON_OUTPUT_NAME="$dir/report.json" \
    npx playwright test --project=editor --reporter=line,json --output "$dir/playwright" ) > "$dir/playwright.log" 2>&1 || rc=$?
if [ ! -s "$dir/report.json" ]; then
  status=FAIL; code=${rc:-1}; msg="no Playwright report (exit $rc): $(last_line "$dir/playwright.log")"; finish
fi
stats=$(pw_stats "$dir/report.json") || stats=""
if [ -z "$stats" ]; then
  status=FAIL; code=1; msg="Playwright report.json is truncated or has no stats"; finish
fi
read -r expected unexpected skipped flaky total <<< "$stats"
keys="$keys tests=$expected/$total min=$min_tests"
if [ "$rc" -ne 0 ]; then
  status=FAIL; code=$rc; msg="Playwright exited $rc"; finish
elif [ "$unexpected" -gt 0 ]; then
  status=FAIL; code=1; msg="$unexpected test(s) failed"; finish
elif [ "$skipped" -gt 0 ] || [ "$flaky" -gt 0 ]; then
  status=FAIL; code=1; msg="skipped or flaky tests are not allowed"; finish
elif [ "$total" -lt "$min_tests" ] || [ "$expected" -lt "$min_tests" ]; then
  status=FAIL; code=1; msg="only $expected of the pinned $min_tests tests ran"; finish
fi

# 7. the device link: sources and tools. Missing sources: PARTIAL (the link is not built).
if [ ! -f sim/device/build.sh ] || [ ! -f sim/device/CMakeLists.txt ] || [ ! -f sim/device/run_fixtures.mjs ]; then
  status=PARTIAL; code=0; msg="device link not built"; finish
fi
for t in g++ cmake; do
  if ! command -v "$t" >/dev/null 2>&1; then
    status=NOT-RUN; code=-; msg="$t not installed"; finish
  fi
done

# 8. build sim_device
bin=$root/sim/device/build/sim_device
rc=0; bash sim/device/build.sh > "$dir/sim_device.build.log" 2>&1 || rc=$?
if [ "$rc" -eq 3 ]; then
  status=NOT-RUN; code=-; msg=$(last_line "$dir/sim_device.build.log"); finish
fi
if [ "$rc" -ne 0 ] || [ ! -x "$bin" ]; then
  link_fail "sim_device build failed (exit $rc): $(last_line "$dir/sim_device.build.log")"
fi
keys="$keys sim_device=built"

# 9. protocol fixtures over both transports. Expected totals: the non-board rows that list the
# transport, counted here from the files (board rows are skipped by the simulator, plan 20 R-O3).
read -r rows_all rows_ws rows_tcp rows_bad <<< "$(node -e '
  const fs = require("fs"), path = require("path");
  const dir = process.argv[1]; let rows = 0, ws = 0, tcp = 0, bad = 0;
  for (const f of fs.readdirSync(dir).filter((x) => x.endsWith(".ndjson")).sort()) {
    for (const line of fs.readFileSync(path.join(dir, f), "utf8").split("\n")) {
      if (!line.trim()) continue;
      let r; try { r = JSON.parse(line); } catch (e) { bad++; continue; }
      if (r.board === true) continue;
      rows++; const t = r.transports || ["tcp", "ws"];
      if (t.includes("ws")) ws++; if (t.includes("tcp")) tcp++;
    }
  }
  console.log([rows, ws, tcp, bad].join(" "));' contracts/fixtures/protocol 2>/dev/null)" || rows_all=""
case $rows_all in ''|*[!0-9]*) link_fail "cannot count the fixture rows" ;; esac
if [ "$rows_bad" -gt 0 ]; then link_fail "$rows_bad fixture line(s) are not JSON rows"; fi
if [ "$rows_all" -lt 100 ]; then link_fail "only $rows_all fixture rows (at least 100 needed)"; fi
for tr in ws tcp; do
  if [ "$tr" = ws ]; then want=$rows_ws; else want=$rows_tcp; fi
  rc=0; node sim/device/run_fixtures.mjs "$tr" --bin "$bin" > "$dir/fixtures.$tr.log" 2>&1 || rc=$?
  res=$(sed -n 's/^protocol fixtures: .* ok=\([0-9][0-9]*\) total=\([0-9][0-9]*\) failures=\([0-9][0-9]*\).*/\1 \2 \3/p' "$dir/fixtures.$tr.log" | tail -n 1)
  if [ -z "$res" ]; then link_fail "$tr: no fixture summary: $(last_line "$dir/fixtures.$tr.log")"; fi
  read -r p_ok p_total p_fail <<< "$res"
  if [ "$p_fail" -gt 0 ] || [ "$rc" -ne 0 ]; then link_fail "$tr: $(first_fail "$dir/fixtures.$tr.log")"; fi
  if [ "$p_total" -ne "$want" ]; then link_fail "$tr: total $p_total, expected $want fixture rows"; fi
  keys="$keys proto_$tr=$p_ok/$p_total"
done

# 10. the link project (never link-board). Run last: Playwright empties its output directory per invocation,
# and the screenshots are written there. The simulators write coverage to <output dir>/../coverage.
rm -rf -- "$dir/coverage"
rc=0
( cd studio && env -u STUDIO_COVERAGE_DIR PLAYWRIGHT_JSON_OUTPUT_NAME="$dir/report-link.json" \
    npx playwright test --project=link --reporter=line,json --output "$dir/playwright" ) > "$dir/playwright-link.log" 2>&1 || rc=$?
if [ ! -s "$dir/report-link.json" ]; then
  link_fail "no link report (exit $rc): $(last_line "$dir/playwright-link.log")"
fi
stats=$(pw_stats "$dir/report-link.json") || stats=""
if [ -z "$stats" ]; then link_fail "link report.json is truncated or has no stats"; fi
read -r l_expected l_unexpected l_skipped l_flaky l_total <<< "$stats"
keys="$keys link_tests=$l_expected/$l_total min_link=$min_link"
if [ "$min_link" -lt 24 ]; then link_fail "min_link_tests.txt is below 24"; fi
if [ "$rc" -ne 0 ]; then link_fail "link project exited $rc: $(last_line "$dir/playwright-link.log")"; fi
if [ "$l_unexpected" -gt 0 ]; then link_fail "$l_unexpected link test(s) failed"; fi
if [ "$l_skipped" -gt 0 ] || [ "$l_flaky" -gt 0 ]; then link_fail "skipped or flaky link tests are not allowed"; fi
if [ "$l_total" -lt "$min_link" ] || [ "$l_expected" -lt "$min_link" ]; then
  link_fail "only $l_expected of the pinned $min_link link tests ran"
fi

# 11. protocol-2 verbs: summed over every simulator coverage file (plan 20 section 6.7 counting rule)
cov_n=$(ls "$dir"/coverage/cov.*.txt 2>/dev/null | wc -l)
if [ "$cov_n" -eq 0 ]; then link_fail "no coverage file in $dir/coverage"; fi
verbs_ok=0; first_missing=""
for v in hello profile.put profile.get profile.list profile.delete profile.apply profile.status profile.compile phase.set; do
  n=$(cat "$dir"/coverage/cov.*.txt | awk -F= -v k="verb.$v" '$1 == k { s += $2 } END { print s + 0 }')
  if [ "$n" -gt 0 ]; then verbs_ok=$((verbs_ok + 1)); elif [ -z "$first_missing" ]; then first_missing=$v; fi
done
keys="$keys verbs=$verbs_ok/9"
if [ -n "$first_missing" ]; then link_fail "verb not exercised: $first_missing"; fi

# 12. named screenshots of the link project: PNG files larger than 1,000 bytes, at least 8 names
shot_names=$(grep -E '^[A-Za-z0-9_.-]+$' studio/tools/link_shots.txt 2>/dev/null)
shot_count=$(printf '%s\n' "$shot_names" | grep -c .)
if [ "$shot_count" -lt 8 ]; then link_fail "link_shots.txt lists $shot_count names (at least 8 needed)"; fi
shots=0
for s in $shot_names; do
  f="$dir/playwright/$s"
  if [ -f "$f" ] && [ "$(stat -c %s "$f")" -gt 1000 ] && \
     [ "$(head -c 8 "$f" | od -An -tx1 | tr -d ' \n')" = 89504e470d0a1a0a ]; then
    shots=$((shots + 1))
  else
    link_fail "screenshot missing or not a PNG over 1000 bytes: $s"
  fi
done
keys="$keys shots=$shots"

# PASS: editor and link scopes both ran and passed
scope_keys="scope=editor+link link=PASS webserial=hardware-deferred"
status=PASS; code=0; msg=""
finish
