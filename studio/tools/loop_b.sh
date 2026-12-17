#!/usr/bin/env bash
# Loop B runner, editor scope (plan 18, section 6.9). Never installs or downloads. Writes
# <artifact dir>/summary.txt (status=, exit=, keys=, msg=) and exits 0 whenever it wrote it.
# The best result is PARTIAL: the device link is not built, so this never prints PASS.
set -u
if [ $# -ne 1 ] || [ "${1#/}" = "$1" ]; then
  echo "usage: loop_b.sh <absolute artifact dir>" >&2
  exit 2
fi
dir=$1
mkdir -p -- "$dir" || exit 2
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd) || exit 2
cd -- "$root" || exit 2

status=FAIL; code=1; keys=""; msg=""
finish() {
  {
    echo "status=$status"
    echo "exit=$code"
    echo "keys=$keys"
    echo "msg=$msg"
  } > "$dir/summary.txt"
  echo "loop B: $status scope=editor link=NOT-RUN${keys:+ $keys}${msg:+ ($msg)}"
  exit 0
}
last_line() { grep -v '^[[:space:]]*$' "$1" 2>/dev/null | tail -n 1; }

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

# 6. the page tests: JSON report, output under the artifact dir
rc=0
( cd studio && PLAYWRIGHT_JSON_OUTPUT_NAME="$dir/report.json" \
    npx playwright test --reporter=line,json --output "$dir/playwright" ) > "$dir/playwright.log" 2>&1 || rc=$?
if [ "$rc" -ne 0 ] && [ ! -s "$dir/report.json" ]; then
  status=FAIL; code=$rc; msg="no Playwright report (exit $rc): $(last_line "$dir/playwright.log")"; finish
fi
if [ ! -s "$dir/report.json" ]; then
  status=FAIL; code=1; msg="no Playwright report: $(last_line "$dir/playwright.log")"; finish
fi
# The suite size is pinned in one file; fewer tests than that (test.only, a dropped spec) is FAIL.
min_tests=$(tr -d '[:space:]' < studio/tools/min_tests.txt 2>/dev/null)
case $min_tests in ''|*[!0-9]*) status=FAIL; code=1; msg="studio/tools/min_tests.txt missing or not a number"; finish ;; esac
stats=$(node -e '
  const s = JSON.parse(require("fs").readFileSync(process.argv[1], "utf8")).stats;
  const f = ["expected", "unexpected", "skipped", "flaky"];
  if (!s || !f.every((k) => Number.isInteger(s[k]) && s[k] >= 0)) process.exit(1);
  console.log(f.map((k) => s[k]).join(" "));' "$dir/report.json" 2>/dev/null) || stats=""
if [ -z "$stats" ]; then
  status=FAIL; code=1; msg="Playwright report.json is truncated or has no stats"; finish
fi
read -r expected unexpected skipped flaky <<< "$stats"
total=$(( expected + unexpected + skipped + flaky ))
keys="$keys tests=$expected/$total min=$min_tests"
if [ "$rc" -ne 0 ]; then
  status=FAIL; code=$rc; msg="Playwright exited $rc"
elif [ "$unexpected" -gt 0 ]; then
  status=FAIL; code=1; msg="$unexpected test(s) failed"
elif [ "$skipped" -gt 0 ] || [ "$flaky" -gt 0 ]; then
  status=FAIL; code=1; msg="skipped or flaky tests are not allowed"
elif [ "$total" -lt "$min_tests" ] || [ "$expected" -lt "$min_tests" ]; then
  status=FAIL; code=1; msg="only $expected of the pinned $min_tests tests ran"
else
  status=PARTIAL; code=0; msg="editor scope only"
fi
finish
