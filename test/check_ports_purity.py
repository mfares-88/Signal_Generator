#!/usr/bin/env python3
"""check_ports_purity.py - purity rules Q1-Q5 for ports/ (cycle 15, plan 15 section 6.9).

ports/ holds header-only contracts that the platform implements. They may include core/ headers
(core never includes ports/). Rules:

  Q1  only .h files (and README.md); the directory exists and holds at least one header
  Q2  #include is <stddef.h>, <stdint.h>, or a quoted path that resolves under ports/ or core/
  Q3  the P7 word lists of check_core_purity.py, minus `virtual` (ports/ILog.h is an interface)
  Q4  no preprocessor conditionals (#if, #ifdef, #ifndef, #elif, #else, #endif)
  Q5  no data definitions: no namespace-scope object that is not constant, no static or
      mutable inline/extern object (the scanner helpers P9 of the core check are reused)
  Q6  every header compiles standalone, natively: g++ -std=c++17 -fsyntax-only -Wall -Wextra
      -Werror with include paths ports/ and core/ only, so a framework name (TaskHandle_t,
      Serial, MALLOC_CAP_SPIRAM, ...) that no included header declares is a compile error
  Q7  no pin constants: a pin/gpio-named identifier initialised with an integer, or
      `#define ...PIN.../...GPIO... <integer>` (GPIO numbers belong to boards/)

No argument:        run the self-test, then scan ports/ (both must pass).
--root <dir>:       scan that ports tree only (core headers are looked up in --core, default
                    ../core of the script).
--selftest-only:    run the self-test only.

Python 3.8+, standard library only.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)            # loop C runs this file with `python3 -I -S`
import check_core_purity as cp      # noqa: E402

ALLOWED_SYSTEM_INCLUDES = {"stddef.h", "stdint.h"}
P7_WHOLE = [w for w in cp.P7_WHOLE if w != "virtual"]

TYPE_KW = re.compile(r"^(struct|class|union|enum)(?![\w])")
FORWARD = re.compile(r"^(?:struct|class|union|enum)(?:\s+(?:class|struct))?\s+\w+\s*(?::\s*[\w:]+\s*)?(?:\{\})?$")
SKIP_START = re.compile(r"^(using|typedef|static_assert|template|friend|namespace)(?![\w])")


def data_definitions(code):
    """Yield (pos, text) for each namespace-scope statement that defines a mutable object.
    `code` is comment- and string-free text (cp.strip)."""
    i, n = 0, len(code)
    stmt_start = 0
    buf = []                         # statement text with skipped braces replaced by "{}"
    ns_depth = 0

    def skip_block(j):
        depth = 0
        while j < n:
            if code[j] == "{":
                depth += 1
            elif code[j] == "}":
                depth -= 1
                if depth == 0:
                    return j + 1
            j += 1
        return n

    while i < n:
        c = code[i]
        if c == "#":                                   # preprocessor line: not a statement
            e = code.find("\n", i)
            i = n if e < 0 else e
            continue
        if c == "{":
            head = "".join(buf).strip()
            if re.match(r"^(?:inline\s+)?namespace(?![\w])", head) or re.match(r"^extern\s*\"", head):
                ns_depth += 1
                buf = []
                stmt_start = i + 1
                i += 1
                continue
            end = skip_block(i)
            is_fn_body = bool(re.search(r"\)\s*(?:const|noexcept|override|final|volatile|\s)*(?:->\s*[\w:<>*&\s]+)?$", head))
            if is_fn_body and not TYPE_KW.match(head):
                buf = []                                # function definition ends here, no ';'
                stmt_start = end
                i = end
                continue
            buf.append("{}")
            i = end
            continue
        if c == "}":                                    # leaves a namespace
            ns_depth = max(0, ns_depth - 1)
            buf = []
            i += 1
            stmt_start = i
            continue
        if c == ";":
            stmt = " ".join("".join(buf).split())
            pos = stmt_start
            buf = []
            i += 1
            stmt_start = i
            if stmt and _is_data(stmt):
                yield pos, stmt
            continue
        buf.append(c)
        i += 1


def _is_data(stmt):
    if SKIP_START.match(stmt):
        return False
    if FORWARD.match(stmt):
        return False
    m = re.search(r"\(", stmt)
    if m and not re.match(r"\(\s*[\d'\"*&]", stmt[m.start():]):
        return False                                   # function declaration
    head = re.split(r"[={]", stmt, maxsplit=1)[0]
    if TYPE_KW.match(stmt):
        # `struct S { ... } name;` or `struct S name;`: a declarator follows the body or the tag
        tail = stmt.rsplit("}", 1)[1] if "}" in stmt else None
        if tail is not None and not tail.strip():
            return False
        head = tail if tail is not None else stmt
        if tail is None and re.match(r"^(?:struct|class|union|enum)\s+\w+$", stmt):
            return False
    return not cp._const_ok(head)

PIN_INIT = re.compile(r"\b\w*(?:pin|gpio)\w*\s*(?:=|\{)\s*\(?\s*-?\s*(?:0[xX][0-9a-fA-F]+|\d+)", re.I)
PIN_DEFINE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+\w*(?:pin|gpio)\w*[ \t]+\(?[ \t]*-?(?:0[xX][0-9a-fA-F]+|\d+)",
                        re.I | re.M)


def compile_header(root, core_root, rel):
    """Return None when the header compiles on its own, else the first compiler message."""
    src = '#include "%s"\n' % os.path.realpath(os.path.join(root, rel))
    cmd = ["g++", "-std=c++17", "-x", "c++", "-fsyntax-only", "-Wall", "-Wextra", "-Werror",
           "-I", root, "-I", core_root, "-"]
    try:
        r = subprocess.run(cmd, input=src, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                           universal_newlines=True)
    except OSError as e:
        return "g++ not runnable: %s" % e
    if r.returncode == 0:
        return None
    lines = [l for l in r.stderr.splitlines() if "error" in l] or r.stderr.splitlines() or ["failed"]
    return lines[0].strip()[:200]


def scan(root, core_root):
    """Return (violations, file_count). A violation is (path, line, rule, text)."""
    viol = []

    def add(path, line, rule, text):
        viol.append((path, line, rule, text))

    sources = []
    if os.path.isdir(root):
        for dp, dns, fns in os.walk(root):
            dns.sort()
            rel_dir = os.path.relpath(dp, root)
            for fn in sorted(fns):
                rel = os.path.normpath(os.path.join(rel_dir, fn))
                if fn.endswith(".h"):
                    sources.append(rel)
                elif fn != "README.md":
                    add(rel, 0, "Q1", "file type not allowed (only .h, README.md)")
    if not sources:
        add(root, 0, "Q1", "ports/ must exist and hold at least one .h")
    for rel in sources:
        with open(os.path.join(root, rel), "r", encoding="utf-8", errors="replace") as f:
            text = f.read()
        code = cp.strip(text)
        kept = cp.strip(text, keep_strings=True)
        # Q2
        for m in cp.INCLUDE_ANY.finditer(kept):
            if not cp.INCLUDE.match(m.group(0)):
                add(rel, cp.line_of(kept, m.start()), "Q2",
                    "include is not a literal <...> or \"...\": " + m.group(0).strip())
        for m in cp.INCLUDE.finditer(kept):
            kind, name = m.group(1), m.group(2)
            ln = cp.line_of(kept, m.start())
            if kind == "<":
                if name not in ALLOWED_SYSTEM_INCLUDES:
                    add(rel, ln, "Q2", "#include <%s>" % name)
                continue
            ok = False
            for top in (root, core_root):
                target = os.path.realpath(os.path.join(top, name))
                topr = os.path.realpath(top)
                if os.path.commonpath([target, topr]) == topr and os.path.isfile(target):
                    ok = True
            if not ok:
                add(rel, ln, "Q2", '#include "%s" does not resolve under ports/ or core/' % name)
        # Q4
        for m in cp.PP_COND.finditer(code):
            add(rel, cp.line_of(code, m.start()), "Q4", "#%s" % m.group(1))
        # Q3
        no_inc = cp.INCLUDE_ANY.sub(lambda m: " " * len(m.group(0)), code)
        for m in cp.IDENT.finditer(no_inc):
            w = m.group(0)
            hit = None
            for pre in cp.P7_PREFIX:
                if w.startswith(pre):
                    hit = w
                    break
            if hit is None and w in P7_WHOLE:
                hit = w
            if hit is None and w in cp.P7_STD and no_inc[max(0, m.start() - 5):m.start()] == "std::":
                hit = "std::" + w
            if hit:
                add(rel, cp.line_of(no_inc, m.start()), "Q3", hit)
        for m in cp.ATTR_NS.finditer(no_inc):
            add(rel, cp.line_of(no_inc, m.start()), "Q3", "attribute namespace " + m.group(0).strip())
        # Q5
        for pos, why in cp.p9_violations(code):
            add(rel, cp.line_of(code, pos), "Q5", why + ": " + cp.first_line(code, pos))
        for pos, why in cp.p9_inline_extern(code):
            add(rel, cp.line_of(code, pos), "Q5", why + ": " + cp.first_line(code, pos))
        for pos, stmt in data_definitions(code):
            add(rel, cp.line_of(code, pos), "Q5", "namespace-scope data definition: " + stmt[:80])
        # Q6
        err = compile_header(root, core_root, rel)
        if err:
            add(rel, 0, "Q6", "does not compile standalone: " + err)
        # Q7
        for m in PIN_INIT.finditer(code):
            add(rel, cp.line_of(code, m.start()), "Q7", "pin constant: " + m.group(0).strip())
        for m in PIN_DEFINE.finditer(code):
            add(rel, cp.line_of(code, m.start()), "Q7", "pin macro: " + m.group(0).strip())
    return viol, len(sources)


# ---- self-test ----------------------------------------------------------------------------------

CLEAN_H = """#pragma once
#include <stddef.h>
#include <stdint.h>
#include "app_core/Core.h"
#include "Other.h"
namespace ports {
// comment mentioning malloc, float and #if is ignored
constexpr uint32_t kMax = 4u;
const uint32_t kOther = 5u;
const char* const kName = "x";
extern const int kExt;
struct Pins { int8_t a; int8_t b; };
enum class Kind : uint8_t { A, B };
struct ILike {
  virtual void write(const char* bytes, size_t n) = 0;
 protected:
  ~ILike() = default;
};
struct Caps;
using Fn = void (*)(int);
typedef int Handle;
static_assert(sizeof(uint32_t) == 4, "x");
const Pins& pins();
bool call(const app::Thing& c, app::Thing* out);
inline int twice(int x) { return 2 * x; }
}  // namespace ports
"""


def run_selftest():
    results = []
    base = tempfile.mkdtemp(prefix="portspurity_self_")
    counter = [0]

    def mk(files, core_files=None):
        counter[0] += 1
        top = os.path.join(base, "t%d" % counter[0])
        root = os.path.join(top, "ports")
        core = os.path.join(top, "core")
        os.makedirs(root, exist_ok=True)
        os.makedirs(core, exist_ok=True)
        allf = {"core/app_core/Core.h": "#pragma once\nnamespace app { struct Thing { int x; }; }\n"}
        for rel, content in (core_files or {}).items():
            allf["core/" + rel] = content
        for rel, content in files.items():
            allf["ports/" + rel] = content
        for rel, content in allf.items():
            path = os.path.join(top, rel)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w") as f:
                f.write(content)
        return root, core

    def hdr(body):
        return {"X.h": "#pragma once\n#include <stdint.h>\n" + body + "\n"}

    def expect_rule(name, rule, files):
        root, core = mk(files)
        viol, _ = scan(root, core)
        rules = {v[2] for v in viol}
        ok = rule in rules
        results.append((name, ok))
        if not ok:
            print("SELFTEST FAIL %s: expected rule %s, got %s" % (name, rule, sorted(rules)))

    def expect_clean(name, files):
        root, core = mk(files)
        viol, _ = scan(root, core)
        ok = not viol
        results.append((name, ok))
        if not ok:
            print("SELFTEST FAIL %s: expected no violation, got %s" % (name, viol))

    # Q1
    expect_rule("Q1 ports missing", "Q1", {})
    expect_rule("Q1 source file", "Q1", {"X.h": "#pragma once\n", "X.cpp": "int f();\n"})
    expect_rule("Q1 other file type", "Q1", {"X.h": "#pragma once\n", "notes.txt": "x"})
    # Q2
    expect_rule("Q2 system include", "Q2", hdr("#include <stdio.h>"))
    expect_rule("Q2 string.h include", "Q2", hdr("#include <string.h>"))
    expect_rule("Q2 framework include", "Q2", hdr('#include "Arduino.h"'))
    expect_rule("Q2 unresolved quoted include", "Q2", hdr('#include "app_core/Missing.h"'))
    expect_rule("Q2 include escapes both roots", "Q2", hdr('#include "../../outside.h"'))
    expect_rule("Q2 include of a macro", "Q2", hdr("#include HEADER_NAME"))
    # Q3
    for word, body in [("malloc", "inline void* f() { return malloc(4); }"),
                       ("new", "inline int* f() { return new int; }"),
                       ("float", "inline int f() { float x = 0; return int(x); }"),
                       ("printf", "inline void f() { printf(\"x\"); }"),
                       ("std::vector", "inline int f() { std::vector<int> v; return 0; }"),
                       ("ESP_LOGI", "inline void f() { ESP_LOGI(0, 0); }"),
                       ("GPIO_NUM_3", "inline int f() { return GPIO_NUM_3; }"),
                       ("mutable", "struct A { mutable int x; };")]:
        expect_rule("Q3 " + word, "Q3", hdr(body))
    # Q4
    expect_rule("Q4 #if", "Q4", hdr("#if 1\n#endif"))
    expect_rule("Q4 #ifdef", "Q4", hdr("#ifdef X\n#endif"))
    expect_rule("Q4 #ifndef", "Q4", hdr("#ifndef X\n#endif"))
    # Q5
    expect_rule("Q5 plain variable", "Q5", hdr("namespace p { int g = 0; }"))
    expect_rule("Q5 variable without initialiser", "Q5", hdr("namespace p { int g; }"))
    expect_rule("Q5 pointer to const, mutable pointer", "Q5", hdr('namespace p { const char* g = "x"; }'))
    expect_rule("Q5 brace-initialised variable", "Q5", hdr("namespace p { int g{5}; }"))
    expect_rule("Q5 variable after struct body", "Q5", hdr("namespace p { struct S { int x; } s; }"))
    expect_rule("Q5 array", "Q5", hdr("namespace p { uint8_t buf[4]; }"))
    expect_rule("Q5 function pointer variable", "Q5", hdr("namespace p { void (*fp)(int) = 0; }"))
    expect_rule("Q5 static variable", "Q5", hdr("namespace p { static int g; }"))
    expect_rule("Q5 function-local static", "Q5", hdr("inline int f() { static int n; return ++n; }"))
    expect_rule("Q5 inline variable", "Q5", hdr("inline int g = 0;"))
    expect_rule("Q5 extern variable", "Q5", hdr("extern int g;"))
    expect_rule("Q5 variable after a function body", "Q5",
                hdr("namespace p { inline int f() { return 1; } int g = 3; }"))
    # Q6: framework names no included header declares
    for word, body in [("TaskHandle_t", "inline void f(TaskHandle_t h);"),
                       ("QueueHandle_t", "inline void f(QueueHandle_t h);"),
                       ("SemaphoreHandle_t", "inline void f(SemaphoreHandle_t h);"),
                       ("TickType_t", "inline TickType_t f();"),
                       ("portMAX_DELAY", "constexpr uint32_t kW = portMAX_DELAY;"),
                       ("vTaskDelay", "inline void f() { vTaskDelay(1); }"),
                       ("Serial", "inline void f() { Serial.begin(1); }"),
                       ("heap_caps_malloc", "inline void* f() { return heap_caps_malloc(4, 0); }"),
                       ("MALLOC_CAP_SPIRAM", "constexpr uint32_t kC = MALLOC_CAP_SPIRAM;")]:
        expect_rule("Q6 " + word, "Q6", hdr(body))
    expect_rule("Q6 syntax error", "Q6", hdr("inline int f( {"))
    # Q7: pin constants
    expect_rule("Q7 constexpr kPin", "Q7", hdr("constexpr int kPin = 17;"))
    expect_rule("Q7 gpio brace init", "Q7", hdr("constexpr int8_t kLedGpio{4};"))
    expect_rule("Q7 hex pin", "Q7", hdr("constexpr int kCapturePin = 0x11;"))
    expect_rule("Q7 define PIN", "Q7", hdr("#define CKP_PIN 17"))
    expect_rule("Q7 define GPIO", "Q7", hdr("#define LED_GPIO (4)"))
    # clean
    expect_clean("virtual interface, constants, declarations", {"X.h": CLEAN_H, "Other.h": "#pragma once\n"})
    expect_clean("banned words in comments and strings",
                 hdr('// malloc new float #if virtual\nconstexpr const char* const kS = "malloc #if";'))
    # the three real headers pass every rule
    real = os.path.join(os.path.dirname(HERE), "ports")
    real_core = os.path.join(os.path.dirname(HERE), "core")
    rv, rn = scan(real, real_core)
    ok = rn >= 3 and not rv
    results.append(("real ports headers are clean", ok))
    if not ok:
        print("SELFTEST FAIL real ports headers: %s" % rv)
    # a violation carries file, line and rule
    root, core = mk({"X.h": "#pragma once\n\n#if 1\n#endif\n"})
    viol, _ = scan(root, core)
    ok = any(v[0].endswith("X.h") and v[1] == 3 and v[2] == "Q4" for v in viol)
    results.append(("violation carries file and line", ok))
    if not ok:
        print("SELFTEST FAIL violation carries file and line: %s" % viol)
    shutil.rmtree(base, ignore_errors=True)
    failures = sum(1 for _, ok in results if not ok)
    print("ports-purity-selftest: %d checks, %d failure(s)" % (len(results), failures))
    return failures == 0


def run_scan(root, core_root):
    viol, nfiles = scan(root, core_root)
    for path, line, rule, text in viol:
        print("FAIL %s:%d %s %s" % (path, line, rule, text))
    print("ports-purity: %d files, %d violation(s)" % (nfiles, len(viol)))
    return not viol


def main(argv):
    root_default = os.path.join(os.path.dirname(HERE), "ports")
    core_default = os.path.join(os.path.dirname(HERE), "core")
    if len(argv) >= 2 and argv[1] == "--selftest-only":
        return 0 if run_selftest() else 1
    if len(argv) >= 3 and argv[1] == "--root":
        core = argv[4] if len(argv) >= 5 and argv[3] == "--core" else core_default
        return 0 if run_scan(argv[2], core) else 1
    if len(argv) == 1:
        a = run_selftest()
        b = run_scan(root_default, core_default)
        return 0 if (a and b) else 1
    print("usage: check_ports_purity.py [--root <dir> [--core <dir>] | --selftest-only]")
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
