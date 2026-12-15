#!/usr/bin/env python3
"""check_core_purity.py - purity rules P1-P10 for core/ (cycle 13, plan 13 section 6.11).

No argument:        run the self-test, then scan core/ (both must pass).
--root <dir>:       scan that tree only.
--selftest-only:    run the self-test only.

Python 3.8+, standard library only, plus the C++ compiler ($CXX, default g++) and binutils
`size` for P10.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

ALLOWED_DIRS = {"sig_model", "sig_compile", "sig_codec"}
ALLOWED_SYSTEM_INCLUDES = {"stdint.h", "stddef.h", "string.h", "type_traits", "algorithm"}
SOURCE_EXT = (".h", ".cpp")
FRAME_LIMIT = 512

# P7. Prefix entries match the start of an identifier; the rest match a whole identifier.
P7_PREFIX = ["ESP_", "esp_", "lv_", "LV_", "CONFIG_", "BOARD_", "gpio_", "__builtin_",
             "Arduino", "ARDUINO", "GPIO", "freertos", "FreeRTOS", "IRAM_ATTR", "DRAM_ATTR",
             "_Float", "__float", "_Decimal"]
P7_WHOLE = ["malloc", "calloc", "realloc", "free", "new", "delete", "strdup", "strndup",
            "wcsdup", "aligned_alloc", "posix_memalign", "memalign", "valloc", "pvalloc",
            "alloca", "asprintf", "vasprintf", "getline", "getdelim", "realpath", "fopen",
            "fmemopen", "open_memstream", "tmpfile", "make_unique", "make_shared", "allocator",
            "get_temporary_buffer", "stable_sort", "stable_partition", "inplace_merge",
            "float", "double", "float_t", "double_t",
            "virtual", "throw", "try", "catch", "printf", "thread_local", "mutable"]
# Words that are banned only as a std:: name (std::string, std::function, std::map, std::vector).
P7_STD = ["vector", "string", "function", "map"]

P8_FLOAT = re.compile(
    r"(?<![\w.])(?:(?:\d[\d']*\.[\d']*|\.\d[\d']*)(?:[eE][+-]?\d+)?|\d[\d']*[eE][+-]?\d+"
    r"|0[xX][0-9a-fA-F']*\.?[0-9a-fA-F']*[pP][+-]?\d+|\d[\d']*[fF])[fFlL]?(?![\w.])")
P8_SEPARATOR = re.compile(r"(?<=[0-9A-Za-z])'(?=[0-9A-Za-z])")

P9_TYPES = {"bool", "char", "int", "unsigned", "uint8_t", "uint16_t", "uint32_t", "uint64_t",
            "int8_t", "int16_t", "int32_t", "int64_t", "size_t"}

IDENT = re.compile(r"(?<![\w])[A-Za-z_]\w*")
INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*([<"])([^>"\n]*)[>"]', re.M)
PP_COND = re.compile(r"^[ \t]*#[ \t]*(if|ifdef|ifndef|elif|else|endif)\b", re.M)


def strip(text, keep_strings=False):
    """Remove comments, string literals and character literals; newlines are kept so line
    numbers survive. keep_strings keeps string and character literals (for #include "x")."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if c == "/" and nxt == "/":
            while i < n and text[i] != "\n":
                i += 1
        elif c == "/" and nxt == "*":
            i += 2
            while i < n and not (text[i] == "*" and i + 1 < n and text[i + 1] == "/"):
                out.append("\n" if text[i] == "\n" else " ")
                i += 1
            i += 2
            out.append(" ")
        elif c == '"' or (c == "'" and not (out and out[-1].isalnum() and nxt.isalnum())):
            q = c
            j = i + 1
            while j < n and text[j] != q and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            lit = text[i:j + 1]
            if keep_strings:
                out.append(lit)
            else:
                out.append(q + "".join("\n" if ch == "\n" else " " for ch in lit[1:-1]) + q)
            i = j + 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def line_of(text, pos):
    return text.count("\n", 0, pos) + 1


def first_line(text, pos):
    end = text.find("\n", pos)
    return text[pos:end if end >= 0 else len(text)].strip()


def p9_violations(code):
    """Yield (pos, reason) for each `static` token that is not an allowed form."""
    for m in re.finditer(r"(?<![\w])static(?![\w])", code):
        rest = code[m.end():]
        if re.match(r"\s+constexpr(?![\w])", rest):
            continue
        if re.match(r"\s+inline(?![\w])", rest):
            head = re.split(r"[;{=]", rest, maxsplit=1)[0]
            if "(" in head:
                continue
            yield m.start(), "static inline variable"
            continue
        mc = re.match(r"\s+const\s+([A-Za-z_]\w*)\s+[A-Za-z_]\w*", rest)
        if mc and mc.group(1) in P9_TYPES:
            head = re.split(r"[=;]", rest, maxsplit=1)[0]
            if not any(ch in head for ch in "*&("):
                continue
        yield m.start(), "static storage or plain static function"


def scan_text_rules(rel, text, add):
    code = strip(text)
    kept = strip(text, keep_strings=True)
    # P4 / P5 on the comment-free text with strings kept
    for m in INCLUDE.finditer(kept):
        kind, name = m.group(1), m.group(2)
        ln = line_of(kept, m.start())
        if kind == "<":
            if name not in ALLOWED_SYSTEM_INCLUDES:
                add(rel, ln, "P4", "#include <%s>" % name)
    # P6
    for m in PP_COND.finditer(code):
        add(rel, line_of(code, m.start()), "P6", "#%s" % m.group(1))
    # P7 (include lines are P4/P5 business)
    no_inc = INCLUDE.sub(lambda m: " " * len(m.group(0)), code)
    for m in IDENT.finditer(no_inc):
        w = m.group(0)
        hit = None
        for pre in P7_PREFIX:
            if w.startswith(pre):
                hit = w
                break
        if hit is None and w in P7_WHOLE:
            hit = w
        if hit is None and w in P7_STD and no_inc[max(0, m.start() - 5):m.start()] == "std::":
            hit = "std::" + w
        if hit:
            add(rel, line_of(no_inc, m.start()), "P7", hit)
    # P8
    for ln, line in enumerate(code.split("\n"), 1):
        for m in P8_FLOAT.finditer(line):
            add(rel, ln, "P8", "floating literal " + m.group(0))
        for m in P8_SEPARATOR.finditer(line):
            add(rel, ln, "P8", "digit separator")
    # P9
    for pos, why in p9_violations(code):
        add(rel, line_of(code, pos), "P9", why + ": " + first_line(code, pos))


def check_includes_resolve(root, rel, text, add):
    kept = strip(text, keep_strings=True)
    for m in INCLUDE.finditer(kept):
        if m.group(1) == '"':
            if not os.path.isfile(os.path.join(root, m.group(2))):
                add(rel, line_of(kept, m.start()), "P5", '#include "%s" does not resolve' % m.group(2))


def p10(root, cpps, add):
    cxx = os.environ.get("CXX", "g++")
    for tool in (cxx, "size"):
        if shutil.which(tool) is None:
            add("<tools>", 0, "P10", "tool missing: " + tool)
            return
    tmp = tempfile.mkdtemp(prefix="corepurity_")
    try:
        for n, rel in enumerate(cpps):
            obj = os.path.join(tmp, "%d.o" % n)
            cmd = [cxx, "-std=c++17", "-O2", "-fno-exceptions", "-fno-rtti", "-fno-pic",
                   "-fstack-usage", "-I" + root, "-c", os.path.join(root, rel), "-o", obj]
            r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               universal_newlines=True)
            if r.returncode != 0:
                add(rel, 0, "P10", "compile error: " + r.stderr.strip().split("\n")[0][:200])
                continue
            su = os.path.join(tmp, "%d.su" % n)
            if os.path.isfile(su):
                with open(su) as f:
                    for line in f:
                        parts = line.rstrip("\n").split("\t")
                        if len(parts) < 3:
                            continue
                        try:
                            nbytes = int(parts[1])
                        except ValueError:
                            add(rel, 0, "P10", "unparsable stack line: " + line.strip())
                            continue
                        kind = parts[2].strip()
                        if kind != "static":
                            add(rel, 0, "P10", "stack usage %s in %s" % (kind, parts[0]))
                        elif nbytes > FRAME_LIMIT:
                            add(rel, 0, "P10", "frame %d B > %d in %s" % (nbytes, FRAME_LIMIT, parts[0]))
            r = subprocess.run(["size", "-A", obj], stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               universal_newlines=True)
            if r.returncode != 0:
                add(rel, 0, "P10", "size failed: " + r.stderr.strip()[:200])
                continue
            for line in r.stdout.split("\n"):
                f = line.split()
                if len(f) >= 2 and f[0].startswith((".data", ".bss", ".tdata", ".tbss",
                                                    ".init_array", ".fini_array", ".ctors",
                                                    ".dtors")):
                    if f[1].isdigit() and int(f[1]) != 0:
                        add(rel, 0, "P10", "static storage: section %s is %s B" % (f[0], f[1]))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def scan(root):
    """Return (violations, file_count). A violation is (path, line, rule, text)."""
    viol = []

    def add(path, line, rule, text):
        viol.append((path, line, rule, text))

    # P1
    sources = []
    other_dirs = []
    if os.path.isdir(root):
        for dp, dns, fns in os.walk(root):
            dns.sort()
            rel_dir = os.path.relpath(dp, root)
            if rel_dir == ".":
                for d in dns:
                    if d not in ALLOWED_DIRS:
                        other_dirs.append(d)
            for fn in sorted(fns):
                rel = os.path.normpath(os.path.join(rel_dir, fn))
                if fn.endswith(SOURCE_EXT):
                    sources.append(rel)
                elif fn != "README.md":
                    add(rel, 0, "P3", "file type not allowed (only .h, .cpp, README.md)")
    if not sources:
        add(root, 0, "P1", "core/ must exist and hold at least one .h or .cpp")
    # P2
    for d in other_dirs:
        add(d, 0, "P2", "unknown directory: extend the purity rules through the architect")
    # text rules
    for rel in sources:
        with open(os.path.join(root, rel), "r", encoding="utf-8", errors="replace") as f:
            text = f.read()
        scan_text_rules(rel, text, add)
        check_includes_resolve(root, rel, text, add)
    # P10
    cpps = [r for r in sources if r.endswith(".cpp")]
    if cpps:
        p10(root, cpps, add)
    return viol, len(sources)


# ---- self-test ----------------------------------------------------------------------------------

CLEAN_H = """#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <type_traits>
#include <algorithm>
namespace sig {
// comment mentioning malloc, new, float, std::vector and #if is ignored
constexpr uint32_t kMask = 0x1E5u;
constexpr uint32_t kOther = 0x7AB1E5u;
constexpr uint32_t kCrc = 0xEDB88320u;
constexpr uint32_t kCycle = 65536u;
static constexpr uint16_t kTab[2] = {1, 2};
static const uint16_t kTable[3] = {1, 2, 3};
static_assert(sizeof(uint32_t) == 4, "malloc and 1.5 inside a string are ignored");
struct P { struct C { uint16_t teeth; } ch[3]; };
inline int firstTeeth(const P& p) noexcept { return p.ch[0].teeth + int(kTab[1]); }
static inline int twice(int x) noexcept { return 2 * x; }
inline char quote() noexcept { return '"'; }
}
"""
CLEAN_CPP = """#include "sig_model/Clean.h"
namespace sig {
int useIt(const P& p) noexcept {
  int s = firstTeeth(p) + twice(1) + int(kTable[2]);
  return s + int(static_cast<uint8_t>(s));
}
}
"""


def run_selftest():
    results = []  # (name, ok)
    base = tempfile.mkdtemp(prefix="corepurity_self_")
    counter = [0]

    def mk(files):
        counter[0] += 1
        root = os.path.join(base, "t%d" % counter[0])
        for rel, content in files.items():
            path = os.path.join(root, rel)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w") as f:
                f.write(content)
        os.makedirs(root, exist_ok=True)
        return root

    def expect_rule(name, rule, files):
        viol, _ = scan(mk(files))
        rules = {v[2] for v in viol}
        ok = rule in rules
        results.append((name, ok))
        if not ok:
            print("SELFTEST FAIL %s: expected rule %s, got %s" % (name, rule, sorted(rules)))

    def expect_clean(name, files):
        viol, _ = scan(mk(files))
        ok = not viol
        results.append((name, ok))
        if not ok:
            print("SELFTEST FAIL %s: expected no violation, got %s" % (name, viol))

    def hdr(body):
        return {"sig_model/X.h": "#pragma once\n#include <stdint.h>\n" + body + "\n"}

    def cpp(body):
        return {"sig_model/X.cpp": "#include <stdint.h>\n" + body + "\n"}

    # P1-P6
    expect_rule("P1 core missing", "P1", {})
    expect_rule("P1 core without sources", "P1", {"sig_model/README.md": "x"})
    expect_rule("P2 unknown directory", "P2", {"sig_model/X.h": "#pragma once\n", "app_core/Y.h": "#pragma once\n"})
    expect_rule("P3 other file type", "P3", {"sig_model/X.h": "#pragma once\n", "sig_model/notes.txt": "x"})
    expect_rule("P4 system include", "P4", hdr("#include <stdio.h>"))
    expect_rule("P4 vector include", "P4", hdr("#include <vector>"))
    expect_rule("P5 unresolved include", "P5", hdr('#include "sig_model/Missing.h"'))
    expect_rule("P6 #if", "P6", hdr("#if 1\n#endif"))
    expect_rule("P6 #ifdef", "P6", hdr("#ifdef X\n#endif"))
    # P7
    for word, body in [("malloc", "inline void* f() { return malloc(4); }"),
                       ("new", "inline int* f() { return new int; }"),
                       ("std::vector", "inline int f() { std::vector<int> v; return 0; }"),
                       ("virtual", "struct A { virtual void f(); };"),
                       ("float", "inline int f() { float x = 0; return int(x); }"),
                       ("double", "inline int f() { double x = 0; return int(x); }"),
                       ("strdup", "inline char* f(const char* s) { return strdup(s); }"),
                       ("__builtin_sqrt", "inline int f(int x) { return __builtin_sqrt(x); }"),
                       ("ESP_LOGI", "inline void f() { ESP_LOGI(0, 0); }"),
                       ("std::string", "inline int f() { std::string s; return 0; }")]:
        expect_rule("P7 " + word, "P7", hdr(body))
    # P8
    for lit in ["1.5", "1e3", "2.f", "0x1p3"]:
        expect_rule("P8 " + lit, "P8", hdr("constexpr int kX = int(%s);" % lit))
    expect_rule("P8 digit separator", "P8", hdr("constexpr int kX = 1'000;"))
    # P9
    expect_rule("P9 function-local static", "P9", hdr("inline int f() { static int n; return ++n; }"))
    expect_rule("P9 static inline variable", "P9", hdr("static inline int x;"))
    expect_rule("P9 static const pointer", "P9", hdr("static const char* p = 0;"))
    expect_rule("P9 plain static function", "P9", hdr("static int f() { return 1; }"))
    # P10
    expect_rule("P10 frame over 512", "P10",
                cpp("void ext(char*);\nvoid f() { char b[600]; ext(b); }"))
    expect_rule("P10 dynamic stack", "P10",
                cpp("void ext(char*);\nvoid f(int n) { char b[n]; ext(b); }"))
    expect_rule("P10 unnamed-namespace storage", "P10",
                cpp("namespace { int c; }\nint g() { return ++c; }"))
    expect_rule("P10 runtime-initialised static const", "P10",
                cpp("int ext();\nint h() { static const int v = ext(); return v; }"))
    expect_rule("P10 compile error", "P10", cpp("int f( {"))
    # comments and literals are ignored; the clean tree passes
    expect_clean("ignore banned words in comments and strings",
                 hdr('// malloc new float 1.5 #if\n/* virtual double 2.f */\n'
                     'constexpr const char* kS = "malloc 1.5 #if virtual";\n'
                     "constexpr char kC = 'x';"))
    expect_clean("clean tree", {"sig_model/Clean.h": CLEAN_H, "sig_model/Clean.cpp": CLEAN_CPP})
    # a rule violation in a clean tree is reported with a file, line and rule
    viol, _ = scan(mk({"sig_model/X.h": "#pragma once\n\n#if 1\n#endif\n"}))
    ok = any(v[0].endswith("X.h") and v[1] == 3 and v[2] == "P6" for v in viol)
    results.append(("violation carries file and line", ok))
    if not ok:
        print("SELFTEST FAIL violation carries file and line: %s" % viol)
    shutil.rmtree(base, ignore_errors=True)
    failures = sum(1 for _, ok in results if not ok)
    print("core-purity-selftest: %d checks, %d failure(s)" % (len(results), failures))
    return failures == 0


def run_scan(root):
    viol, nfiles = scan(root)
    for path, line, rule, text in viol:
        print("FAIL %s:%d %s %s" % (path, line, rule, text))
    print("core-purity: %d files, %d violation(s)" % (nfiles, len(viol)))
    return not viol


def main(argv):
    if len(argv) >= 2 and argv[1] == "--selftest-only":
        return 0 if run_selftest() else 1
    if len(argv) >= 3 and argv[1] == "--root":
        return 0 if run_scan(argv[2]) else 1
    if len(argv) == 1:
        here = os.path.dirname(os.path.abspath(__file__))
        root = os.path.join(os.path.dirname(here), "core")
        a = run_selftest()
        b = run_scan(root)
        return 0 if (a and b) else 1
    print("usage: check_core_purity.py [--root <dir> | --selftest-only]")
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
