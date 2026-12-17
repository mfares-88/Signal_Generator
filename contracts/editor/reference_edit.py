#!/usr/bin/env python3
"""Reference model of the editor core and of the interchange JSON v1 (plan 18, section 6).

Executable form of `contracts/editor/README.md` and `contracts/profile_json/README.md`.

What it is for
  * It is the ONLY generator of
      contracts/fixtures/edit_ops/edit_ops.json
      contracts/fixtures/profile_json/profile_json.json
      contracts/fixtures/profile_json/golden/<name>.json
    The C++ tests, the WASM fixture runner and the Playwright tests only compare against them.
  * Loop C runs it with --check-fixtures, so a hand-edited fixture fails the gate.

What it is not
  * It is not a second editor or codec for any product. Nothing ships it, nothing imports it.
  * It is not a template for the C++ code. It paints 65,536-entry level arrays, parses JSON
    into a tree and recurses; the core does none of that (purity rules, no heap, no recursion).
  * It does not use Python's `json` module to read profiles: that module accepts NaN, repeated
    members and lone surrogates. It has its own strict tokenizer and its own emitter. (`json`
    is imported inside --selfcheck only, as a cross-check of the emitter.)

The signal model itself (validation, level functions, compiler, record codec) is not repeated
here: this file loads `contracts/signal_model/reference_model.py`, the normative model.

Owner: the architect. A change here is a contract change (skill `architecture-contracts`).
Python 3.8+, standard library only. Paths are resolved from this file, so the current directory
does not matter (FILE = this file's path):

  python3 -I -S FILE --selfcheck               tokenizer cases, round trips, conversion claim,
                                               longest canonical text, fixture hashes
  python3 -I -S FILE --check-fixtures          the two fixtures and the golden files equal this model
  python3 -I -S FILE --emit edit_ops           fixture bytes on standard output
  python3 -I -S FILE --emit profile_json       fixture bytes on standard output
  python3 -I -S FILE --emit-golden <name>      one canonical text on standard output
  python3 -I -S FILE --write                   write the two fixtures and the golden files
"""
import hashlib
import os
import sys
import zlib

sys.dont_write_bytecode = True
import importlib.util   # noqa: E402  (after dont_write_bytecode on purpose)

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))


def _load_signal_reference():
    path = os.path.join(ROOT, "contracts", "signal_model", "reference_model.py")
    spec = importlib.util.spec_from_file_location("reference_model", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


R = _load_signal_reference()
SigError = R.SigError
ST = R.ST
assert (ST["JsonSyntax"], ST["JsonShape"], ST["JsonVersion"], ST["JsonTooLong"]) == (50, 51, 52, 53)

CYCLE = R.CYCLE
SYM, MISS, WIN = R.MODE_SYM, R.MODE_MISS, R.MODE_WIN
T, M, H = R.RUN_T, R.RUN_M, R.RUN_H
MAX_POOL = R.MAX_POOL

EDIT_FIXTURE = "contracts/fixtures/edit_ops/edit_ops.json"
JSON_FIXTURE = "contracts/fixtures/profile_json/profile_json.json"
GOLDEN_DIR = "contracts/fixtures/profile_json/golden"

# ---------------------------------------------------------------- interchange JSON v1

MAX_JSON_TEXT = 16384     # kMaxProfileJsonText
MAX_JSON_INPUT = 32768    # kMaxProfileJsonInput
MAX_DEPTH = 16            # open arrays and objects at one time

MODE_NAMES = ("symmetric", "missing", "windows")
SENSOR_NAMES = ("hall", "vr", "optical")
POLARITY_NAMES = ("normal", "inverted")
RUN_LETTERS = ("t", "m", "h")


def _fail(name):
    raise SigError(name)


def _jstr(b):
    """Canonical string: raw bytes, only the quotation mark and the reverse solidus escaped."""
    return b'"' + b.replace(b"\\", b"\\\\").replace(b'"', b'\\"') + b'"'


def _channel_json(c):
    if c is None:
        return b"    null"
    s = '{"mode": "%s", "sensor": "%s", "polarity": "%s", "invert": %s, "phase": %d' % (
        MODE_NAMES[c["mode"]], SENSOR_NAMES[c["sensor"]], POLARITY_NAMES[c["polarity"]],
        "true" if c["invert"] else "false", c["phase"])
    if c["mode"] in (SYM, MISS):
        s += ', "teeth": %d, "duty": [%d, %d]' % (c["teeth"], c["num"], c["den"])
        if c["mode"] == MISS:
            s += ', "runs": [%s]' % ", ".join('["%s", %d]' % (RUN_LETTERS[t], n) for t, n in c["runs"])
    else:
        s += ', "initial_high": %s, "edges": [%s]' % (
            "true" if c["initial_high"] else "false", ", ".join("%d" % e for e in c["edges"]))
    return ("    " + s + "}").encode("ascii")


def profile_to_json(p):
    """The one canonical text of a valid profile (12 lines, LF line ends)."""
    R.validate(p)
    out = [b"{", b'  "format": "siggen.profile",', b'  "version": 1,']
    for member in ("key", "name", "tags"):
        out.append(b'  "' + member.encode("ascii") + b'": ' + _jstr(p[member].encode("utf-8")) + b",")
    out.append(b'  "channels": [')
    text = b"\n".join(out) + b"\n" + b",\n".join(_channel_json(c) for c in p["ch"]) + b"\n  ]\n}\n"
    assert len(text) <= MAX_JSON_TEXT
    return text


# ---- strict tokenizer (RFC 8259) -> tree. Nodes: ("obj", [(name, node), ...]), ("arr", [node, ...]),
#      ("str", bytes), ("num", token bytes), ("lit", "true" | "false" | "null").

_WS = (0x20, 0x09, 0x0A, 0x0D)
_SIMPLE_ESCAPES = {0x22: 0x22, 0x5C: 0x5C, 0x2F: 0x2F, 0x62: 0x08, 0x66: 0x0C, 0x6E: 0x0A, 0x72: 0x0D, 0x74: 0x09}


def utf8_sequence_length(b, i):
    """Length of the well-formed UTF-8 sequence (RFC 3629) that starts at b[i]; 0 if there is none."""
    n = len(b)
    c = b[i]

    def cont(k, lo=0x80, hi=0xBF):
        return i + k < n and lo <= b[i + k] <= hi

    if c < 0x80:
        return 1
    if 0xC2 <= c <= 0xDF:
        return 2 if cont(1) else 0
    if c == 0xE0:
        return 3 if cont(1, 0xA0) and cont(2) else 0
    if 0xE1 <= c <= 0xEC or 0xEE <= c <= 0xEF:
        return 3 if cont(1) and cont(2) else 0
    if c == 0xED:
        return 3 if cont(1, 0x80, 0x9F) and cont(2) else 0
    if c == 0xF0:
        return 4 if cont(1, 0x90) and cont(2) and cont(3) else 0
    if 0xF1 <= c <= 0xF3:
        return 4 if cont(1) and cont(2) and cont(3) else 0
    if c == 0xF4:
        return 4 if cont(1, 0x80, 0x8F) and cont(2) and cont(3) else 0
    return 0


def _utf8_encode(cp):
    if cp < 0x80:
        return bytes((cp,))
    if cp < 0x800:
        return bytes((0xC0 | (cp >> 6), 0x80 | (cp & 0x3F)))
    if cp < 0x10000:
        return bytes((0xE0 | (cp >> 12), 0x80 | ((cp >> 6) & 0x3F), 0x80 | (cp & 0x3F)))
    return bytes((0xF0 | (cp >> 18), 0x80 | ((cp >> 12) & 0x3F), 0x80 | ((cp >> 6) & 0x3F), 0x80 | (cp & 0x3F)))


def _hex4(b, i):
    if i + 4 > len(b):
        _fail("JsonSyntax")
    v = 0
    for c in b[i:i + 4]:
        if 0x30 <= c <= 0x39:
            d = c - 0x30
        elif 0x41 <= c <= 0x46:
            d = c - 0x41 + 10
        elif 0x61 <= c <= 0x66:
            d = c - 0x61 + 10
        else:
            _fail("JsonSyntax")
        v = v * 16 + d
    return v, i + 4


def _skip_ws(b, i):
    while i < len(b) and b[i] in _WS:
        i += 1
    return i


def _parse_string(b, i):
    """b[i] is the opening quotation mark. Returns (decoded bytes, index after the closing mark)."""
    n = len(b)
    i += 1
    out = bytearray()
    while True:
        if i >= n:
            _fail("JsonSyntax")
        c = b[i]
        if c == 0x22:
            return bytes(out), i + 1
        if c < 0x20:
            _fail("JsonSyntax")
        if c == 0x5C:
            i += 1
            if i >= n:
                _fail("JsonSyntax")
            e = b[i]
            if e in _SIMPLE_ESCAPES:
                out.append(_SIMPLE_ESCAPES[e])
                i += 1
            elif e == 0x75:
                cp, i = _hex4(b, i + 1)
                if 0xDC00 <= cp <= 0xDFFF:
                    _fail("JsonSyntax")
                if 0xD800 <= cp <= 0xDBFF:
                    if b[i:i + 2] != b"\\u":
                        _fail("JsonSyntax")
                    lo, i = _hex4(b, i + 2)
                    if not 0xDC00 <= lo <= 0xDFFF:
                        _fail("JsonSyntax")
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00)
                out += _utf8_encode(cp)
            else:
                _fail("JsonSyntax")
        elif c < 0x80:
            out.append(c)
            i += 1
        else:
            k = utf8_sequence_length(b, i)
            if k == 0:
                _fail("JsonSyntax")
            out += b[i:i + k]
            i += k


def _digits(b, i):
    j = i
    while j < len(b) and 0x30 <= b[j] <= 0x39:
        j += 1
    if j == i:
        _fail("JsonSyntax")
    return j


def _parse_number(b, i):
    n = len(b)
    s = i
    if b[i] == 0x2D:
        i += 1
        if i >= n:
            _fail("JsonSyntax")
    if b[i] == 0x30:
        i += 1
    elif 0x31 <= b[i] <= 0x39:
        i = _digits(b, i)
    else:
        _fail("JsonSyntax")
    if i < n and b[i] == 0x2E:
        i = _digits(b, i + 1)
    if i < n and b[i] in (0x65, 0x45):
        i += 1
        if i < n and b[i] in (0x2B, 0x2D):
            i += 1
        i = _digits(b, i)
    return ("num", bytes(b[s:i])), i


def _parse_value(b, i, depth):
    n = len(b)
    if i >= n:
        _fail("JsonSyntax")
    c = b[i]
    if c == 0x7B or c == 0x5B:
        if depth + 1 > MAX_DEPTH:
            _fail("JsonSyntax")
        close = 0x7D if c == 0x7B else 0x5D
        items = []
        i = _skip_ws(b, i + 1)
        if i < n and b[i] == close:
            return (("obj" if c == 0x7B else "arr"), items), i + 1
        while True:
            if c == 0x7B:
                if i >= n or b[i] != 0x22:
                    _fail("JsonSyntax")
                name, i = _parse_string(b, i)
                i = _skip_ws(b, i)
                if i >= n or b[i] != 0x3A:
                    _fail("JsonSyntax")
                i = _skip_ws(b, i + 1)
                v, i = _parse_value(b, i, depth + 1)
                items.append((name, v))
            else:
                v, i = _parse_value(b, i, depth + 1)
                items.append(v)
            i = _skip_ws(b, i)
            if i >= n:
                _fail("JsonSyntax")
            if b[i] == close:
                return (("obj" if c == 0x7B else "arr"), items), i + 1
            if b[i] != 0x2C:
                _fail("JsonSyntax")
            i = _skip_ws(b, i + 1)
    if c == 0x22:
        s, i = _parse_string(b, i)
        return ("str", s), i
    if c == 0x2D or 0x30 <= c <= 0x39:
        return _parse_number(b, i)
    for word in (b"true", b"false", b"null"):
        if b[i:i + len(word)] == word:
            return ("lit", word.decode("ascii")), i + len(word)
    _fail("JsonSyntax")


def parse_json(text):
    """J3: the whole text is one value with optional white space around it."""
    i = _skip_ws(text, 0)
    v, i = _parse_value(text, i, 0)
    i = _skip_ws(text, i)
    if i != len(text):
        _fail("JsonSyntax")
    return v


# ---- shape walk (J4a, J4b), in document order

ROOT_MEMBERS = (b"format", b"version", b"key", b"name", b"tags", b"channels")
CHANNEL_MEMBERS = (b"mode", b"sensor", b"polarity", b"invert", b"phase", b"teeth", b"duty", b"runs",
                   b"initial_high", b"edges")
_COMMON = {b"mode", b"sensor", b"polarity", b"invert", b"phase"}
MODE_MEMBERS = {
    SYM: _COMMON | {b"teeth", b"duty"},
    MISS: _COMMON | {b"teeth", b"duty", b"runs"},
    WIN: _COMMON | {b"initial_high", b"edges"},
}


def _index(node, limit=65535):
    """An index number: a token 0|[1-9][0-9]* with a value <= limit. Anything else: JsonShape."""
    if node[0] != "num":
        _fail("JsonShape")
    t = node[1]
    if not t.isdigit() or len(t) > 5 or int(t) > limit:
        _fail("JsonShape")
    return int(t)


def _name_of(node, names, status):
    if node[0] != "str":
        _fail("JsonShape")
    try:
        return names.index(node[1].decode("utf-8"))
    except ValueError:
        _fail(status)


def _bool(node):
    if node[0] != "lit" or node[1] == "null":
        _fail("JsonShape")
    return node[1] == "true"


def _walk_channel(node, pool):
    c = R.channel()
    mode = None
    seen = set()
    for name, v in node[1]:
        if name not in CHANNEL_MEMBERS:
            _fail("JsonShape")
        if name in seen:
            _fail("JsonShape")
        if name in (b"runs", b"edges") and (b"runs" in seen or b"edges" in seen):
            _fail("JsonShape")
        seen.add(name)
        if name == b"mode":
            mode = _name_of(v, MODE_NAMES, "BadMode")
        elif name == b"sensor":
            c["sensor"] = _name_of(v, SENSOR_NAMES, "BadSensor")
        elif name == b"polarity":
            c["polarity"] = _name_of(v, POLARITY_NAMES, "BadSensor")
        elif name == b"invert":
            c["invert"] = _bool(v)
        elif name == b"initial_high":
            c["initial_high"] = _bool(v)
        elif name == b"phase":
            c["phase"] = _index(v)
        elif name == b"teeth":
            c["teeth"] = _index(v)
        elif name == b"duty":
            if v[0] != "arr" or len(v[1]) != 2:
                _fail("JsonShape")
            c["num"], c["den"] = _index(v[1][0], 255), _index(v[1][1], 255)
        elif name == b"runs":
            if v[0] != "arr":
                _fail("JsonShape")
            for pair in v[1]:
                if pair[0] != "arr" or len(pair[1]) < 1:
                    _fail("JsonShape")
                letter = _name_of(pair[1][0], RUN_LETTERS, "BadRuns")
                if len(pair[1]) < 2:
                    _fail("JsonShape")
                count = _index(pair[1][1])
                if not 1 <= count <= 16383:
                    _fail("BadRuns")
                if len(pair[1]) > 2:
                    _fail("JsonShape")
                if pool[0] >= MAX_POOL:
                    _fail("PoolOverflow")
                pool[0] += 1
                c["runs"].append((letter, count))
        else:
            if v[0] != "arr":
                _fail("JsonShape")
            for e in v[1]:
                edge = _index(e)
                if pool[0] >= MAX_POOL:
                    _fail("PoolOverflow")
                pool[0] += 1
                c["edges"].append(edge)
    if mode is None or seen != MODE_MEMBERS[mode]:
        _fail("JsonShape")
    c["mode"] = mode
    return c


def profile_from_json(text):
    """Returns the profile, or raises SigError. First failing check wins (J1 to J5)."""
    if text is None:
        _fail("BadArgument")
    if len(text) > MAX_JSON_INPUT:
        _fail("JsonTooLong")
    root = parse_json(text)
    if root[0] != "obj":
        _fail("JsonShape")
    for name, v in root[1]:                                    # J4a: whatever the member order
        if name == b"format" and v != ("str", b"siggen.profile"):
            _fail("JsonVersion")
        if name == b"version" and v != ("num", b"1"):
            _fail("JsonVersion")
    strings = {}
    chs = [None, None, None]
    pool = [0]
    seen = set()
    for name, v in root[1]:                                    # J4b: document order
        if name not in ROOT_MEMBERS:
            _fail("JsonShape")
        if name in seen:
            _fail("JsonShape")
        seen.add(name)
        if name in (b"format", b"version"):
            continue
        if name == b"channels":
            if v[0] != "arr":
                _fail("JsonShape")
            for k, e in enumerate(v[1]):
                if k >= 3:
                    _fail("JsonShape")
                if e == ("lit", "null"):
                    continue
                if e[0] != "obj":
                    _fail("JsonShape")
                chs[k] = _walk_channel(e, pool)
            if len(v[1]) < 3:
                _fail("JsonShape")
            continue
        if v[0] != "str":
            _fail("JsonShape")
        if name == b"key":
            R.check_key_bytes(v[1])
        else:
            R.check_text_bytes(v[1])
        strings[name] = v[1]
    if len(seen) != len(ROOT_MEMBERS):
        _fail("JsonShape")
    p = dict(key=strings[b"key"].decode("ascii"), name=strings[b"name"].decode("utf-8"),
             tags=strings[b"tags"].decode("utf-8"), ch=chs)
    R.validate(p)                                              # J5
    return p


def json_status(text):
    try:
        profile_from_json(text)
        return "Ok"
    except SigError as e:
        return e.name


# ---------------------------------------------------------------- editing operations (6.3)

OP = dict(SetEnabled=0, SetMode=1, SetTeeth=2, SetDuty=3, SetPhase=4, SetInvert=5, SetSensor=7,
          RunInsert=8, RunSet=9, RunDelete=10, PaintLevel=12, EdgeMove=14, SetKey=16, SetName=17)
OP_CODES = set(OP.values())
MIN_WINDOW_UNITS = (4, 2, 2)      # kMinWindowUnitsCkp, kMinWindowUnitsCmp (CMP1, CMP2)
HISTORY_SNAPSHOTS = 33


def default_profile():
    return R.profile("untitled", ckp=R.channel(SYM, teeth=60, num=1, den=2))


def clone(p):
    return dict(key=p["key"], name=p["name"], tags=p["tags"],
                ch=[None if c is None else dict(c, runs=list(c["runs"]), edges=list(c["edges"]))
                    for c in p["ch"]])


def pool_used(p):
    return sum(len(c["runs"]) + len(c["edges"]) for c in p["ch"] if c is not None)


def level_without_phase(c):
    """Level of one channel over its own domain, before phase and invert (65,536 entries)."""
    return R.domain_level(dict(c, phase=0))


def edges_of_level(lv):
    """Normal form: every unit where the level differs from the unit before it, cyclically."""
    return [u for u in range(CYCLE) if lv[u] != lv[u - 1]], bool(lv[CYCLE - 1])


def domain_edges(p, ch):
    if ch >= 3 or p["ch"][ch] is None:
        _fail("BadArgument")
    return edges_of_level(level_without_phase(p["ch"][ch]))


def windows_too_fine(p, ch):
    if ch >= 3 or p["ch"][ch] is None or p["ch"][ch]["mode"] != WIN:
        return False
    e = p["ch"][ch]["edges"]
    if len(e) < 2:
        return False
    pairs = list(zip(e, e[1:])) + [(e[-1], e[0] + CYCLE)]
    return any(b - a < MIN_WINDOW_UNITS[ch] for a, b in pairs)


def fine_mask(p):
    return sum(1 << i for i in range(3) if windows_too_fine(p, i))


def vr_check(p):
    """Status name: the first refusal of the three VR compiles a device could select, else Ok."""
    for i, opt in ((0, dict(vr_ckp=True)), (1, dict(vr_cam=1)), (2, dict(vr_cam=2))):
        if p["ch"][i] is None:
            continue
        try:
            R.compile_profile(p, **opt)
        except SigError as e:
            return e.name
    return "Ok"


def _candidate(p, code, ch, index, a, b, c, text):
    R.validate(p)                                              # rule 1
    if code not in OP_CODES:                                   # rule 2
        _fail("BadArgument")
    q = clone(p)
    if code == OP["SetKey"]:
        R.check_key_bytes(text)
        q["key"] = text.decode("ascii")
        R.validate(q)
        return q
    if code == OP["SetName"]:
        R.check_text_bytes(text)
        q["name"] = text.decode("utf-8")
        R.validate(q)
        return q
    if ch >= 3:
        _fail("BadArgument")
    cc = q["ch"][ch]
    if code == OP["SetEnabled"]:
        if a > 1:
            _fail("BadArgument")
        if a == (1 if cc is not None else 0):
            return q
        q["ch"][ch] = R.channel(SYM, teeth=60 if ch == 0 else 1, num=1, den=2) if a else None
        R.validate(q)
        return q
    if cc is None:
        _fail("BadArgument")
    mode = cc["mode"]
    free = MAX_POOL - pool_used(q)
    if code == OP["SetMode"]:
        if a > 2:
            _fail("BadMode")
        if a == mode:
            return q
        if mode == WIN:
            _fail("BadMode")
        if a == MISS:
            if cc["teeth"] > 16383:
                _fail("BadRuns")
            if free < 1:
                _fail("PoolOverflow")
            cc.update(mode=MISS, runs=[(T, cc["teeth"])])
        elif a == SYM:
            if any(t != T for t, _ in cc["runs"]):
                _fail("BadMode")
            cc.update(mode=SYM, runs=[])
        else:
            edges, initial = edges_of_level(level_without_phase(cc))
            if len(edges) > free + len(cc["runs"]):
                _fail("PoolOverflow")
            cc.update(mode=WIN, teeth=0, num=0, den=0, runs=[], edges=edges, initial_high=initial)
    elif code == OP["SetTeeth"]:
        if mode != SYM:
            _fail("BadMode")
        if a > 65535:
            _fail("BadTeeth")
        cc["teeth"] = a
    elif code == OP["SetDuty"]:
        if mode == WIN:
            _fail("BadMode")
        if a > 255 or b > 255:
            _fail("BadDuty")
        cc["num"], cc["den"] = a, b
    elif code == OP["SetPhase"]:
        if a > 65535:
            _fail("BadArgument")
        cc["phase"] = a
    elif code == OP["SetInvert"]:
        if a > 1:
            _fail("BadArgument")
        cc["invert"] = bool(a)
    elif code == OP["SetSensor"]:
        if a > 255 or b > 255:
            _fail("BadSensor")
        cc["sensor"], cc["polarity"] = a, b
    elif code in (OP["RunInsert"], OP["RunSet"], OP["RunDelete"]):
        if mode != MISS:
            _fail("BadMode")
        if index > len(cc["runs"]) or (code != OP["RunInsert"] and index == len(cc["runs"])):
            _fail("BadArgument")
        if code != OP["RunDelete"] and (a > 2 or not 1 <= b <= 16383):
            _fail("BadRuns")
        if code == OP["RunInsert"]:
            if free < 1:
                _fail("PoolOverflow")
            cc["runs"].insert(index, (a, b))
        elif code == OP["RunSet"]:
            cc["runs"][index] = (a, b)
        else:
            del cc["runs"][index]
        cc["teeth"] = sum(n for _, n in cc["runs"])
    elif code == OP["PaintLevel"]:
        if mode != WIN:
            _fail("BadMode")
        if not (a < b <= CYCLE) or c > 1:
            _fail("BadArgument")
        lv = level_without_phase(cc)                           # brute force on the level array
        for u in range(a, b):
            lv[u] = c
        edges, initial = edges_of_level(lv)
        if len(edges) > free + len(cc["edges"]):
            _fail("PoolOverflow")
        cc.update(edges=edges, initial_high=initial)
    else:                                                      # EdgeMove
        if mode != WIN:
            _fail("BadMode")
        if index >= len(cc["edges"]) or a > 65535:
            _fail("BadArgument")
        cc["edges"][index] = a
    R.validate(q)                                              # rule 4
    if code in (OP["PaintLevel"], OP["EdgeMove"]) and windows_too_fine(q, ch):
        _fail("TooFine")                                       # editor minimum (D18)
    return q


def apply(p, code, ch=0, index=0, a=0, b=0, c=0, text=b""):
    """Returns (status name, resulting profile). `p` is never modified; on a refusal it is returned."""
    try:
        return "Ok", _candidate(p, code, ch, index, a, b, c, text)
    except SigError as e:
        return e.name, p


class Session:
    """6.4: snapshot history, 33 snapshots."""

    def __init__(self, cap=HISTORY_SNAPSHOTS):
        self.cap = cap
        self.work = default_profile()
        self.hist = [self.work]
        self.pos = 0
        self.revision = 1

    def load(self, p):
        try:
            R.validate(p)
        except SigError as e:
            return e.name
        self.work = clone(p)
        self.hist = [self.work]
        self.pos = 0
        self.revision += 1
        return "Ok"

    def do(self, code, ch=0, index=0, a=0, b=0, c=0, text=b""):
        st, q = apply(self.work, code, ch, index, a, b, c, text)
        if st != "Ok":
            return st
        if R.encode(q) == R.encode(self.hist[self.pos]):
            return "Ok"
        self.hist = self.hist[:self.pos + 1]
        if len(self.hist) == self.cap:
            self.hist.pop(0)
        self.hist.append(q)
        self.pos = len(self.hist) - 1
        self.work = q
        self.revision += 1
        return "Ok"

    def can_undo(self):
        return self.pos > 0

    def can_redo(self):
        return self.pos + 1 < len(self.hist)

    def undo(self):
        if not self.can_undo():
            return False
        self.pos -= 1
        self.work = self.hist[self.pos]
        self.revision += 1
        return True

    def redo(self):
        if not self.can_redo():
            return False
        self.pos += 1
        self.work = self.hist[self.pos]
        self.revision += 1
        return True


# ---------------------------------------------------------------- view and tool (6.5)

def domain_degrees(ch):
    return 360 if ch == 0 else (720 if ch < 3 else 0)


def snap_units(ch, raw, mode):
    raw = min(raw, CYCLE)
    d = domain_degrees(ch)
    if mode not in (1, 2, 3) or d == 0:
        return raw
    div = (2 * d, d, d // 5)[mode - 1]
    k = (raw * div + 32768) // CYCLE
    return CYCLE if k == div else R.bam(k, div)


def units_from_mdeg(ch, mdeg):
    d = domain_degrees(ch)
    if d == 0:
        return 0
    mdeg = min(mdeg, d * 1000)
    return (mdeg * CYCLE + d * 500) // (d * 1000)


def mdeg_from_units(ch, units):
    return (min(units, CYCLE) * domain_degrees(ch) * 1000 + 32768) // CYCLE


def hit_edge(p, ch, raw, tolerance):
    if ch >= 3 or p["ch"][ch] is None or p["ch"][ch]["mode"] != WIN:
        return -1
    best, best_d = -1, None
    for i, e in enumerate(p["ch"][ch]["edges"]):
        d = abs(e - raw)
        if d <= tolerance and (best_d is None or d < best_d):
            best, best_d = i, d
    return best


def session_drag(s, tool, snap, ch, raw_down, raw_up, tolerance):
    if ch >= 3 or tool > 2 or snap > 3 or raw_down > CYCLE or raw_up > CYCLE:
        return "BadArgument"
    if tool in (0, 1):
        x, y = snap_units(ch, raw_down, snap), snap_units(ch, raw_up, snap)
        lo, hi = min(x, y), max(x, y)
        if lo == hi:
            return "Ok"
        return s.do(OP["PaintLevel"], ch, 0, lo, hi, 1 if tool == 0 else 0)
    i = hit_edge(s.work, ch, raw_down, tolerance)
    if i < 0:
        return "Ok"
    return s.do(OP["EdgeMove"], ch, i, min(snap_units(ch, raw_up, snap), 65535))


def deg_text(ch, units):
    """Decimal degrees a user types to get exactly `units` through unitsFromMilliDeg."""
    m = mdeg_from_units(ch, units)
    assert units_from_mdeg(ch, m) == units
    s = "%d.%03d" % (m // 1000, m % 1000)
    return s.rstrip("0").rstrip(".")


# ---------------------------------------------------------------- compile summary

_SUMMARY_CACHE = {}


def summary(p):
    """(cycle_deg, events, crc text, min_gap, vr status name, fine mask) of the default compile."""
    key = R.encode(p)
    if key not in _SUMMARY_CACHE:
        deg, ev = R.compile_profile(p)
        assert R.check_events(ev)
        n = len(ev)
        gap = CYCLE if n < 2 else min((ev[(i + 1) % n][0] - ev[i][0]) % CYCLE for i in range(n))
        _SUMMARY_CACHE[key] = (deg, n, "%08x" % zlib.crc32(R.events_bytes(ev)), gap, vr_check(p), fine_mask(p))
    return _SUMMARY_CACHE[key]


def summary_text(p):
    return "cycle=%d events=%d crc=%s mingap=%d vr=%s fine=%d" % summary(p)


# ---------------------------------------------------------------- profiles used by the fixtures

def extra_golden():
    """Six profiles added to the 13 golden profiles of plan 13."""
    g = [("default_profile", default_profile())]
    g.append(("all_sensors", R.profile("all_sensors", "Hall, VR, optical", "sensors",
              ckp=R.channel(SYM, teeth=36, num=1, den=2, sensor=1, polarity=1),
              cmp1=R.channel(WIN, edges=[0, 16384]),
              cmp2=R.channel(MISS, teeth=4, num=1, den=4, runs=[(T, 3), (H, 1)], sensor=2, polarity=1,
                             invert=True))))
    g.append(("max_edges", R.profile("max_edges_" + "e" * 53, "é" * 31 + "x", "t" * 63,
              ckp=R.channel(SYM, teeth=1, num=1, den=2),
              cmp1=R.channel(WIN, edges=[10000 + 100 * k for k in range(512)]))))
    ckp_runs = [((T, M, H)[k % 3], 100 if k < 62 else 10) for k in range(255)]
    cam_runs = [((T, H, M)[k % 3], 100 if k < 153 else 10) for k in range(255)]
    g.append(("max_runs", R.profile("max_runs_" + "r" * 54, '"' * 63, "\\" * 63,
              ckp=R.channel(MISS, teeth=sum(n for _, n in ckp_runs), num=1, den=2, runs=ckp_runs),
              cmp1=R.channel(MISS, teeth=sum(n for _, n in cam_runs), num=1, den=2, runs=cam_runs,
                             phase=65535, sensor=2, polarity=1),
              cmp2=R.channel(WIN, edges=[10000, 20000], phase=65535, sensor=2, polarity=1,
                             initial_high=True))))
    g.append(("max_text", R.profile("K" * 63, "\\" * 63, '"' * 63,
              ckp=R.channel(SYM, teeth=60, num=1, den=2))))
    g.append(("escaped_text", R.profile("escaped_text", 'say "60-2" \\ <é> / ok', 'a\\b,"c"',
              ckp=R.channel(SYM, teeth=60, num=1, den=2))))
    return g


def all_golden():
    return R.golden_profiles() + extra_golden()


def gold(name):
    return dict(all_golden())[name]


def _sym60():
    return R.channel(SYM, teeth=60, num=1, den=2)


def base_profiles():
    """Profiles the operation, drag and view rows start from."""
    b = {}
    b["D"] = default_profile()
    b["G60"] = gold("sixty_minus_two_halfmoon")
    b["NGC"] = gold("ngc_held_high")
    b["THREE"] = gold("three_channels")
    b["CWIN"] = gold("crank_windows")
    b["WRAPINV"] = gold("wrap_window_inverted")
    b["CW0"] = R.profile("crank_blank", ckp=R.channel(WIN, edges=[]))
    b["CW1"] = R.profile("crank_one", ckp=R.channel(WIN, edges=[1000, 2000]))
    b["CW3"] = R.profile("crank_near_zero", ckp=R.channel(WIN, edges=[3, 1000]))
    b["CAM0"] = R.profile("cam_blank", ckp=_sym60(), cmp1=R.channel(WIN, edges=[]))
    b["CAM1"] = R.profile("cam_one", ckp=_sym60(), cmp1=R.channel(WIN, edges=[8192, 16384]))
    b["CAMT"] = R.profile("cam_tie", ckp=_sym60(), cmp1=R.channel(WIN, edges=[1000, 1200]))
    b["CAMS"] = R.profile("cam_sym", ckp=_sym60(), cmp1=R.channel(SYM, teeth=1, num=1, den=2))
    b["CAM510"] = R.profile("cam_510", ckp=_sym60(), cmp1=R.channel(
        WIN, edges=[1000 + 100 * k + o for k in range(255) for o in (0, 50)]))
    b["PF_E"] = R.profile("pool_full_edges", ckp=_sym60(),
                          cmp1=R.channel(WIN, edges=[128 * k + o for k in range(256) for o in (0, 64)]),
                          cmp2=R.channel(SYM, teeth=1, num=1, den=2))
    b["PF_R"] = R.profile("pool_full_runs",
                          ckp=R.channel(MISS, teeth=60, num=1, den=2, runs=[(T, 58), (M, 2)]),
                          cmp1=R.channel(WIN, edges=[1000 + 100 * k + o for k in range(255) for o in (0, 50)]))
    b["PF_X"] = R.profile("pool_swap",
                          ckp=R.channel(MISS, teeth=2, num=1, den=2, runs=[(T, 1), (M, 1)]),
                          cmp1=R.channel(WIN, edges=[1000 + 100 * k + o for k in range(255) for o in (0, 50)]))
    b["ALLT"] = R.profile("all_t", ckp=R.channel(MISS, teeth=60, num=1, den=2, runs=[(T, 60)]))
    b["TWOT"] = R.profile("two_t", ckp=R.channel(MISS, teeth=60, num=1, den=2, runs=[(T, 30), (T, 30)]))
    b["HELD"] = R.profile("held", ckp=R.channel(MISS, teeth=60, num=1, den=2, runs=[(T, 58), (H, 2)]))
    b["ONLYH"] = R.profile("only_h", ckp=R.channel(MISS, teeth=5, num=1, den=2, runs=[(H, 5)]))
    b["ONLYM"] = R.profile("only_m", ckp=R.channel(MISS, teeth=5, num=1, den=2, runs=[(M, 5)]))
    b["CAMBIG"] = R.profile("cam_big", ckp=_sym60(), cmp1=R.channel(SYM, teeth=16384, num=1, den=2))
    b["CAMBIG1"] = R.profile("cam_big1", ckp=_sym60(), cmp1=R.channel(SYM, teeth=16383, num=1, den=2))
    b["T256"] = R.profile("t256", ckp=R.channel(SYM, teeth=256, num=1, den=2))
    b["T257"] = R.profile("t257", ckp=R.channel(SYM, teeth=257, num=1, den=2))
    b["T8192"] = R.profile("t8192", ckp=R.channel(SYM, teeth=8192, num=1, den=2))
    b["SEVEN"] = R.profile("seven_third", ckp=R.channel(SYM, teeth=7, num=1, den=3))
    b["RUNS255"] = R.profile("runs255", ckp=R.channel(MISS, teeth=255, num=1, den=2, runs=[(T, 1)] * 255))
    b["F12ODD"] = R.profile("f12_odd", ckp=R.channel(WIN, edges=[1001, 1002]), cmp1=R.channel(SYM, teeth=1, num=1, den=2))
    b["F12EVEN"] = R.profile("f12_even", ckp=R.channel(WIN, edges=[1000, 1002]), cmp1=R.channel(SYM, teeth=1, num=1, den=2))
    b["F12SOLO"] = R.profile("f12_solo", ckp=R.channel(WIN, edges=[1001, 1002]))
    b["CWFINE"] = R.profile("crank_fine", ckp=R.channel(WIN, edges=[1000, 1003]))
    b["CWOK"] = R.profile("crank_ok", ckp=R.channel(WIN, edges=[1000, 1004]))
    b["CAMWRAP1"] = R.profile("cam_wrap1", ckp=_sym60(), cmp1=R.channel(WIN, edges=[0, 65535]))
    b["CAMWRAP2"] = R.profile("cam_wrap2", ckp=_sym60(), cmp1=R.channel(WIN, edges=[0, 65534]))
    for name, p in b.items():
        R.validate(p)
    return b


# ---------------------------------------------------------------- fixture rows

class O(list):
    """An ordered JSON object: a list of (name, value) pairs."""


def _j(v):
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, int):
        return "%d" % v
    if isinstance(v, str):
        assert all(0x20 <= ord(ch) < 0x7F and ch not in '"\\' for ch in v), v
        return '"%s"' % v
    if isinstance(v, O):
        return "{" + ", ".join('"%s": %s' % (k, _j(x)) for k, x in v) + "}"
    if isinstance(v, list):
        return "[" + ", ".join(_j(x) for x in v) + "]"
    raise TypeError(repr(v))


def rec(p):
    return R.encode(p).hex()


def jhex(p):
    return profile_to_json(p).hex()


def op_rows():
    B = base_profiles()
    rows = []
    names = set()

    def op(name, base, opname, expect, ch=0, index=0, a=0, b=0, c=0, text=b"", page=False, typed=None,
           code=None):
        assert name not in names, name
        names.add(name)
        p = B[base]
        before = rec(p)
        code = OP[opname] if code is None else code
        st, q = apply(p, code, ch, index, a, b, c, text)
        assert st == expect, "ops row %s: %s, expected %s" % (name, st, expect)
        assert rec(p) == before
        assert st == "Ok" or q is p
        row = O([("section", "ops"), ("name", name), ("in", before), ("code", code), ("ch", ch),
                 ("index", index), ("a", a), ("b", b), ("c", c), ("text_hex", text.hex()),
                 ("status", ST[st]), ("status_name", st), ("out", rec(q)), ("page", page)])
        if page:
            row += [("typed", list(typed or [])), ("in_json_hex", jhex(p)), ("out_json_hex", jhex(q))]
        rows.append(row)
        return q

    def same(q, base):
        assert rec(q) == rec(B[base])

    # SetEnabled
    op("en_cam1", "D", "SetEnabled", "Ok", ch=1, a=1, page=True)
    op("en_cam2", "D", "SetEnabled", "Ok", ch=2, a=1)
    same(op("en_ckp_present", "D", "SetEnabled", "Ok", ch=0, a=1), "D")
    same(op("en_missing_present", "G60", "SetEnabled", "Ok", ch=0, a=1), "G60")
    same(op("dis_cam_absent", "D", "SetEnabled", "Ok", ch=1, a=0), "D")
    op("dis_last_channel", "D", "SetEnabled", "NoChannel", ch=0, a=0)
    op("dis_cam_windows", "G60", "SetEnabled", "Ok", ch=1, a=0, page=True)
    op("dis_ckp_pool_moves", "THREE", "SetEnabled", "Ok", ch=0, a=0)
    op("dis_middle", "THREE", "SetEnabled", "Ok", ch=1, a=0)
    op("dis_top", "THREE", "SetEnabled", "Ok", ch=2, a=0)
    op("en_value_2", "D", "SetEnabled", "BadArgument", ch=0, a=2)
    op("en_channel_3", "D", "SetEnabled", "BadArgument", ch=3, a=1)
    # SetMode
    same(op("mode_same", "D", "SetMode", "Ok", a=SYM), "D")
    op("mode_sym_to_missing", "D", "SetMode", "Ok", a=MISS, page=True)
    q = op("mode_sym_to_windows", "D", "SetMode", "Ok", a=WIN, page=True)
    assert len(q["ch"][0]["edges"]) == 120
    op("mode_value_3", "D", "SetMode", "BadMode", a=3)
    op("mode_disabled", "D", "SetMode", "BadArgument", ch=1, a=MISS)
    op("mode_missing_to_sym_gap", "G60", "SetMode", "BadMode", a=SYM)
    op("mode_missing_to_sym_held", "HELD", "SetMode", "BadMode", a=SYM)
    op("mode_missing_to_sym_all_t", "ALLT", "SetMode", "Ok", a=SYM)
    op("mode_missing_to_sym_two_t", "TWOT", "SetMode", "Ok", a=SYM)
    q = op("mode_missing_to_windows", "G60", "SetMode", "Ok", a=WIN)
    assert len(q["ch"][0]["edges"]) == 116
    op("mode_held_high_to_windows", "NGC", "SetMode", "Ok", a=WIN)
    op("mode_windows_to_sym", "G60", "SetMode", "BadMode", ch=1, a=SYM)
    op("mode_windows_to_missing", "G60", "SetMode", "BadMode", ch=1, a=MISS)
    same(op("mode_windows_same", "G60", "SetMode", "Ok", ch=1, a=WIN), "G60")
    op("mode_cam_16384_to_missing", "CAMBIG", "SetMode", "BadRuns", ch=1, a=MISS)
    op("mode_cam_16383_to_missing", "CAMBIG1", "SetMode", "Ok", ch=1, a=MISS)
    op("mode_cam_16384_to_windows", "CAMBIG", "SetMode", "PoolOverflow", ch=1, a=WIN)
    q = op("mode_keeps_phase_sensor", "THREE", "SetMode", "Ok", ch=1, a=WIN)
    assert (q["ch"][1]["phase"], q["ch"][1]["sensor"], len(q["ch"][1]["edges"])) == (65535, 2, 14)
    op("mode_third_duty_to_windows", "THREE", "SetMode", "Ok", ch=0, a=WIN)
    op("mode_seven_third_to_windows", "SEVEN", "SetMode", "Ok", a=WIN)
    q = op("mode_256_teeth_fill_pool", "T256", "SetMode", "Ok", a=WIN)
    assert len(q["ch"][0]["edges"]) == 512
    op("mode_257_teeth_overflow", "T257", "SetMode", "PoolOverflow", a=WIN)
    q = op("mode_only_held_to_windows", "ONLYH", "SetMode", "Ok", a=WIN)
    assert q["ch"][0]["edges"] == [] and q["ch"][0]["initial_high"]
    q = op("mode_only_missing_to_windows", "ONLYM", "SetMode", "Ok", a=WIN)
    assert q["ch"][0]["edges"] == [] and not q["ch"][0]["initial_high"]
    op("mode_pool_full_sym_to_missing", "PF_E", "SetMode", "PoolOverflow", ch=2, a=MISS)
    op("mode_pool_full_sym_to_windows", "PF_E", "SetMode", "PoolOverflow", ch=0, a=WIN)
    op("mode_pool_full_cam_to_windows", "PF_E", "SetMode", "PoolOverflow", ch=2, a=WIN)
    op("mode_pool_full_missing_to_windows", "PF_R", "SetMode", "PoolOverflow", ch=0, a=WIN)
    op("mode_pool_full_freed_runs_count", "PF_X", "SetMode", "Ok", ch=0, a=WIN)
    # SetTeeth
    op("teeth_36", "D", "SetTeeth", "Ok", a=36, page=True)
    same(op("teeth_same", "D", "SetTeeth", "Ok", a=60), "D")
    op("teeth_0", "D", "SetTeeth", "BadTeeth", a=0)
    op("teeth_65536", "D", "SetTeeth", "BadTeeth", a=65536)
    op("teeth_8192", "D", "SetTeeth", "Ok", a=8192)
    op("teeth_8193", "D", "SetTeeth", "TooFine", a=8193, page=True)
    op("teeth_on_missing", "G60", "SetTeeth", "BadMode", a=36)
    op("teeth_on_windows", "G60", "SetTeeth", "BadMode", ch=1, a=36)
    op("teeth_mode_before_value", "G60", "SetTeeth", "BadMode", a=70000)
    op("teeth_disabled", "D", "SetTeeth", "BadArgument", ch=1, a=2)
    op("teeth_channel_3", "D", "SetTeeth", "BadArgument", ch=3, a=2)
    op("teeth_cam_16384", "CAMS", "SetTeeth", "Ok", ch=1, a=16384)
    op("teeth_cam_16385", "CAMS", "SetTeeth", "TooFine", ch=1, a=16385)
    # SetDuty
    op("duty_1_3", "D", "SetDuty", "Ok", a=1, b=3, page=True)
    same(op("duty_same", "D", "SetDuty", "Ok", a=1, b=2), "D")
    op("duty_equal", "D", "SetDuty", "BadDuty", a=2, b=2)
    op("duty_num_above_den", "D", "SetDuty", "BadDuty", a=3, b=2)
    op("duty_num_0", "D", "SetDuty", "BadDuty", a=0, b=2)
    op("duty_den_256", "D", "SetDuty", "BadDuty", a=1, b=256)
    op("duty_num_256", "D", "SetDuty", "BadDuty", a=256, b=2)
    op("duty_254_255", "D", "SetDuty", "Ok", a=254, b=255)
    op("duty_too_fine", "T8192", "SetDuty", "TooFine", a=1, b=3)
    op("duty_on_missing", "G60", "SetDuty", "Ok", a=1, b=4)
    op("duty_on_windows", "G60", "SetDuty", "BadMode", ch=1, a=1, b=2)
    # SetPhase
    op("phase_quarter", "D", "SetPhase", "Ok", a=16384, page=True, typed=[deg_text(0, 16384)])
    same(op("phase_same", "D", "SetPhase", "Ok", a=0), "D")
    op("phase_65535", "D", "SetPhase", "Ok", a=65535)
    op("phase_65536", "D", "SetPhase", "BadArgument", a=65536)
    assert units_from_mdeg(1, 90000) == 8192 and deg_text(1, 8192) == "90"
    op("phase_cam_90_degrees", "G60", "SetPhase", "Ok", ch=1, a=8192, page=True, typed=["90"])
    op("phase_on_missing", "G60", "SetPhase", "Ok", a=100)
    op("phase_disabled", "D", "SetPhase", "BadArgument", ch=2, a=1)
    # SetInvert
    op("invert_on", "D", "SetInvert", "Ok", a=1, page=True)
    same(op("invert_same", "D", "SetInvert", "Ok", a=0), "D")
    op("invert_2", "D", "SetInvert", "BadArgument", a=2)
    op("invert_windows", "G60", "SetInvert", "Ok", ch=1, a=1)
    op("invert_off", "WRAPINV", "SetInvert", "Ok", ch=1, a=0)
    # SetSensor
    op("sensor_vr", "D", "SetSensor", "Ok", a=1, b=0, page=True)
    op("sensor_optical_inverted", "D", "SetSensor", "Ok", a=2, b=1, page=True)
    same(op("sensor_same", "D", "SetSensor", "Ok", a=0, b=0), "D")
    op("sensor_type_3", "D", "SetSensor", "BadSensor", a=3, b=0)
    op("sensor_polarity_2", "D", "SetSensor", "BadSensor", a=0, b=2)
    op("sensor_type_256", "D", "SetSensor", "BadSensor", a=256, b=0)
    op("sensor_polarity_256", "D", "SetSensor", "BadSensor", a=0, b=256)
    op("sensor_on_windows", "G60", "SetSensor", "Ok", ch=1, a=1, b=1)
    # RunInsert
    op("run_insert_front", "G60", "RunInsert", "Ok", index=0, a=T, b=1)
    op("run_insert_middle", "G60", "RunInsert", "Ok", index=1, a=M, b=1)
    op("run_insert_end_held", "G60", "RunInsert", "Ok", index=2, a=H, b=3)
    op("run_add_default", "G60", "RunInsert", "Ok", index=2, a=T, b=1, page=True)
    op("run_insert_index_3", "G60", "RunInsert", "BadArgument", index=3, a=T, b=1)
    op("run_insert_type_3", "G60", "RunInsert", "BadRuns", index=0, a=3, b=1)
    op("run_insert_count_0", "G60", "RunInsert", "BadRuns", index=0, a=T, b=0)
    op("run_insert_count_16384", "G60", "RunInsert", "BadRuns", index=0, a=T, b=16384)
    op("run_insert_count_16383", "G60", "RunInsert", "TooFine", index=0, a=T, b=16383)
    op("run_insert_on_symmetric", "D", "RunInsert", "BadMode", index=0, a=T, b=1)
    op("run_insert_on_windows", "G60", "RunInsert", "BadMode", ch=1, index=0, a=T, b=1)
    op("run_insert_pool_full", "PF_R", "RunInsert", "PoolOverflow", index=0, a=T, b=1)
    op("run_insert_256th", "RUNS255", "RunInsert", "BadRuns", index=0, a=T, b=1)
    op("run_insert_mode_before_index", "D", "RunInsert", "BadMode", index=9, a=T, b=1)
    op("run_insert_index_before_type", "G60", "RunInsert", "BadArgument", index=3, a=3, b=1)
    op("run_insert_type_before_pool", "PF_R", "RunInsert", "BadRuns", index=0, a=3, b=1)
    # RunSet
    op("run_set_count", "G60", "RunSet", "Ok", index=0, a=T, b=57, page=True)
    op("run_set_type", "G60", "RunSet", "Ok", index=1, a=H, b=2, page=True)
    same(op("run_set_same", "G60", "RunSet", "Ok", index=0, a=T, b=58), "G60")
    op("run_set_index_2", "G60", "RunSet", "BadArgument", index=2, a=T, b=1)
    op("run_set_count_0", "G60", "RunSet", "BadRuns", index=0, a=T, b=0)
    op("run_set_type_3", "G60", "RunSet", "BadRuns", index=0, a=3, b=58)
    op("run_set_too_fine", "G60", "RunSet", "TooFine", index=0, a=T, b=16383)
    op("run_set_on_symmetric", "D", "RunSet", "BadMode", index=0, a=T, b=1)
    # RunDelete
    op("run_delete_gap", "G60", "RunDelete", "Ok", index=1, page=True)
    op("run_delete_teeth", "G60", "RunDelete", "Ok", index=0)
    op("run_delete_index_2", "G60", "RunDelete", "BadArgument", index=2)
    op("run_delete_last_run", "ALLT", "RunDelete", "BadTeeth", index=0)
    op("run_delete_on_symmetric", "D", "RunDelete", "BadMode", index=0)
    op("run_delete_on_windows", "G60", "RunDelete", "BadMode", ch=1, index=0)
    # PaintLevel
    same(op("paint_same", "G60", "PaintLevel", "Ok", ch=1, a=0, b=32768, c=1), "G60")
    op("paint_low_front", "G60", "PaintLevel", "Ok", ch=1, a=0, b=16384, c=0)
    op("paint_new_window", "G60", "PaintLevel", "Ok", ch=1, a=40000, b=50000, c=1, page=True,
       typed=[deg_text(1, 40000), deg_text(1, 50000)])
    op("paint_low_at_0", "G60", "PaintLevel", "Ok", ch=1, a=0, b=100, c=0)
    q = op("paint_high_to_65536", "G60", "PaintLevel", "Ok", ch=1, a=60000, b=65536, c=1)
    assert q["ch"][1]["edges"] == [32768, 60000] and q["ch"][1]["initial_high"]
    q = op("paint_all_high", "G60", "PaintLevel", "Ok", ch=1, a=0, b=65536, c=1)
    assert q["ch"][1]["edges"] == [] and q["ch"][1]["initial_high"]
    q = op("paint_all_low", "G60", "PaintLevel", "Ok", ch=1, a=0, b=65536, c=0)
    assert q["ch"][1]["edges"] == [] and not q["ch"][1]["initial_high"]
    op("paint_low_across_windows", "NGC", "PaintLevel", "Ok", ch=1, a=500, b=61000, c=0)
    q = op("paint_join_windows", "NGC", "PaintLevel", "Ok", ch=1, a=1000, b=9000, c=1)
    assert q["ch"][1]["edges"] == [30000, 60000]
    op("paint_empty_range", "G60", "PaintLevel", "BadArgument", ch=1, a=100, b=100, c=1)
    op("paint_reversed_range", "G60", "PaintLevel", "BadArgument", ch=1, a=200, b=100, c=1)
    op("paint_end_65537", "G60", "PaintLevel", "BadArgument", ch=1, a=0, b=65537, c=1)
    op("paint_level_2", "G60", "PaintLevel", "BadArgument", ch=1, a=0, b=100, c=2)
    op("paint_on_symmetric", "D", "PaintLevel", "BadMode", a=0, b=100, c=1)
    op("paint_on_missing", "G60", "PaintLevel", "BadMode", a=0, b=100, c=1)
    op("paint_disabled", "D", "PaintLevel", "BadArgument", ch=1, a=0, b=100, c=1)
    op("paint_channel_3", "D", "PaintLevel", "BadArgument", ch=3, a=0, b=100, c=1)
    op("paint_mode_before_range", "D", "PaintLevel", "BadMode", a=200, b=100, c=1)
    op("min_crank_1001_1002", "CW0", "PaintLevel", "TooFine", a=1001, b=1002, c=1, page=True,
       typed=[deg_text(0, 1001), deg_text(0, 1002)])
    op("min_crank_1000_1002", "CW0", "PaintLevel", "TooFine", a=1000, b=1002, c=1, page=True,
       typed=[deg_text(0, 1000), deg_text(0, 1002)])
    op("min_crank_3_units", "CW0", "PaintLevel", "TooFine", a=1000, b=1003, c=1)
    op("min_crank_4_units", "CW0", "PaintLevel", "Ok", a=1000, b=1004, c=1)
    op("min_crank_720_1_unit", "CWIN", "PaintLevel", "TooFine", a=20000, b=20001, c=0)
    op("min_crank_720_4_units", "CWIN", "PaintLevel", "Ok", a=20000, b=20004, c=0)
    op("min_cam_1_unit", "CAM1", "PaintLevel", "TooFine", ch=1, a=40000, b=40001, c=1)
    op("min_cam_2_units", "CAM1", "PaintLevel", "Ok", ch=1, a=40000, b=40002, c=1)
    op("min_gap_crank_3", "CW1", "PaintLevel", "TooFine", a=2003, b=3000, c=1)
    op("min_gap_crank_4", "CW1", "PaintLevel", "Ok", a=2004, b=3000, c=1)
    op("min_gap_cam_1", "CAM1", "PaintLevel", "TooFine", ch=1, a=16385, b=20000, c=1)
    op("min_gap_cam_2", "CAM1", "PaintLevel", "Ok", ch=1, a=16386, b=20000, c=1)
    op("min_wrap_pair_cam_1", "CAM0", "PaintLevel", "TooFine", ch=1, a=65535, b=65536, c=1)
    op("min_wrap_pair_cam_2", "CAM0", "PaintLevel", "Ok", ch=1, a=65534, b=65536, c=1)
    op("min_wrap_pair_crank_2", "CW0", "PaintLevel", "TooFine", a=65534, b=65536, c=1)
    op("min_wrap_pair_crank_4", "CW0", "PaintLevel", "Ok", a=65532, b=65536, c=1)
    op("min_first_unit_cam", "CAM0", "PaintLevel", "TooFine", ch=1, a=0, b=1, c=1)
    op("min_gap_across_wrap", "CW3", "PaintLevel", "TooFine", a=60000, b=65536, c=1)
    op("fine_loaded_paint_elsewhere", "THREE", "PaintLevel", "TooFine", ch=2, a=10000, b=20000, c=1)
    q = op("fine_loaded_remove_fine_part", "THREE", "PaintLevel", "Ok", ch=2, a=1, b=2, c=0)
    assert q["ch"][2]["edges"] == [40000, 65535]
    op("fine_loaded_clear", "THREE", "PaintLevel", "Ok", ch=2, a=0, b=65536, c=0)
    op("paint_pool_full_add", "PF_E", "PaintLevel", "PoolOverflow", ch=1, a=80, b=100, c=1)
    op("paint_pool_before_minimum", "PF_E", "PaintLevel", "PoolOverflow", ch=1, a=80, b=81, c=1)
    op("paint_pool_full_fill_gap", "PF_E", "PaintLevel", "Ok", ch=1, a=64, b=128, c=1)
    op("paint_pool_full_same_count", "PF_E", "PaintLevel", "Ok", ch=1, a=64, b=96, c=1)
    op("paint_pool_full_clear", "PF_E", "PaintLevel", "Ok", ch=1, a=0, b=65536, c=0)
    q = op("paint_reaches_512_edges", "CAM510", "PaintLevel", "Ok", ch=1, a=40000, b=41000, c=1)
    assert len(q["ch"][1]["edges"]) == 512
    # EdgeMove
    op("move_fall", "G60", "EdgeMove", "Ok", ch=1, index=1, a=30000)
    op("move_rise", "G60", "EdgeMove", "Ok", ch=1, index=0, a=100)
    same(op("move_same", "G60", "EdgeMove", "Ok", ch=1, index=1, a=32768), "G60")
    op("move_reach_lower", "G60", "EdgeMove", "BadEdges", ch=1, index=1, a=0)
    op("move_reach_upper", "G60", "EdgeMove", "BadEdges", ch=1, index=0, a=32768)
    op("move_pass", "G60", "EdgeMove", "BadEdges", ch=1, index=0, a=40000)
    op("move_index_2", "G60", "EdgeMove", "BadArgument", ch=1, index=2, a=5)
    op("move_65536", "G60", "EdgeMove", "BadArgument", ch=1, index=1, a=65536)
    op("move_wrap_pair_1", "G60", "EdgeMove", "TooFine", ch=1, index=1, a=65535)
    op("move_wrap_pair_2", "G60", "EdgeMove", "Ok", ch=1, index=1, a=65534)
    op("move_near_1", "G60", "EdgeMove", "TooFine", ch=1, index=1, a=1)
    op("move_near_2", "G60", "EdgeMove", "Ok", ch=1, index=1, a=2)
    op("move_crank_3", "CW1", "EdgeMove", "TooFine", index=1, a=1003)
    op("move_crank_4", "CW1", "EdgeMove", "Ok", index=1, a=1004)
    op("move_on_symmetric", "D", "EdgeMove", "BadMode", index=0, a=5)
    op("move_no_edges", "CW0", "EdgeMove", "BadArgument", index=0, a=5)
    op("move_mode_before_index", "D", "EdgeMove", "BadMode", index=5, a=70000)
    # SetKey, SetName
    op("key_set", "D", "SetKey", "Ok", text=b"abc", page=True)
    same(op("key_same", "D", "SetKey", "Ok", text=b"untitled"), "D")
    op("key_empty", "D", "SetKey", "BadKey", text=b"", page=True)
    op("key_space", "D", "SetKey", "BadKey", text=b"a b", page=True)
    op("key_dash", "D", "SetKey", "BadKey", text=b"a-b")
    op("key_non_ascii", "D", "SetKey", "BadKey", text="é".encode("utf-8"))
    op("key_63", "D", "SetKey", "Ok", text=b"k" * 63)
    op("key_64", "D", "SetKey", "BadKey", text=b"k" * 64)
    op("key_channel_ignored", "D", "SetKey", "Ok", ch=200, index=9, a=1, b=2, c=3, text=b"x1")
    op("name_set", "D", "SetName", "Ok", text=b"My profile", page=True)
    same(op("name_empty_same", "D", "SetName", "Ok", text=b""), "D")
    op("name_clear", "G60", "SetName", "Ok", text=b"")
    op("name_utf8", "D", "SetName", "Ok", text="Zündung ✓".encode("utf-8"), page=True)
    op("name_63", "D", "SetName", "Ok", text=b"n" * 63)
    op("name_64", "D", "SetName", "BadText", text=b"n" * 64)
    op("name_control_byte", "D", "SetName", "BadText", text=b"a\nb")
    op("name_del_byte", "D", "SetName", "BadText", text=b"a\x7fb")
    op("name_bad_utf8", "D", "SetName", "BadText", text=b"\xc3\x28")
    # codes kept for later gates, and codes that do not exist
    for code in (6, 11, 13, 15, 18, 19, 255):
        op("code_%d" % code, "D", None, "BadArgument", a=1, code=code)
    return rows


def drag_rows():
    B = base_profiles()
    rows = []
    names = set()

    def drag(name, base, tool, snap, ch, down, up, tol, expect, page=False):
        assert name not in names, name
        names.add(name)
        p = B[base]
        s = Session()
        assert s.load(p) == "Ok"
        st = session_drag(s, tool, snap, ch, down, up, tol)
        assert st == expect, "drags row %s: %s, expected %s" % (name, st, expect)
        if page:
            assert down % 64 == 0 and up % 64 == 0 and tol == 384 and down < CYCLE and up < CYCLE
        row = O([("section", "drags"), ("name", name), ("in", rec(p)), ("tool", tool), ("snap", snap),
                 ("ch", ch), ("down", down), ("up", up), ("tol", tol), ("status", ST[st]),
                 ("status_name", st), ("out", rec(s.work)), ("can_undo", 1 if s.can_undo() else 0),
                 ("page", page)])
        if page:
            row += [("in_json_hex", jhex(p)), ("out_json_hex", jhex(s.work))]
        rows.append(row)
        return s.work

    HI, LO, MOVE = 0, 1, 2
    FREE, HALF, DEG1, DEG5 = 0, 1, 2, 3
    # through the page: multiples of 64, tolerance 384
    drag("page_paint_high_free", "CAM1", HI, FREE, 1, 32768, 40960, 384, "Ok", page=True)
    drag("page_paint_low_free", "CAM1", LO, FREE, 1, 8192, 12288, 384, "Ok", page=True)
    q = drag("page_paint_high_deg5", "CAM1", HI, DEG5, 1, 20480, 28160, 384, "Ok", page=True)
    assert q["ch"][1]["edges"] == [8192, 16384, 20480, 28217]
    drag("page_paint_reversed_deg1", "CAM1", HI, DEG1, 1, 49152, 40960, 384, "Ok", page=True)
    q = drag("page_tie_deg_half", "CAM1", HI, HALF, 1, 1024, 4096, 384, "Ok", page=True)
    assert (1024 * 1440) % CYCLE == 32768 and q["ch"][1]["edges"][0] == R.bam(23, 1440)
    q = drag("page_tie_deg1", "CAM1", HI, DEG1, 1, 2048, 6144, 384, "Ok", page=True)
    assert (2048 * 720) % CYCLE == 32768 and q["ch"][1]["edges"][0] == R.bam(23, 720)
    q = drag("page_tie_deg5", "CAM1", HI, DEG5, 1, 2048, 6144, 384, "Ok", page=True)
    assert (2048 * 144) % CYCLE == 32768 and q["ch"][1]["edges"][:2] == [R.bam(5, 144), R.bam(14, 144)]
    q = drag("page_move_edge_free", "CAM1", MOVE, FREE, 1, 8320, 10240, 384, "Ok", page=True)
    assert q["ch"][1]["edges"] == [10240, 16384]
    q = drag("page_move_edge_deg1", "CAM1", MOVE, DEG1, 1, 16128, 20480, 384, "Ok", page=True)
    assert q["ch"][1]["edges"] == [8192, 20480]
    q = drag("page_move_at_tolerance", "CAM1", MOVE, FREE, 1, 8576, 4096, 384, "Ok", page=True)
    assert q["ch"][1]["edges"] == [4096, 16384]
    same = B["CAM1"]["ch"][1]["edges"]
    assert drag("page_move_beyond_tolerance", "CAM1", MOVE, FREE, 1, 8640, 4096, 384, "Ok", page=True)["ch"][1]["edges"] == same
    assert drag("page_move_miss", "CAM1", MOVE, FREE, 1, 32768, 40960, 384, "Ok", page=True)["ch"][1]["edges"] == same
    assert drag("page_zero_length", "CAM1", HI, FREE, 1, 32768, 32768, 384, "Ok", page=True)["ch"][1]["edges"] == same
    drag("page_paint_on_symmetric", "CAM1", HI, FREE, 0, 6400, 12800, 384, "BadMode", page=True)
    drag("page_paint_crank_windows", "CW1", HI, FREE, 0, 32768, 49152, 384, "Ok", page=True)
    drag("page_move_past_neighbour", "CAM1", MOVE, FREE, 1, 8192, 32768, 384, "BadEdges", page=True)
    # core and module only
    q = drag("tie_deg1_crank", "CW0", HI, DEG1, 0, 4096, 8000, 0, "Ok")
    assert (4096 * 360) % CYCLE == 32768 and q["ch"][0]["edges"][0] == R.bam(23, 360)
    q = drag("tie_deg_half_crank", "CW0", HI, HALF, 0, 2048, 8000, 0, "Ok")
    assert (2048 * 720) % CYCLE == 32768 and q["ch"][0]["edges"][0] == R.bam(23, 720)
    q = drag("tie_deg5_crank", "CW0", HI, DEG5, 0, 4096, 20000, 0, "Ok")
    assert (4096 * 72) % CYCLE == 32768 and q["ch"][0]["edges"][0] == R.bam(5, 72)
    assert drag("snap_to_same_value", "CAM1", HI, DEG5, 1, 20480, 20500, 0, "Ok")["ch"][1]["edges"] == same
    drag("disabled_zero_length", "D", HI, FREE, 1, 100, 100, 0, "Ok")
    drag("disabled_channel", "D", HI, FREE, 1, 100, 200, 0, "BadArgument")
    drag("channel_3", "CAM1", HI, FREE, 3, 100, 200, 0, "BadArgument")
    drag("tool_3", "CAM1", 3, FREE, 1, 100, 200, 0, "BadArgument")
    drag("snap_4", "CAM1", HI, 4, 1, 100, 200, 0, "BadArgument")
    drag("down_65537", "CAM1", HI, FREE, 1, 65537, 200, 0, "BadArgument")
    drag("up_65537", "CAM1", HI, FREE, 1, 100, 65537, 0, "BadArgument")
    q = drag("paint_to_65536", "CAM1", HI, FREE, 1, 60000, 65536, 0, "Ok")
    assert q["ch"][1]["edges"] == [0, 8192, 16384, 60000]
    q = drag("snap_to_65536", "CAM1", HI, DEG5, 1, 50000, 65500, 0, "Ok")
    assert q["ch"][1]["edges"] == [0, 8192, 16384, R.bam(110, 144)]
    q = drag("move_to_65536_is_65535", "CAM1", MOVE, FREE, 1, 16384, 65536, 0, "Ok")
    assert q["ch"][1]["edges"] == [8192, 65535]
    q = drag("move_tie_takes_lower_index", "CAMT", MOVE, FREE, 1, 1100, 1050, 100, "Ok")
    assert q["ch"][1]["edges"] == [1050, 1200]
    assert drag("move_tolerance_0_miss", "CAM1", MOVE, FREE, 1, 8193, 9000, 0, "Ok")["ch"][1]["edges"] == same
    q = drag("move_tolerance_0_hit", "CAM1", MOVE, FREE, 1, 8192, 9000, 0, "Ok")
    assert q["ch"][1]["edges"] == [9000, 16384]
    drag("paint_too_fine", "CAM1", HI, FREE, 1, 30000, 30001, 0, "TooFine")
    q = drag("move_snapped_deg5", "CAM1", MOVE, DEG5, 1, 16384, 30000, 10, "Ok")
    assert q["ch"][1]["edges"] == [8192, R.bam(66, 144)]
    drag("paint_low_on_missing", "G60", LO, FREE, 0, 100, 200, 0, "BadMode")
    drag("move_on_symmetric", "D", MOVE, FREE, 0, 100, 200, 65536, "Ok")
    return rows


def session_rows():
    B = base_profiles()
    rows = []

    def session(name, base, script, page=False):
        p = B[base]
        s = Session()
        assert s.load(p) == "Ok" and s.revision == 2
        steps = []
        for item in script:
            code = ch = index = a = b = c = 0
            text = b""
            if item in ("undo", "redo"):
                done = s.undo() if item == "undo" else s.redo()
                kind, st = item, "Ok"
            else:
                opname, kw = item
                code = OP[opname] if isinstance(opname, str) else opname
                ch, index, a, b, c = (kw.get(k, 0) for k in ("ch", "index", "a", "b", "c"))
                text = kw.get("text", b"")
                st = s.do(code, ch, index, a, b, c, text)
                kind, done = "op", st == "Ok"
            assert R.encode(s.work) == R.encode(s.hist[s.pos])
            step = O([("do", kind), ("code", code), ("ch", ch), ("index", index), ("a", a), ("b", b),
                      ("c", c), ("text_hex", text.hex()), ("status", ST[st]), ("ok", 1 if done else 0),
                      ("rec", rec(s.work)), ("can_undo", 1 if s.can_undo() else 0),
                      ("can_redo", 1 if s.can_redo() else 0), ("revision", s.revision)])
            if page:
                step.append(("json_hex", jhex(s.work)))
            steps.append(step)
        row = O([("section", "sessions"), ("name", name), ("in", rec(p)), ("page", page)])
        if page:
            row.append(("in_json_hex", jhex(p)))
        row.append(("steps", steps))
        rows.append(row)
        return steps

    def oks(steps):
        return [dict(step)["ok"] for step in steps]

    st = session("undo_redo_basic", "D", [
        ("SetTeeth", dict(a=36)), ("SetDuty", dict(a=1, b=3)), ("SetInvert", dict(a=1)),
        "undo", "undo", "undo", "undo", "redo", "redo", "redo", "redo"], page=True)
    assert oks(st) == [1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 0]
    st = session("new_operation_drops_redo", "D", [
        ("SetTeeth", dict(a=36)), ("SetTeeth", dict(a=24)), "undo", ("SetTeeth", dict(a=12)), "redo",
        "undo", "undo", "undo", "redo", "redo", "redo"])
    assert oks(st) == [1, 1, 1, 1, 0, 1, 1, 0, 1, 1, 0]
    st = session("no_change_and_refusal_leave_history", "D", [
        ("SetTeeth", dict(a=60)), ("SetTeeth", dict(a=0)), "undo", ("SetTeeth", dict(a=36)),
        ("SetTeeth", dict(a=36)), (6, dict(a=1)), "undo", "undo", "redo", "redo"])
    assert oks(st) == [1, 0, 0, 1, 1, 0, 1, 0, 1, 0]
    assert [dict(x)["revision"] for x in st] == [2, 2, 2, 3, 3, 3, 4, 4, 5, 5]
    st = session("longer_than_history", "D",
                 [("SetPhase", dict(a=100 * k)) for k in range(1, 41)] + ["undo"] * 33 + ["redo"] * 33)
    assert oks(st) == [1] * 40 + [1] * 32 + [0] + [1] * 32 + [0]
    st = session("windows_editing", "G60", [
        ("SetEnabled", dict(ch=2, a=1)), ("SetMode", dict(ch=2, a=WIN)),
        ("PaintLevel", dict(ch=2, a=0, b=65536, c=0)), ("PaintLevel", dict(ch=2, a=1000, b=9000, c=1)),
        ("PaintLevel", dict(ch=2, a=20000, b=30000, c=1)), ("EdgeMove", dict(ch=2, index=1, a=8000)),
        ("PaintLevel", dict(ch=2, a=40000, b=40001, c=1)), "undo", "undo", "redo",
        ("SetInvert", dict(ch=2, a=1)), "redo"])
    assert oks(st) == [1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 0]
    st = session("text_and_runs", "D", [
        ("SetKey", dict(text=b"my_wheel")), ("SetName", dict(text=b"36-1")), ("SetTeeth", dict(a=36)),
        ("SetMode", dict(a=MISS)), ("RunSet", dict(index=0, a=T, b=35)),
        ("RunInsert", dict(index=1, a=T, b=1)), ("RunSet", dict(index=1, a=M, b=1)), "undo", "undo", "undo",
        "redo", ("SetSensor", dict(a=1, b=0)), "redo"], page=True)
    assert oks(st) == [1] * 12 + [0]
    return rows


def view_rows():
    B = base_profiles()
    rows = []
    names = set()

    def view(name, fn, base="", ch=0, a=0, b=0, expect=None):
        assert name not in names, name
        names.add(name)
        p = B[base] if base else None
        count = initial = 0
        crc = "00000000"
        if fn == "domainDegrees":
            result = domain_degrees(ch)
        elif fn == "snapUnits":
            result = snap_units(ch, a, b)
        elif fn == "unitsFromMilliDeg":
            result = units_from_mdeg(ch, a)
        elif fn == "milliDegFromUnits":
            result = mdeg_from_units(ch, a)
        elif fn == "hitEdge":
            result = hit_edge(p, ch, a, b)
        elif fn == "windowsTooFine":
            result = 1 if windows_too_fine(p, ch) else 0
        elif fn == "vrCheck":
            result = ST[vr_check(p)]
        else:
            assert fn == "domainEdges"
            try:
                edges, init = domain_edges(p, ch)
                result, count, initial = 0, len(edges), 1 if init else 0
                crc = "%08x" % zlib.crc32(b"".join(bytes((e & 0xFF, e >> 8)) for e in edges))
            except SigError as e:
                result = e.code
        if expect is not None:
            got = (result, count, initial) if isinstance(expect, tuple) else result
            assert got == expect, "views row %s: %r, expected %r" % (name, got, expect)
        rows.append(O([("section", "views"), ("name", name), ("fn", fn), ("in", rec(p) if p else ""),
                       ("ch", ch), ("a", a), ("b", b), ("result", result), ("count", count),
                       ("initial", initial), ("crc", crc)]))

    for ch, deg in ((0, 360), (1, 720), (2, 720), (3, 0), (255, 0)):
        view("degrees_ch%d" % ch, "domainDegrees", ch=ch, expect=deg)
    for ch in (0, 1):
        for mdeg in (0, 65536, 90000, 359999, 360000, 720000):
            view("units_ch%d_%d" % (ch, mdeg), "unitsFromMilliDeg", ch=ch, a=mdeg)
        for units in (0, 11930, 65535, 65536):
            view("mdeg_ch%d_%d" % (ch, units), "milliDegFromUnits", ch=ch, a=units)
    assert units_from_mdeg(0, 90000) == 16384 and units_from_mdeg(1, 90000) == 8192
    assert units_from_mdeg(0, 720000) == 65536 and units_from_mdeg(1, 360000) == 32768
    view("units_ch3", "unitsFromMilliDeg", ch=3, a=1000, expect=0)
    view("units_ch0_max_u32", "unitsFromMilliDeg", ch=0, a=4294967295, expect=65536)
    view("mdeg_ch3", "milliDegFromUnits", ch=3, a=100, expect=0)
    view("mdeg_ch1_max_u32", "milliDegFromUnits", ch=1, a=4294967295, expect=720000)
    view("snap_tie_deg1_crank", "snapUnits", ch=0, a=4096, b=2, expect=R.bam(23, 360))
    view("snap_tie_half_crank", "snapUnits", ch=0, a=2048, b=1, expect=R.bam(23, 720))
    view("snap_tie_deg5_crank", "snapUnits", ch=0, a=4096, b=3, expect=R.bam(5, 72))
    view("snap_tie_half_cam", "snapUnits", ch=1, a=1024, b=1, expect=R.bam(23, 1440))
    view("snap_tie_deg1_cam", "snapUnits", ch=1, a=2048, b=2, expect=R.bam(23, 720))
    view("snap_tie_deg5_cam", "snapUnits", ch=2, a=2048, b=3, expect=R.bam(5, 144))
    view("snap_free", "snapUnits", ch=0, a=12345, b=0, expect=12345)
    view("snap_to_65536", "snapUnits", ch=0, a=65500, b=3, expect=65536)
    view("snap_raw_above_65536", "snapUnits", ch=0, a=70000, b=2, expect=65536)
    view("snap_raw_max_u32_free", "snapUnits", ch=1, a=4294967295, b=0, expect=65536)
    view("snap_unknown_mode", "snapUnits", ch=0, a=100, b=4, expect=100)
    view("snap_channel_3", "snapUnits", ch=3, a=100, b=2, expect=100)
    view("snap_zero", "snapUnits", ch=1, a=0, b=2, expect=0)
    view("snap_one_half_degree", "snapUnits", ch=0, a=91, b=1, expect=91)
    view("hit_exact", "hitEdge", "CAM1", ch=1, a=8192, b=0, expect=0)
    view("hit_miss_by_1", "hitEdge", "CAM1", ch=1, a=8193, b=0, expect=-1)
    view("hit_tie_lower_index", "hitEdge", "CAM1", ch=1, a=12288, b=4096, expect=0)
    view("hit_nearer_upper", "hitEdge", "CAM1", ch=1, a=12289, b=4096, expect=1)
    view("hit_tolerance_edge", "hitEdge", "CAM1", ch=1, a=0, b=8192, expect=0)
    view("hit_below_tolerance", "hitEdge", "CAM1", ch=1, a=0, b=8191, expect=-1)
    view("hit_raw_above_65536", "hitEdge", "CAM1", ch=1, a=70000, b=60000, expect=1)
    view("hit_max_u32", "hitEdge", "CAM1", ch=1, a=4294967295, b=4294967295, expect=1)
    view("hit_symmetric", "hitEdge", "CAM1", ch=0, a=100, b=65536, expect=-1)
    view("hit_disabled", "hitEdge", "CAM1", ch=2, a=100, b=65536, expect=-1)
    view("hit_channel_3", "hitEdge", "CAM1", ch=3, a=100, b=65536, expect=-1)
    view("edges_default", "domainEdges", "D", ch=0, expect=(0, 120, 0))
    view("edges_60_2", "domainEdges", "G60", ch=0, expect=(0, 116, 0))
    view("edges_windows", "domainEdges", "G60", ch=1, expect=(0, 2, 0))
    view("edges_held_high", "domainEdges", "NGC", ch=0)
    view("edges_third_duty", "domainEdges", "THREE", ch=0)
    view("edges_phase_not_applied", "domainEdges", "THREE", ch=1, expect=(0, 14, 0))
    view("edges_seven_third", "domainEdges", "SEVEN", ch=0, expect=(0, 14, 0))
    view("edges_32768", "domainEdges", "CAMBIG", ch=1, expect=(0, 32768, 0))
    view("edges_only_held", "domainEdges", "ONLYH", ch=0, expect=(0, 0, 1))
    view("edges_only_missing", "domainEdges", "ONLYM", ch=0, expect=(0, 0, 0))
    view("edges_initial_high", "domainEdges", "NGC", ch=1, expect=(0, 4, 1))
    view("edges_disabled", "domainEdges", "D", ch=1, expect=(1, 0, 0))
    view("edges_channel_3", "domainEdges", "D", ch=3, expect=(1, 0, 0))
    view("fine_loaded_cam", "windowsTooFine", "THREE", ch=2, expect=1)
    view("fine_missing_channel", "windowsTooFine", "THREE", ch=0, expect=0)
    view("fine_half_moon", "windowsTooFine", "G60", ch=1, expect=0)
    view("fine_crank_3", "windowsTooFine", "CWFINE", ch=0, expect=1)
    view("fine_crank_4", "windowsTooFine", "CWOK", ch=0, expect=0)
    view("fine_cam_wrap_1", "windowsTooFine", "CAMWRAP1", ch=1, expect=1)
    view("fine_cam_wrap_2", "windowsTooFine", "CAMWRAP2", ch=1, expect=0)
    view("fine_no_edges", "windowsTooFine", "CW0", ch=0, expect=0)
    view("fine_disabled", "windowsTooFine", "D", ch=1, expect=0)
    view("fine_channel_3", "windowsTooFine", "D", ch=3, expect=0)
    view("vr_default", "vrCheck", "D", expect=0)
    view("vr_60_2_half_moon", "vrCheck", "G60", expect=0)
    view("vr_loaded_fine_cam", "vrCheck", "THREE", expect=ST["VrToothTooNarrow"])
    view("vr_f12_odd_window_vanishes", "vrCheck", "F12ODD", expect=0)
    view("vr_f12_even_window", "vrCheck", "F12EVEN", expect=ST["VrToothTooNarrow"])
    view("vr_one_unit_crank_360", "vrCheck", "F12SOLO", expect=ST["VrToothTooNarrow"])
    return rows


def surface_rows():
    """`pre`: calls before the first sg_new. `range`: calls after sg_new on the default profile."""
    pre, rng = [], []

    def p(fn, args, result, text=""):
        pre.append(O([("section", "pre"), ("fn", fn), ("args", list(args)), ("result", result), ("text", text)]))

    def r(fn, args, result, text=""):
        rng.append(O([("section", "range"), ("fn", fn), ("args", list(args)), ("result", result),
                      ("text", text), ("revision", 1)]))

    BAD = ST["BadArgument"]
    big = 4294967295
    p("sg_abi_version", [], 1)
    p("sg_channels", [], 3)
    p("sg_io_cap", [], 65536)
    for code, name in ((0, "Ok"), (17, "TooFine"), (45, "RecTooLong"), (50, "JsonSyntax"), (53, "JsonTooLong"),
                       (54, "Unknown")):
        assert ST.get(name, code) == code
        p("sg_status_name", [code], 0, name)
    p("sg_domain_deg", [0], 360)
    p("sg_domain_deg", [2], 720)
    p("sg_domain_deg", [3], 0)
    p("sg_snap", [0, 4096, 2], snap_units(0, 4096, 2))
    p("sg_units_from_mdeg", [1, 90000], units_from_mdeg(1, 90000))
    p("sg_mdeg_from_units", [0, 65536], 360000)
    for fn in ("sg_revision", "sg_can_undo", "sg_can_redo", "sg_undo", "sg_redo", "sg_cycle_deg", "sg_out_len",
               "sg_edges_count", "sg_edges_initial", "sg_events_count", "sg_events_crc", "sg_min_gap",
               "sg_fine_mask"):
        p(fn, [], 0)
    p("sg_text_get", [0], 0)
    p("sg_load_json", [0], BAD)
    p("sg_load_json", [40000], BAD)
    p("sg_load_record", [0], BAD)
    p("sg_save_json", [], BAD)
    p("sg_save_record", [], BAD)
    p("sg_op", [OP["SetTeeth"], 0, 0, 36, 0, 0, 0], BAD)
    p("sg_drag", [0, 0, 0, 0, 100, 0], BAD)
    p("sg_domain_edges", [0], BAD)
    p("sg_compile", [], BAD)
    p("sg_vr_check", [], BAD)
    p("sg_ch_get", [0, 0], -1)
    p("sg_run_type", [0, 0], -1)
    p("sg_run_count", [0, 0], -1)
    p("sg_edge", [0, 0], -1)
    p("sg_hit_edge", [0, 0, 65536], -1)

    r("sg_revision", [], 1)
    r("sg_cycle_deg", [], 360)
    for args, result in (([0, 0], 1), ([0, 1], SYM), ([0, 2], 0), ([0, 3], 0), ([0, 4], 0), ([0, 5], 0),
                         ([0, 6], 0), ([0, 7], 60), ([0, 8], 1), ([0, 9], 2), ([0, 10], 0), ([0, 11], -1),
                         ([0, 256], -1), ([1, 0], 0), ([1, 7], -1), ([2, 0], 0), ([3, 0], -1), ([256, 0], -1)):
        r("sg_ch_get", args, result)
    r("sg_text_get", [0], 8, "untitled")
    r("sg_text_get", [1], 0)
    r("sg_text_get", [2], 0)
    r("sg_text_get", [3], 0)
    r("sg_text_get", [256], 0)
    r("sg_op", [256, 0, 0, 0, 0, 0, 0], BAD)
    r("sg_op", [256 + OP["SetTeeth"], 0, 0, 36, 0, 0, 0], BAD)
    r("sg_op", [OP["SetTeeth"], 256, 0, 36, 0, 0, 0], BAD)
    r("sg_op", [OP["SetTeeth"], 3, 0, 36, 0, 0, 0], BAD)
    r("sg_op", [OP["SetTeeth"], 0, 65536, 36, 0, 0, 0], BAD)
    r("sg_op", [OP["SetTeeth"], 0, 0, 36, 0, 0, 65536], BAD)
    r("sg_op", [OP["SetName"], 0, 0, 0, 0, 0, 65536], BAD)
    r("sg_op", [6, 0, 0, 1, 0, 0, 0], BAD)
    r("sg_drag", [256, 0, 0, 0, 100, 0], BAD)
    r("sg_drag", [0, 256, 0, 0, 100, 0], BAD)
    r("sg_drag", [0, 0, 256, 0, 100, 0], BAD)
    r("sg_drag", [3, 0, 0, 0, 100, 0], BAD)
    r("sg_drag", [0, 4, 0, 0, 100, 0], BAD)
    r("sg_drag", [0, 0, 0, 65537, 0, 0], BAD)
    r("sg_drag", [0, 0, 0, 0, 65537, 0], BAD)
    r("sg_load_json", [MAX_JSON_INPUT + 1], ST["JsonTooLong"])
    r("sg_load_json", [big], ST["JsonTooLong"])
    r("sg_load_json", [0], ST["JsonSyntax"])
    r("sg_load_record", [65537], ST["RecTooLong"])
    r("sg_load_record", [big], ST["RecTooLong"])
    r("sg_load_record", [0], ST["RecTooShort"])
    r("sg_load_record", [1], ST["RecTooShort"])
    r("sg_domain_deg", [256], 0)
    r("sg_snap", [256, 100, 2], 100)
    r("sg_snap", [0, 100, 256], 100)
    r("sg_snap", [0, 70000, 0], 65536)
    r("sg_units_from_mdeg", [256, 1000], 0)
    r("sg_units_from_mdeg", [0, big], 65536)
    r("sg_mdeg_from_units", [256, 100], 0)
    r("sg_mdeg_from_units", [1, big], 720000)
    r("sg_hit_edge", [256, 0, 0], -1)
    r("sg_hit_edge", [0, 0, big], -1)
    r("sg_domain_edges", [256], BAD)
    r("sg_domain_edges", [3], BAD)
    r("sg_domain_edges", [1], BAD)
    r("sg_domain_edges", [0], 0)
    r("sg_run_type", [0, 0], -1)
    r("sg_run_count", [0, 65536], -1)
    r("sg_edge", [0, 0], -1)
    r("sg_edge", [256, 0], -1)
    r("sg_status_name", [256], 0, "Unknown")
    r("sg_status_name", [big], 0, "Unknown")
    r("sg_vr_check", [], BAD)
    for fn in ("sg_events_count", "sg_min_gap", "sg_out_len", "sg_can_undo", "sg_undo", "sg_redo", "sg_fine_mask"):
        r(fn, [], 0)
    return pre, rng


# ---- JSON rows

def _outside_strings(text, fn):
    out = bytearray()
    i, n, in_string = 0, len(text), False
    while i < n:
        c = text[i]
        if in_string:
            out.append(c)
            if c == 0x5C:
                out.append(text[i + 1])
                i += 2
                continue
            if c == 0x22:
                in_string = False
        elif c == 0x22:
            in_string = True
            out.append(c)
        else:
            out += fn(c)
        i += 1
    return bytes(out)


def compact(text):
    return _outside_strings(text, lambda c: b"" if c in b" \n" else bytes((c,)))


def spread(text):
    return _outside_strings(text, lambda c: b"" if c in b" \n" else (
        b" \t\r\n" + bytes((c,)) + b"\n\r\t " if c in b"{}[]:," else bytes((c,))))


def json_rows():
    golden, accept, reject = [], [], []
    for name, p in all_golden():
        text = profile_to_json(p)
        assert R.encode(profile_from_json(text)) == R.encode(p)
        deg, n, crc, gap, vr, fine = summary(p)
        golden.append(O([("section", "golden"), ("name", name), ("record_hex", rec(p)), ("json_hex", text.hex()),
                         ("cycle_deg", deg), ("events", n), ("events_crc", crc), ("min_gap", gap),
                         ("vr", ST[vr]), ("vr_name", vr), ("fine", fine), ("summary", summary_text(p))]))

    G60 = gold("sixty_minus_two_halfmoon")
    B = profile_to_json(G60)
    names = set()

    def S(old, new, src=None):
        src = B if src is None else src
        assert old in src, old
        return src.replace(old, new, 1)

    def channels(text):
        return B[:B.index(b'[\n    {"mode"')] + text + b"\n}\n"

    def acc(name, text, p):
        assert name not in names, name
        names.add(name)
        assert len(text) <= MAX_JSON_INPUT and text != profile_to_json(p), name
        got = profile_from_json(text)
        assert R.encode(got) == R.encode(p), "accept row %s" % name
        accept.append(O([("section", "accept"), ("name", name), ("json_hex", text.hex()), ("record_hex", rec(p))]))

    def rej(name, text, expect):
        assert name not in names, name
        names.add(name)
        st = json_status(text)
        assert st == expect, "reject row %s: %s, expected %s" % (name, st, expect)
        reject.append(O([("section", "reject"), ("name", name), ("json_hex", text.hex()), ("status", ST[st]),
                         ("status_name", st)]))

    CH0 = (b'{"mode": "missing", "sensor": "hall", "polarity": "normal", "invert": false, "phase": 0, '
           b'"teeth": 60, "duty": [1, 2], "runs": [["t", 58], ["m", 2]]}')
    CH1 = (b'{"mode": "windows", "sensor": "hall", "polarity": "normal", "invert": false, "phase": 0, '
           b'"initial_high": false, "edges": [0, 32768]}')
    RUNS = b'"runs": [["t", 58], ["m", 2]]'
    assert CH0 in B and CH1 in B

    # ---- accept: not canonical, same profile
    acc("no_final_line_end", B[:-1], G60)
    acc("leading_white_space", b"\r\n\t " + B, G60)
    acc("compact", compact(B), G60)
    acc("white_space_everywhere", spread(B), G60)
    acc("root_members_reversed",
        b'{"channels": [' + CH0 + b", " + CH1 + b', null], "tags": "demo", "name": "60-2 + half-moon cam", '
        b'"key": "p_60_2_halfmoon", "version": 1, "format": "siggen.profile"}', G60)
    acc("channel_members_reversed", S(CH0, (
        b'{"runs": [["t", 58], ["m", 2]], "duty": [1, 2], "teeth": 60, "phase": 0, "invert": false, '
        b'"polarity": "normal", "sensor": "hall", "mode": "missing"}'), S(CH1, (
            b'{"edges": [0, 32768], "initial_high": false, "phase": 0, "invert": false, "polarity": "normal", '
            b'"sensor": "hall", "mode": "windows"}'))), G60)
    acc("escaped_strings", S(b'"p_60_2_halfmoon"', b'"p_60_2\\u005fhalfmoon"',
                             S(b'half-moon', b'half\\u002Dmoon', S(b'"demo"', b'"d\\u0065mo"'))), G60)
    acc("escaped_member_names", S(b'"key":', b'"\\u006bey":', S(b'"mode":', b'"\\u006Dode":',
                                  S(b'"channels":', b'"cha\\u006enels":'))), G60)
    acc("escaped_values", S(b'"missing"', b'"\\u006dissing"', S(b'["t", 58]', b'["\\u0074", 58]',
                            S(b'"hall"', b'"h\\u0061ll"', S(b'"normal"', b'"norm\\u0061l"')))), G60)
    slash = clone(G60)
    slash["name"] = "a/b \U0001F600 \"q\" \\"
    acc("solidus_and_surrogate_pair", S(b'"60-2 + half-moon cam"', b'"a\\/b \\ud83d\\uDE00 \\"q\\" \\\\"'), slash)
    utf = gold("utf8_name")
    acc("non_ascii_as_escapes", S(b"Z\xc3\xbcndung 60-2 \xe2\x9c\x93", b"Z\\u00fcndung 60-2 \\u2713",
                                  profile_to_json(utf)), utf)
    blank = gold("min_record_16")
    acc("empty_array_with_white_space", S(b'"edges": []', b'"edges": [ \n ]', profile_to_json(blank)), blank)
    acc("padded_to_32768_bytes", B + b" " * (MAX_JSON_INPUT - len(B)), G60)
    full = clone(G60)
    full["ch"][1]["edges"] = [100 * k for k in range(510)]
    acc("pool_exactly_full", S(b"[0, 32768]", b"[" + b",".join(b"%d" % (100 * k) for k in range(510)) + b"]"), full)

    # ---- reject: JsonSyntax (J3)
    SYN, SHP, VER = "JsonSyntax", "JsonShape", "JsonVersion"
    rej("empty_text", b"", SYN)
    rej("white_space_only", b" \n\t\r", SYN)
    rej("nan_root", b"NaN", SYN)
    rej("nan_phase", S(b'"phase": 0', b'"phase": NaN'), SYN)
    rej("infinity", S(b'"phase": 0', b'"phase": Infinity'), SYN)
    rej("minus_infinity", S(b'"phase": 0', b'"phase": -Infinity'), SYN)
    rej("trailing_comma_object", S(b"null\n  ]\n}", b"null\n  ],\n}"), SYN)
    rej("trailing_comma_array", S(b"[0, 32768]", b"[0, 32768,]"), SYN)
    rej("leading_zero", S(b'"teeth": 60', b'"teeth": 060'), SYN)
    rej("plus_sign", S(b'"teeth": 60', b'"teeth": +60'), SYN)
    rej("point_without_digits", S(b'"teeth": 60', b'"teeth": 60.'), SYN)
    rej("leading_point", S(b'"teeth": 60', b'"teeth": .5'), SYN)
    rej("exponent_without_digits", S(b'"teeth": 60', b'"teeth": 6e'), SYN)
    rej("minus_alone", S(b'"teeth": 60', b'"teeth": -'), SYN)
    rej("hexadecimal_number", S(b'"teeth": 60', b'"teeth": 0x3c'), SYN)
    rej("single_quotes", S(b'"demo"', b"'demo'"), SYN)
    rej("unterminated_string", B[:B.index(b"demo") + 2], SYN)
    rej("raw_line_feed_in_string", S(b'"demo"', b'"de\nmo"'), SYN)
    rej("raw_tab_in_string", S(b'"demo"', b'"de\tmo"'), SYN)
    rej("nul_in_string", S(b'"demo"', b'"de\x00mo"'), SYN)
    rej("escape_x", S(b'"demo"', b'"\\x64emo"'), SYN)
    rej("escape_u_bad_digit", S(b'"demo"', b'"\\u00g4emo"'), SYN)
    rej("escape_u_short", S(b'"demo"', b'"\\u64"'), SYN)
    rej("lone_high_surrogate", S(b'"demo"', b'"\\ud800"'), SYN)
    rej("lone_low_surrogate", S(b'"demo"', b'"\\udc00"'), SYN)
    rej("high_surrogate_then_letter", S(b'"demo"', b'"\\ud800\\u0041"'), SYN)
    rej("high_surrogate_twice", S(b'"demo"', b'"\\ud800\\ud800"'), SYN)
    rej("utf8_bad_continuation", S(b'"demo"', b'"\xc3\x28"'), SYN)
    rej("utf8_overlong_2", S(b'"demo"', b'"\xc0\x80"'), SYN)
    rej("utf8_overlong_3", S(b'"demo"', b'"\xe0\x80\x80"'), SYN)
    rej("utf8_surrogate", S(b'"demo"', b'"\xed\xa0\x80"'), SYN)
    rej("utf8_above_10ffff", S(b'"demo"', b'"\xf4\x90\x80\x80"'), SYN)
    rej("utf8_truncated", S(b'"demo"', b'"\xe2\x82"'), SYN)
    rej("utf8_lone_continuation", S(b'"demo"', b'"\x80"'), SYN)
    rej("byte_order_mark", b"\xef\xbb\xbf" + B, SYN)
    rej("nul_after_text", B + b"\x00", SYN)
    rej("two_values", B + B, SYN)
    rej("trailing_garbage", B + b"x", SYN)
    rej("depth_17", b"[" * 17 + b"]" * 17, SYN)
    rej("depth_17_inside_profile", S(b'"tags": "demo"', b'"tags": ' + b"[" * 16 + b"]" * 16), SYN)
    rej("missing_colon", S(b'"version": 1', b'"version" 1'), SYN)
    rej("missing_comma", S(b'"version": 1,', b'"version": 1'), SYN)
    rej("literal_wrong_case", S(b'"invert": false', b'"invert": False'), SYN)
    rej("unquoted_member_name", S(b'"key":', b"key:"), SYN)
    rej("closing_brace_missing", B[:-2], SYN)
    rej("comment", S(b"{\n", b"{ // profile\n"), SYN)
    rej("form_feed_as_white_space", b"\x0c" + B, SYN)
    rej("no_break_space_as_white_space", b"\xc2\xa0" + B, SYN)
    rej("syntax_error_after_unknown_member", S(b'"tags"', b'"tagz"')[:-2], SYN)
    # ---- reject: JsonShape (J4a root, J4b)
    rej("root_array", b"[]", SHP)
    rej("root_string", b'"siggen.profile"', SHP)
    rej("root_number", b"1", SHP)
    rej("root_null", b"null", SHP)
    rej("root_depth_16", b"[" * 16 + b"]" * 16, SHP)
    rej("empty_object", b"{}", SHP)
    rej("unknown_root_member", S(b'  "tags": "demo",\n', b'  "tags": "demo",\n  "comment": "x",\n'), SHP)
    rej("repeated_root_member", S(b'  "tags": "demo",\n', b'  "tags": "demo",\n  "tags": "demo",\n'), SHP)
    rej("repeated_version_same_value", S(b'  "version": 1,\n', b'  "version": 1,\n  "version": 1,\n'), SHP)
    rej("missing_tags", S(b'  "tags": "demo",\n', b""), SHP)
    rej("missing_format", S(b'  "format": "siggen.profile",\n', b""), SHP)
    rej("missing_version", S(b'  "version": 1,\n', b""), SHP)
    rej("member_name_wrong_case", S(b'"key":', b'"Key":'), SHP)
    rej("key_is_number", S(b'"key": "p_60_2_halfmoon"', b'"key": 60'), SHP)
    rej("name_is_null", S(b'"name": "60-2 + half-moon cam"', b'"name": null'), SHP)
    rej("tags_is_array", S(b'"tags": "demo"', b'"tags": []'), SHP)
    rej("tags_depth_16", S(b'"tags": "demo"', b'"tags": ' + b"[" * 15 + b"]" * 15), SHP)
    rej("channels_is_object", channels(b"{}"), SHP)
    rej("channels_two", S(b",\n    null\n", b"\n"), SHP)
    rej("channels_four", S(b"    null\n", b"    null,\n    null\n"), SHP)
    rej("channel_is_number", S(b"    null\n", b"    0\n"), SHP)
    rej("channel_is_false", S(b"    null\n", b"    false\n"), SHP)
    rej("channel_is_array", S(b"    null\n", b"    []\n"), SHP)
    rej("channel_empty_object", S(b"    null\n", b"    {}\n"), SHP)
    rej("unknown_channel_member", S(b'"phase": 0', b'"phase": 0, "ref": 0'), SHP)
    rej("repeated_channel_member", S(b'"phase": 0', b'"phase": 0, "phase": 0'), SHP)
    rej("mode_is_number", S(b'"mode": "missing"', b'"mode": 1'), SHP)
    rej("sensor_is_number", S(b'"sensor": "hall"', b'"sensor": 0'), SHP)
    rej("polarity_is_literal", S(b'"polarity": "normal"', b'"polarity": false'), SHP)
    rej("invert_is_number", S(b'"invert": false', b'"invert": 0'), SHP)
    rej("invert_is_null", S(b'"invert": false', b'"invert": null'), SHP)
    rej("initial_high_is_string", S(b'"initial_high": false', b'"initial_high": "false"'), SHP)
    rej("phase_is_string", S(b'"phase": 0', b'"phase": "0"'), SHP)
    rej("phase_negative", S(b'"phase": 0', b'"phase": -1'), SHP)
    rej("phase_minus_zero", S(b'"phase": 0', b'"phase": -0'), SHP)
    rej("phase_fraction", S(b'"phase": 0', b'"phase": 1.0'), SHP)
    rej("phase_exponent", S(b'"phase": 0', b'"phase": 1e2'), SHP)
    rej("phase_65536", S(b'"phase": 0', b'"phase": 65536'), SHP)
    rej("phase_30_digits", S(b'"phase": 0', b'"phase": 1' + b"0" * 29), SHP)
    rej("phase_2_pow_32", S(b'"phase": 0', b'"phase": 4294967296'), SHP)
    rej("teeth_65536", S(b'"teeth": 60', b'"teeth": 65536'), SHP)
    rej("duty_three_entries", S(b'"duty": [1, 2]', b'"duty": [1, 2, 3]'), SHP)
    rej("duty_one_entry", S(b'"duty": [1, 2]', b'"duty": [1]'), SHP)
    rej("duty_256", S(b'"duty": [1, 2]', b'"duty": [1, 256]'), SHP)
    rej("duty_is_number", S(b'"duty": [1, 2]', b'"duty": 2'), SHP)
    rej("duty_string_entry", S(b'"duty": [1, 2]', b'"duty": [1, "2"]'), SHP)
    rej("runs_is_number", S(RUNS, b'"runs": 60'), SHP)
    rej("run_is_not_a_pair", S(RUNS, b'"runs": ["t", 58]'), SHP)
    rej("run_pair_empty", S(RUNS, b'"runs": [[], ["m", 2]]'), SHP)
    rej("run_pair_one_entry", S(RUNS, b'"runs": [["t"], ["m", 2]]'), SHP)
    rej("run_pair_three_entries", S(RUNS, b'"runs": [["t", 58, 0], ["m", 2]]'), SHP)
    rej("run_letter_is_number", S(RUNS, b'"runs": [[0, 58], ["m", 2]]'), SHP)
    rej("run_count_is_string", S(RUNS, b'"runs": [["t", "58"], ["m", 2]]'), SHP)
    rej("run_count_fraction", S(RUNS, b'"runs": [["t", 58.0], ["m", 2]]'), SHP)
    rej("edge_is_string", S(b"[0, 32768]", b'[0, "32768"]'), SHP)
    rej("edge_65536", S(b"[0, 32768]", b"[0, 65536]"), SHP)
    rej("edge_negative", S(b"[0, 32768]", b"[-1, 32768]"), SHP)
    rej("edges_is_number", S(b'"edges": [0, 32768]', b'"edges": 0'), SHP)
    rej("runs_then_edges", S(RUNS, RUNS + b', "edges": []'), SHP)
    rej("edges_then_runs", S(b'"edges": [0, 32768]', b'"edges": [0, 32768], "runs": []'), SHP)
    rej("symmetric_with_runs", S(b'"mode": "missing"', b'"mode": "symmetric"'), SHP)
    rej("symmetric_without_duty", S(b', "duty": [1, 2], ' + RUNS, b"", S(b'"mode": "missing"', b'"mode": "symmetric"')), SHP)
    rej("missing_without_runs", S(b", " + RUNS, b""), SHP)
    rej("windows_with_teeth", S(b'"initial_high": false', b'"teeth": 0, "initial_high": false'), SHP)
    rej("windows_without_initial_high", S(b'"initial_high": false, ', b""), SHP)
    rej("channel_without_mode", S(b'"mode": "windows", ', b""), SHP)
    rej("unknown_member_before_bad_key", S(b'  "key": "p_60_2_halfmoon",\n', b'  "comment": 1,\n  "key": "p 60",\n'), SHP)
    rej("shape_error_before_validation", S(b"    null\n", b"    null,\n    null\n", S(b'"teeth": 60', b'"teeth": 0')), SHP)
    rej("string_edge_before_pool_end", S(b"[0, 32768]", b'["x", ' + b", ".join(b"%d" % k for k in range(513)) + b"]"), SHP)
    # ---- reject: JsonVersion (J4a)
    rej("version_2", S(b'"version": 1', b'"version": 2'), VER)
    rej("version_2_channels_first",
        b'{"channels": "none", "version": 2, "format": "siggen.profile", "key": "a", "name": "", "tags": ""}', VER)
    rej("version_0", S(b'"version": 1', b'"version": 0'), VER)
    rej("version_is_string", S(b'"version": 1', b'"version": "1"'), VER)
    rej("version_fraction", S(b'"version": 1', b'"version": 1.0'), VER)
    rej("version_exponent", S(b'"version": 1', b'"version": 1e0'), VER)
    rej("version_is_true", S(b'"version": 1', b'"version": true'), VER)
    rej("format_other", S(b'"siggen.profile"', b'"siggen.profiles"'), VER)
    rej("format_wrong_case", S(b'"siggen.profile"', b'"Siggen.profile"'), VER)
    rej("format_is_number", S(b'"format": "siggen.profile"', b'"format": 1'), VER)
    rej("version_after_unknown_member", b'{"comment": 1, "version": 3}', VER)
    rej("version_repeated_second_wrong", S(b'  "version": 1,\n', b'  "version": 1,\n  "version": 2,\n'), VER)
    rej("format_escaped_name_wrong_value", S(b'"format": "siggen.profile"', b'"\\u0066ormat": "x"'), VER)
    # ---- reject: JsonTooLong (J2)
    rej("too_long_32769_bytes", B + b" " * (MAX_JSON_INPUT + 1 - len(B)), "JsonTooLong")
    # ---- reject: statuses of the signal model, raised by the walk (J4b) in document order
    rej("key_with_space", S(b'"p_60_2_halfmoon"', b'"p 60"'), "BadKey")
    rej("key_empty", S(b'"p_60_2_halfmoon"', b'""'), "BadKey")
    rej("key_64_bytes", S(b'"p_60_2_halfmoon"', b'"' + b"k" * 64 + b'"'), "BadKey")
    rej("key_escaped_nul", S(b'"p_60_2_halfmoon"', b'"a\\u0000"'), "BadKey")
    rej("key_non_ascii", S(b'"p_60_2_halfmoon"', b'"\xc3\xa9"'), "BadKey")
    rej("bad_key_before_unknown_member", S(b'"p_60_2_halfmoon"', b'"p 60"', S(b'"tags"', b'"tagz"')), "BadKey")
    rej("name_64_bytes", S(b'"60-2 + half-moon cam"', b'"' + b"n" * 64 + b'"'), "BadText")
    rej("name_escaped_line_feed", S(b'"60-2 + half-moon cam"', b'"a\\nb"'), "BadText")
    rej("name_escaped_nul", S(b'"60-2 + half-moon cam"', b'"a\\u0000b"'), "BadText")
    rej("name_raw_del", S(b'"60-2 + half-moon cam"', b'"a\x7fb"'), "BadText")
    rej("tags_escaped_del", S(b'"demo"', b'"\\u007f"'), "BadText")
    rej("mode_unknown", S(b'"mode": "missing"', b'"mode": "pulse"'), "BadMode")
    rej("mode_wrong_case", S(b'"mode": "missing"', b'"mode": "Missing"'), "BadMode")
    rej("mode_empty", S(b'"mode": "missing"', b'"mode": ""'), "BadMode")
    rej("bad_mode_before_fourth_channel", S(b"    null\n", b"    null,\n    null\n", S(b'"mode": "missing"', b'"mode": "pulse"')), "BadMode")
    rej("sensor_unknown", S(b'"sensor": "hall"', b'"sensor": "magneto"'), "BadSensor")
    rej("polarity_unknown", S(b'"polarity": "normal"', b'"polarity": "reversed"'), "BadSensor")
    rej("run_letter_unknown", S(b'["t", 58]', b'["x", 58]'), "BadRuns")
    rej("run_letter_upper_case", S(b'["t", 58]', b'["T", 58]'), "BadRuns")
    rej("run_letter_unknown_without_count", S(b'["t", 58]', b'["x"]'), "BadRuns")
    rej("run_count_0", S(b'["t", 58]', b'["t", 0]'), "BadRuns")
    rej("run_count_16384", S(b'["t", 58]', b'["t", 16384]'), "BadRuns")
    rej("run_count_0_before_third_entry", S(b'["t", 58]', b'["t", 0, 1]'), "BadRuns")
    rej("pool_513_words", S(b"[0, 32768]", b"[" + b", ".join(b"%d" % k for k in range(511)) + b"]"), "PoolOverflow")
    rej("pool_end_before_string_edge", S(b"[0, 32768]", b"[" + b", ".join(b"%d" % k for k in range(511)) + b', "x"]'), "PoolOverflow")
    rej("pool_513_edges_one_channel", channels(b"[\n    null,\n    null,\n    " + S(b"[0, 32768]", b"[" + b", ".join(b"%d" % k for k in range(513)) + b"]", CH1) + b"\n  ]"), "PoolOverflow")
    # ---- reject: validateProfile (J5)
    rej("no_channel", channels(b"[\n    null,\n    null,\n    null\n  ]"), "NoChannel")
    rej("teeth_0", S(b'"teeth": 60', b'"teeth": 0'), "BadTeeth")
    rej("duty_equal", S(b'"duty": [1, 2]', b'"duty": [2, 2]'), "BadDuty")
    rej("duty_0", S(b'"duty": [1, 2]', b'"duty": [0, 2]'), "BadDuty")
    rej("too_fine", S(b'"teeth": 60', b'"teeth": 60000'), "TooFine")
    rej("runs_sum_differs", S(b'"teeth": 60', b'"teeth": 61'), "BadRuns")
    rej("runs_empty", S(RUNS, b'"runs": []'), "BadRuns")
    rej("edges_odd_count", S(b"[0, 32768]", b"[0]"), "BadEdges")
    rej("edges_descending", S(b"[0, 32768]", b"[32768, 0]"), "BadEdges")
    rej("edges_equal", S(b"[0, 32768]", b"[5, 5]"), "BadEdges")
    return golden, accept, reject


# ---------------------------------------------------------------- rendering

def _render(fmt, contract, sections):
    rows = [row for _, section in sections for row in section]
    counts = ", ".join('"%s": %d' % (name, len(section)) for name, section in sections)
    head = ["{", '  "format": "%s",' % fmt, '  "version": 1,', '  "contract": "%s",' % contract,
            '  "generator": "contracts/editor/reference_edit.py",', '  "counts": {%s},' % counts, '  "rows": [']
    return ("\n".join(head) + "\n" + ",\n".join("    " + _j(r) for r in rows) + "\n  ]\n}\n").encode("ascii")


_RENDER_CACHE = {}


def render_edit_ops():
    if "edit" not in _RENDER_CACHE:
        pre, rng = surface_rows()
        _RENDER_CACHE["edit"] = _render("siggen.edit_ops_fixture", "contracts/editor/README.md", [
            ("ops", op_rows()), ("drags", drag_rows()), ("sessions", session_rows()), ("views", view_rows()),
            ("pre", pre), ("range", rng)])
    return _RENDER_CACHE["edit"]


def render_profile_json():
    if "json" not in _RENDER_CACHE:
        golden, accept, reject = json_rows()
        _RENDER_CACHE["json"] = _render("siggen.profile_json_fixture", "contracts/profile_json/README.md", [
            ("golden", golden), ("accept", accept), ("reject", reject)])
    return _RENDER_CACHE["json"]


def expected_files():
    files = [(EDIT_FIXTURE, render_edit_ops()), (JSON_FIXTURE, render_profile_json())]
    for name, p in all_golden():
        files.append(("%s/%s.json" % (GOLDEN_DIR, name), profile_to_json(p)))
    return files


def write_all():
    for path, data in expected_files():
        full = os.path.join(ROOT, path)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, "wb") as fh:
            fh.write(data)
        print("wrote %s bytes=%d sha256=%s" % (path, len(data), hashlib.sha256(data).hexdigest()))
    return 0


def check_fixtures():
    failures = 0
    try:
        files = expected_files()
    except (SigError, AssertionError, ValueError, KeyError, TypeError, IndexError) as e:
        print("FAIL the fixtures cannot be derived: %s: %s" % (type(e).__name__, e))
        print("edit-reference: 2 fixtures, 1 failure(s)")
        return 1
    for path, data in files:
        try:
            with open(os.path.join(ROOT, path), "rb") as fh:
                have = fh.read()
        except OSError as e:
            print("FAIL cannot read %s: %s" % (path, e.strerror))
            failures += 1
            continue
        if have != data:
            n = min(len(have), len(data))
            off = next((i for i in range(n) if have[i] != data[i]), n)
            print("FAIL %s differs from the reference at byte %d (file %d bytes, reference %d bytes)"
                  % (path, off, len(have), len(data)))
            failures += 1
    want = set(os.path.basename(path) for path, _ in files if path.startswith(GOLDEN_DIR + "/"))
    try:
        have_names = set(os.listdir(os.path.join(ROOT, GOLDEN_DIR)))
    except OSError:
        have_names = set()
    for extra in sorted(have_names - want):
        print("FAIL %s/%s is not a golden file of the reference" % (GOLDEN_DIR, extra))
        failures += 1
    print("edit-reference: 2 fixtures, %d failure(s)" % failures)
    return 1 if failures else 0


# ---------------------------------------------------------------- selfcheck

def _cyclic_close(e1, e2):
    """Same count and states; every angle within 1 unit, cyclically (the lists may be rotated by one)."""
    n = len(e1)
    if n != len(e2):
        return False
    for shift in (0, 1, n - 1):
        if all(e1[k][1] == e2[(k + shift) % n][1]
               and min((e1[k][0] - e2[(k + shift) % n][0]) % CYCLE, (e2[(k + shift) % n][0] - e1[k][0]) % CYCLE) <= 1
               for k in range(n)):
            return True
    return False


def conversion_cases():
    """6.3: what SetMode -> windows keeps. Returns the number of channels checked."""
    done = 0
    base = base_profiles()
    profiles = all_golden() + [(n, base[n]) for n in ("SEVEN", "TWOT", "HELD", "ONLYH", "ONLYM", "CAMS", "PF_X", "T256")]
    for name, p in profiles:
        for i in range(3):
            c = p["ch"][i]
            if c is None or c["mode"] == WIN:
                continue
            st, q = apply(p, OP["SetMode"], i, a=WIN)
            if st == "PoolOverflow":
                continue
            assert st == "Ok", (name, i, st)
            assert level_without_phase(c) == level_without_phase(q["ch"][i]), (name, i)
            deg, e1 = R.compile_profile(p)
            _, e2 = R.compile_profile(q)
            if i == 0 and deg == 720:
                assert _cyclic_close(e1, e2), "conversion of %s channel %d moves an event by more than 1 unit" % (name, i)
            else:
                assert e1 == e2, "conversion of %s channel %d changes the compiled events" % (name, i)
            done += 1
    return done


def longest_text_bound():
    """Upper bound of the canonical text length: widest fixed parts, 512 pool words of 14 bytes, three
    strings of 63 bytes with every byte escaped."""
    wide = dict(mode=MISS, sensor=2, polarity=1, invert=False, phase=65535, teeth=65535, num=255, den=255,
                runs=[], edges=[], initial_high=False)
    line = max(len(_channel_json(wide)), len(_channel_json(dict(wide, mode=WIN)))) + 2
    root = len(b'{\n  "format": "siggen.profile",\n  "version": 1,\n  "key": "",\n  "name": "",\n  "tags": "",\n'
               b'  "channels": [\n  ]\n}\n')
    return root + 3 * line + MAX_POOL * len('["t", 16383], ') + 3 * 2 * R.MAX_STR


def selfcheck():
    import json    # cross-check of the emitter only; never used to read a profile in this model

    # tokenizer cases of plan 18, section 6.7
    assert json_status(b"NaN") == "JsonSyntax"
    g60 = profile_to_json(gold("sixty_minus_two_halfmoon"))
    assert json_status(g60.replace(b'  "tags": "demo",\n', b'  "tags": "demo",\n  "tags": "demo",\n')) == "JsonShape"
    assert json_status(g60.replace(b'"demo"', b'"\\ud800"')) == "JsonSyntax"
    assert json_status(b"[" * 17 + b"]" * 17) == "JsonSyntax"
    assert json_status(b"[" * 16 + b"]" * 16) == "JsonShape"
    utf = profile_to_json(gold("utf8_name"))
    assert "Zündung 60-2 ✓".encode("utf-8") in utf and b"\\u" not in utf
    print("tokenizer: NaN, repeated member, lone surrogate, depth 17 refused; non-ASCII name emitted raw")

    # UTF-8 validator against Python's strict decoder
    probes = (0x00, 0x7F, 0x80, 0x8F, 0x90, 0x9F, 0xA0, 0xBF, 0xC0, 0xFF)
    n_utf = 0
    for b0 in range(0x80, 0x100):
        for b1 in probes:
            for b2 in (0x7F, 0x80, 0xBF, 0xC0):
                for b3 in (0x7F, 0x80, 0xBF, 0xC0):
                    for k in (1, 2, 3, 4):
                        buf = bytes((b0, b1, b2, b3))[:k]
                        try:
                            good = len(buf.decode("utf-8")) == 1
                        except UnicodeDecodeError:
                            good = False
                        assert (utf8_sequence_length(buf, 0) == k) == good, buf
                        n_utf += 1
    print("utf-8 validator: %d sequences agree with the strict decoder" % n_utf)

    # canonical text: round trip, record <-> text, prefixes, emitter against the json module
    longest = ("", 0)
    for name, p in all_golden():
        text = profile_to_json(p)
        assert text.count(b"\n") == 12 and text.endswith(b"\n  ]\n}\n")
        q = profile_from_json(text)
        assert R.encode(q) == R.encode(p) and profile_to_json(q) == text
        assert R.encode(R.decode(R.encode(p))) == R.encode(p)
        assert json_status(text[:-1]) == "Ok"
        d = json.loads(text.decode("utf-8"))
        assert list(d) == ["format", "version", "key", "name", "tags", "channels"]
        assert (d["key"], d["name"], d["tags"]) == (p["key"], p["name"], p["tags"])
        assert [c is None for c in d["channels"]] == [c is None for c in p["ch"]]
        for dc, c in zip(d["channels"], p["ch"]):
            if c is not None:
                assert dc["mode"] == MODE_NAMES[c["mode"]] and dc["phase"] == c["phase"]
                assert dc.get("edges", []) == c["edges"]
                assert [tuple(x) for x in dc.get("runs", [])] == [(RUN_LETTERS[t], n) for t, n in c["runs"]]
        if len(text) > longest[1]:
            longest = (name, len(text))
    for name in ("sixty_minus_two_halfmoon", "utf8_name", "min_record_16"):
        text = profile_to_json(gold(name))
        for k in range(len(text) - 1):
            assert json_status(text[:k]) == "JsonSyntax", (name, k)
    bound = longest_text_bound()
    assert longest[1] <= bound <= MAX_JSON_TEXT
    print("canonical text: %d golden profiles round-trip; every strict prefix of 3 texts is JsonSyntax" % len(all_golden()))
    print("longest canonical text: %s, %d bytes; upper bound %d bytes; kMaxProfileJsonText %d"
          % (longest[0], longest[1], bound, MAX_JSON_TEXT))

    # conversion to windows keeps the domain level and the compiled events
    print("conversion to windows: %d channels keep their level and their compiled events" % conversion_cases())

    # the fixtures
    for path, data in expected_files()[:2]:
        text = data.decode("ascii")
        sections = {}
        for line in text.split("\n"):
            if line.startswith('    {"section": "'):
                key = line.split('"')[3]
                sections[key] = sections.get(key, 0) + 1
        print("%s bytes=%d lines=%d sha256=%s %s" % (path, len(data), data.count(b"\n"),
              hashlib.sha256(data).hexdigest(), " ".join("%s=%d" % kv for kv in sections.items())))
    edit = render_edit_ops().decode("ascii")
    assert edit.count('"page": true') >= 12
    print("selfcheck ok")
    return 0


def main(argv):
    if argv[1:] == ["--check-fixtures"]:
        return check_fixtures()
    if argv[1:] == ["--selfcheck"]:
        return selfcheck()
    if argv[1:] == ["--emit", "edit_ops"]:
        sys.stdout.buffer.write(render_edit_ops())
        return 0
    if argv[1:] == ["--emit", "profile_json"]:
        sys.stdout.buffer.write(render_profile_json())
        return 0
    if len(argv) == 3 and argv[1] == "--emit-golden" and argv[2] in dict(all_golden()):
        sys.stdout.buffer.write(profile_to_json(gold(argv[2])))
        return 0
    if argv[1:] == ["--write"]:
        return write_all()
    sys.stderr.write(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
