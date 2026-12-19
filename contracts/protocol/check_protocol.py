#!/usr/bin/env python3
"""check_protocol.py <protocol.json> <fixture dir>

Validates the shape of contracts/protocol.json and every frame of every fixture row against it
(plan 20 section 6.5): known frame names, member types, required members, ranges, enums, the
closed error-code list, `since`, and the row structure. Prints violations, then the last line
`schema_violations=<n>`; exit code 1 when n > 0. Rows with "neg": true carry deliberately malformed
client frames and their `send` members are not validated (their expectations always are).
Python 3.8+, standard library only.
"""
import glob
import json
import os
import re
import sys

SECTIONS = """greeting legacy_hello legacy_control legacy_unsupported hello_caps hello_version
unknown_verb frame_errors put_get put_replace list_paging list_escape delete apply_scratch
apply_stored status compile_paging compile_builtin_parity phase too_many_events errors limits
base64""".split()
TYPES = {"int", "string", "bool", "base64", "array", "object"}
B64 = re.compile(r"^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$")
bad = []


def v(msg):
    bad.append(msg)


def type_ok(t, x):
    if t == "int":
        return isinstance(x, int) and not isinstance(x, bool)
    if t == "string":
        return isinstance(x, str)
    if t == "bool":
        return isinstance(x, bool)
    if t == "base64":
        return isinstance(x, str) and bool(B64.match(x))
    if t == "array":
        return isinstance(x, list)
    if t == "object":
        return isinstance(x, dict)
    return False


def check_schema(p):
    for k in ("version", "framing", "limits", "errors", "frames"):
        if k not in p:
            v("protocol.json: missing %s" % k)
    if p.get("version") != 2:
        v("protocol.json: version must be 2")
    fr = p.get("framing", {})
    mm = fr.get("max_members")
    if isinstance(mm, bool) or not isinstance(mm, int) or mm != 16:
        v("protocol.json: framing.max_members must be the integer 16 (R-L3)")
    elif any(len(f.get("members", {})) + 1 > mm for f in p.get("frames", {}).values() if f.get("dir") == "c2d"):
        v("protocol.json: a client frame declares more members than framing.max_members")
    if len(p.get("errors", [])) != len(set(p.get("errors", []))):
        v("protocol.json: duplicate error code")
    for name, f in p.get("frames", {}).items():
        if f.get("dir") not in ("c2d", "d2c"):
            v("frame %s: dir" % name)
        if f.get("since") not in (1, 2):
            v("frame %s: since" % name)
        for m, spec in f.get("members", {}).items():
            if spec.get("type") not in TYPES:
                v("frame %s.%s: type %r" % (name, m, spec.get("type")))
            if "req" not in spec:
                v("frame %s.%s: req missing" % (name, m))
            if "enum" in spec and not isinstance(spec["enum"], list):
                v("frame %s.%s: enum" % (name, m))
        for r in f.get("reply", []):
            if r not in p["frames"]:
                v("frame %s: reply %s unknown" % (name, r))


def check_frame(p, fr, where, direction, send, partial=False):
    if "$raw" in fr or "$close" in fr or "$catalog" in fr:
        return
    t = fr.get("t")
    spec = p["frames"].get(t)
    if spec is None:
        if not send:
            v("%s: unknown frame %r" % (where, t))
        return
    if spec["dir"] != direction:
        v("%s: frame %s has direction %s" % (where, t, spec["dir"]))
        return
    mm = p.get("framing", {}).get("max_members")
    if direction == "c2d" and isinstance(mm, int) and len(fr) > mm:
        v("%s: %s has %d members, the device reads %d (framing.max_members)" % (where, t, len(fr), mm))
    for m, ms in spec["members"].items():
        if ms.get("req") and m not in fr and not partial:
            v("%s: %s misses required member %s" % (where, t, m))
    for m, x in fr.items():
        if m == "t":
            continue
        ms = spec["members"].get(m)
        if ms is None:
            if not send:
                v("%s: %s has undeclared member %s" % (where, t, m))
            continue
        if not type_ok(ms["type"], x):
            v("%s: %s.%s has the wrong type" % (where, t, m))
            continue
        if "min" in ms and isinstance(x, int) and x < ms["min"]:
            v("%s: %s.%s below min" % (where, t, m))
        if "max" in ms and isinstance(x, int) and x > ms["max"]:
            v("%s: %s.%s above max" % (where, t, m))
        if "enum" in ms and x not in ms["enum"]:
            v("%s: %s.%s not in enum" % (where, t, m))
    if t == "ack" and fr.get("ok") is False and "code" in fr and fr["code"] not in p["errors"]:
        v("%s: ack code %s not in the closed list" % (where, fr["code"]))
    if t == "ack" and fr.get("ok") is False and "err" not in fr:
        v("%s: failed ack without err" % where)


def check_rows(p, d):
    names = {}
    n = 0
    for path in sorted(glob.glob(os.path.join(d, "*.ndjson"))):
        sec_file = os.path.basename(path)[:-len(".ndjson")]
        if sec_file not in SECTIONS:
            v("%s: unknown section file" % path)
        for ln, line in enumerate(open(path, encoding="utf-8"), 1):
            if not line.strip():
                continue
            n += 1
            where = "%s:%d" % (os.path.basename(path), ln)
            try:
                r = json.loads(line)
            except ValueError:
                v("%s: not JSON" % where)
                continue
            if r.get("section") != sec_file:
                v("%s: section %r in file %s" % (where, r.get("section"), sec_file))
            nm = r.get("name")
            if not isinstance(nm, str) or not nm:
                v("%s: name" % where)
            if (r.get("section"), nm) in names:
                v("%s: duplicate row name" % where)
            names[(r.get("section"), nm)] = 1
            tr = r.get("transports", ["tcp", "ws"])
            if not tr or any(t not in ("tcp", "ws") for t in tr):
                v("%s: transports" % where)
            for k in r:
                if k not in ("section", "name", "transports", "opts", "store", "neg", "board", "steps"):
                    v("%s: unknown row member %s" % (where, k))
            if "board" in r and r["board"] is not True:
                v("%s: board must be true" % where)
            if r.get("board") is True:
                if "store" in r or "opts" in r:
                    v("%s: a board row has no store and no opts" % where)
                if not str(nm).startswith("board_"):
                    v("%s: a board row is named board_..." % where)
            steps = r.get("steps")
            if not isinstance(steps, list) or not steps:
                v("%s: steps" % where)
                continue
            for si, st in enumerate(steps):
                w = "%s step %d" % (where, si)
                if "send" not in st and "expect" not in st:
                    v("%s: empty step" % w)
                if "send" in st:
                    snd = st["send"]
                    if not isinstance(snd, dict):
                        v("%s: send is not an object" % w)
                    elif "$raw" in snd:
                        if not isinstance(snd["$raw"], str):
                            v("%s: $raw" % w)
                    elif not r.get("neg"):
                        check_frame(p, snd, w + " send", "c2d", True)
                    if r.get("board") is True and isinstance(snd, dict) and isinstance(snd.get("key"), str) \
                            and snd["key"] and not snd["key"].startswith("c20t_"):
                        if not r.get("neg"):
                            v("%s: a board row uses only keys starting c20t_" % w)
                for e in st.get("expect", []):
                    if not isinstance(e, dict):
                        v("%s: expect entry" % w)
                        continue
                    check_frame(p, e, w + " expect", "d2c", False, r.get("board") is True)
    return n


def main(argv):
    if len(argv) != 2:
        sys.stderr.write(__doc__)
        return 2
    try:
        p = json.load(open(argv[0], encoding="utf-8"))
    except (OSError, ValueError) as e:
        print("schema_violations=NO-FILE %s" % e)
        return 2
    check_schema(p)
    n = check_rows(p, argv[1])
    for b in bad:
        print("VIOLATION " + b)
    print("rows_checked=%d" % n)
    print("schema_violations=%d" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
