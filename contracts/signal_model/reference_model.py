#!/usr/bin/env python3
"""Reference model of the signal core - executable form of plan 13 (revision 3), section 6.

Design-time original, written by the architect as an attachment of
`_1.Plans/13.Phase3-Signal-Core_plan.md`. At the contract gate (plan 13, G2) `firmware-core`
lands a byte-identical copy as `contracts/signal_model/reference_model.py`; from then on that
copy is the normative one and this file is history.

What it is for
  * It is the ONLY generator of the two golden fixtures
      contracts/fixtures/builtin_events/builtin_events.json
      contracts/fixtures/profile_records/profile_records.json
    The C++ tests only compare against them; they have no way to rewrite them.
  * Loop C runs the landed copy with --check-fixtures, so a hand-edited fixture fails the gate.
    That run also checks this model's one input, contracts/fixtures/builtin_tables/
    builtin_tables.json: every field it can recompute, and the SHA-256 of the whole file.

What it is not
  * It is not a second compiler for any product. Nothing ships it, nothing imports it. The one
    compiler is `core/sig_compile` (master plan, section 2).
  * It is not a template for the C++ code. It paints a 65,536-entry level array per output line,
    which the firmware core cannot and must not do; the core works on edge lists.
  * It has no in-memory Profile struct. The rules for the bytes a record does not carry (text
    bytes after the terminator, unused pool words, struct padding: plan 13, section 6.4) exist
    only in the C++ and are tested there.

Owner: the architect. A change here is a contract change (skill `architecture-contracts`).
Python 3.8+, standard library only. Run from the repository root (FILE = this file's path):

  python3 -I -S FILE --selfcheck                    every number quoted in plan 13
  python3 -I -S FILE --emit builtin_events          fixture bytes on standard output
  python3 -I -S FILE --emit profile_records         fixture bytes on standard output
  python3 -I -S FILE --check-fixtures               the three fixtures: the built-in tables are
                                                    intact, the two golden files equal this model
"""
import hashlib
import json
import sys
import zlib

CYCLE = 65536
HALF = 32768

# Output line bits of EdgeEvent.state (plan 13, section 6.2).
HALL_CKP, HALL_CMP1, HALL_CMP2 = 0x01, 0x02, 0x04
VR_CKP_P, VR_CKP_N, VR_CMP_P, VR_CMP_N = 0x08, 0x10, 0x20, 0x40
VR_PAIRS = (VR_CKP_P | VR_CKP_N, VR_CMP_P | VR_CMP_N)      # 0x18, 0x60
ALL_LINES = 0x7F

# Status codes (plan 13, section 6.1). VrOverlap is reserved: v1 cannot produce it.
ST = {
    "Ok": 0, "BadArgument": 1, "BadTable": 2, "TooManyEvents": 3, "BadEvents": 4,
    "NoChannel": 10, "BadKey": 11, "BadText": 12, "BadMode": 13, "BadSensor": 14,
    "BadTeeth": 15, "BadDuty": 16, "TooFine": 17, "BadRuns": 18, "BadEdges": 19,
    "PoolOverflow": 20, "NotCanonical": 21,
    "VrToothTooNarrow": 30, "VrOverlap": 31,
    "RecTooShort": 40, "RecBadMagic": 41, "RecBadVersion": 42, "RecBadCrc": 43,
    "RecBadLayout": 44, "RecTooLong": 45,
    "JsonSyntax": 50, "JsonShape": 51, "JsonVersion": 52, "JsonTooLong": 53,
}

MODE_SYM, MODE_MISS, MODE_WIN = 0, 1, 2
RUN_T, RUN_M, RUN_H = 0, 1, 2
MAX_POOL = 512
MAX_STR = 63
MIN_RECORD = 16      # 6 header + 1 key + 5 (windows channel, no edge) + 4 CRC
MAX_RECORD = 1247    # 6 + 3*63 + 3*8 + 2*512 + 4


class SigError(Exception):
    def __init__(self, name):
        Exception.__init__(self, name)
        self.name = name
        self.code = ST[name]


# ---------------------------------------------------------------- angle

def bam(num, den):
    """Binary angle of the fraction num/den of a cycle: round half up, modulo one cycle."""
    return ((2 * num * CYCLE + den) // (2 * den)) & 0xFFFF


# ---------------------------------------------------------------- events

def events_from_levels(state):
    """state: list of 65,536 bundle values. Events = change points (plan 13, section 6.2)."""
    ev = [(a, state[a]) for a in range(CYCLE) if state[a] != state[a - 1]]
    return ev if ev else [(0, state[0])]


def state_at(ev, a):
    cur = ev[-1][1]
    for ang, st in ev:
        if ang <= a:
            cur = st
        else:
            break
    return cur


def check_events(ev):
    if not ev:
        return False
    if len(ev) == 1 and ev[0][0] != 0:
        return False
    for i, (a, s) in enumerate(ev):
        if s & 0x80:
            return False
        if (s & 0x18) == 0x18 or (s & 0x60) == 0x60:
            return False
        if i and not ev[i - 1][0] < a:
            return False
        if len(ev) > 1 and s == ev[i - 1][1]:
            return False
    return True


def events_bytes(ev):
    out = bytearray()
    for a, s in ev:
        out += bytes((a & 0xFF, a >> 8, s, 0))
    return bytes(out)


def table_to_events(tbl):
    n = len(tbl)
    if not 1 <= n <= 32768:
        raise SigError("BadArgument")
    if any(b & ~0x07 for b in tbl):
        raise SigError("BadTable")
    ev = [(bam(i, n), tbl[i]) for i in range(n) if tbl[i] != tbl[i - 1]]
    return ev if ev else [(0, tbl[0])]


def events_to_table(ev, n):
    """Raster: slot j takes the state at the slot centre."""
    return bytes(state_at(ev, bam(2 * j + 1, 2 * n)) for j in range(n))


def expand(ev):
    """Full level array from an event list."""
    out = [0] * CYCLE
    cur = ev[-1][1]
    idx = 0
    for a in range(CYCLE):
        while idx < len(ev) and ev[idx][0] == a:
            cur = ev[idx][1]
            idx += 1
        out[a] = cur
    return out


def shift_levels(ev, line_mask, delta):
    """The bare transform S'(a) = (S(a) & ~mask) | (S(a - delta) & mask), with no check at all."""
    lv = expand(ev)
    out = [(lv[a] & ~line_mask) | (lv[(a - delta) & 0xFFFF] & line_mask) for a in range(CYCLE)]
    return events_from_levels(out)


def mask_splits_vr_pair(line_mask):
    """True if the mask holds exactly one of the two lines of a VR pair."""
    return any((line_mask & pair) not in (0, pair) for pair in VR_PAIRS)


def shift_lines(ev, line_mask, delta):
    """Delay the lines in line_mask by delta binary-angle units; other lines unchanged.

    Order of checks is part of the contract (plan 13, section 6.3). The two lines of a VR pair
    move together or not at all: with one of them delayed, a list that satisfies EV6 can turn
    into one with both pins HIGH. With the mask rule and a valid input the result is always a
    valid list, because both bits of a pair then come from the same input state."""
    if line_mask & ~ALL_LINES or mask_splits_vr_pair(line_mask):
        raise SigError("BadArgument")
    if not check_events(ev):
        raise SigError("BadEvents")
    out = shift_levels(ev, line_mask, delta & 0xFFFF)
    assert check_events(out)
    return out


# ---------------------------------------------------------------- profile model

def channel(mode=MODE_SYM, teeth=0, num=0, den=0, runs=(), edges=(), initial_high=False,
            phase=0, invert=False, sensor=0, polarity=0, ref=0):
    return dict(enabled=True, mode=mode, teeth=teeth, num=num, den=den, runs=list(runs),
                edges=list(edges), initial_high=initial_high, phase=phase, invert=invert,
                sensor=sensor, polarity=polarity, ref=ref)


def profile(key, name="", tags="", ckp=None, cmp1=None, cmp2=None):
    return dict(key=key, name=name, tags=tags, ch=[ckp, cmp1, cmp2])


def check_key_bytes(b):
    if not 1 <= len(b) <= MAX_STR:
        raise SigError("BadKey")
    for c in b:
        if not (48 <= c <= 57 or 65 <= c <= 90 or 97 <= c <= 122 or c == 95):
            raise SigError("BadKey")


def check_text_bytes(b):
    """name / tags: no control byte, no DEL, well-formed UTF-8 (RFC 3629)."""
    if len(b) > MAX_STR or any(c < 0x20 or c == 0x7F for c in b):
        raise SigError("BadText")
    try:
        b.decode("utf-8")
    except UnicodeDecodeError:
        raise SigError("BadText")


def _utf8(s, key):
    try:
        return s.encode("utf-8")
    except UnicodeEncodeError:
        raise SigError("BadKey" if key else "BadText")


def validate(p):
    """Order of checks is part of the contract (plan 13, section 6.4)."""
    check_key_bytes(_utf8(p["key"], True))
    check_text_bytes(_utf8(p["name"], False))
    check_text_bytes(_utf8(p["tags"], False))
    if not any(p["ch"]):
        raise SigError("NoChannel")
    pool = 0
    for i, c in enumerate(p["ch"]):
        if c is None:
            continue
        if c["mode"] not in (MODE_SYM, MODE_MISS, MODE_WIN):
            raise SigError("BadMode")
        if c["sensor"] > 2 or c["polarity"] > 1 or c["ref"] != 0:
            raise SigError("BadSensor")       # tooth reference 1, 2, 3 are reserved in v1
        if c["mode"] in (MODE_SYM, MODE_MISS):
            if c["initial_high"] or c["edges"]:
                raise SigError("NotCanonical")
            if c["teeth"] < 1:
                raise SigError("BadTeeth")
            if not (1 <= c["num"] < c["den"] <= 255):
                raise SigError("BadDuty")
            if c["teeth"] * c["den"] > (16384 if i == 0 else 32768):
                raise SigError("TooFine")
            if c["mode"] == MODE_SYM:
                if c["runs"]:
                    raise SigError("NotCanonical")
            else:
                if not 1 <= len(c["runs"]) <= 255:
                    raise SigError("BadRuns")
                pool += len(c["runs"])
                if pool > MAX_POOL:
                    raise SigError("PoolOverflow")
                tot = 0
                for t, n in c["runs"]:
                    if t > 2 or not 1 <= n <= 16383:
                        raise SigError("BadRuns")
                    tot += n
                if tot != c["teeth"]:
                    raise SigError("BadRuns")
        else:
            if c["teeth"] or c["num"] or c["den"] or c["runs"]:
                raise SigError("NotCanonical")
            e = c["edges"]
            if len(e) % 2:
                raise SigError("BadEdges")
            pool += len(e)
            if pool > MAX_POOL:
                raise SigError("PoolOverflow")
            if any(not 0 <= x <= 0xFFFF for x in e) or any(e[k] >= e[k + 1] for k in range(len(e) - 1)):
                raise SigError("BadEdges")


def cycle_deg(p):
    return 720 if (p["ch"][1] or p["ch"][2]) else 360


def tooth_kinds(c):
    """Run type of every tooth position of a symmetric or missing channel."""
    if c["mode"] == MODE_SYM:
        return [RUN_T] * c["teeth"]
    kinds = []
    for t, cnt in c["runs"]:
        kinds += [t] * cnt
    return kinds


def domain_level(c):
    """Tooth level of one channel over its OWN domain (65,536 units), after phase."""
    lv = [0] * CYCLE
    if c["mode"] in (MODE_SYM, MODE_MISS):
        d, n, kinds = c["den"], c["num"], tooth_kinds(c)
        m = c["teeth"] * d
        for s in range(m):
            kind = kinds[s // d]
            if kind == RUN_H or (kind == RUN_T and (s % d) < n):
                a1 = bam(s + 1, m) if s + 1 < m else CYCLE
                for a in range(bam(s, m), a1):
                    lv[a] = 1
    else:
        toggles = [0] * CYCLE
        for e in c["edges"]:
            toggles[e] ^= 1
        cur = 1 if c["initial_high"] else 0
        for a in range(CYCLE):
            cur ^= toggles[a]
            lv[a] = cur
    phi = c["phase"]
    if phi:
        lv = [lv[(a - phi) & 0xFFFF] for a in range(CYCLE)]
    return lv


def base_level(p, idx):
    """Tooth level over the cycle (plan 13, section 6.5).

    A channel whose domain is the cycle: its domain level. A crank in a 720-degree cycle: the
    exact domain angle x, phase included, is halved and rounded half up ONCE, and the result
    repeats 32,768 units later."""
    c = p["ch"][idx]
    if not (idx == 0 and cycle_deg(p) == 720):
        return domain_level(c)
    if c["mode"] == MODE_WIN:
        # x is an integer: toggle at ((x + 1) >> 1) mod 32768, i.e. the domain level at 2*theta
        dom = domain_level(c)
        return [dom[(2 * a) & 0xFFFF] for a in range(CYCLE)]
    d, n, kinds, phi = c["den"], c["num"], tooth_kinds(c), c["phase"]
    teeth = c["teeth"]
    m = teeth * d

    def boundary(s):                       # round_half_up((s * 65536 / m + phi) / 2)
        return ((s * CYCLE + phi * m + m) // (2 * m)) & 0xFFFF

    lv = [0] * CYCLE
    for s in range(2 * m):
        kind = kinds[(s // d) % teeth]
        if kind == RUN_H or (kind == RUN_T and (s % d) < n):
            a, end = boundary(s), boundary(s + 1)
            while a != end:
                lv[a] = 1
                a = (a + 1) & 0xFFFF
    return lv


def vr_lines(lv, polarity):
    """Three-level VR drive from a tooth-level array (zero crossing at the tooth centre)."""
    pos = [0] * CYCLE
    neg = [0] * CYCLE
    rises = [a for a in range(CYCLE) if lv[a] and not lv[a - 1]]
    for r in rises:
        w = 0
        while lv[(r + w) & 0xFFFF]:
            w += 1
        hw = w // 2
        if hw == 0:
            raise SigError("VrToothTooNarrow")
        for k in range(hw):
            a_first = (r + k) & 0xFFFF            # before the zero crossing
            a_second = (r + hw + k) & 0xFFFF      # after the zero crossing
            (pos if polarity == 0 else neg)[a_first] = 1
            (neg if polarity == 0 else pos)[a_second] = 1
    return pos, neg


def add_vr_lines(ev, src_line, src_inverted, pair, polarity):
    """Event-list transform: drive one VR pin pair from the teeth of one Hall line.
    pair: 0 = CKP pair (bits 3,4), 1 = CMP pair (bits 5,6)."""
    pbit, nbit = ((VR_CKP_P, VR_CKP_N), (VR_CMP_P, VR_CMP_N))[pair]
    if src_line not in (HALL_CKP, HALL_CMP1, HALL_CMP2):
        raise SigError("BadArgument")
    if not check_events(ev) or any(s & (pbit | nbit) for _, s in ev):
        raise SigError("BadEvents")
    full = expand(ev)
    inv = 1 if src_inverted else 0
    tooth = [(1 if (x & src_line) else 0) ^ inv for x in full]
    pos, neg = vr_lines(tooth, polarity)
    out = [full[a] | (pbit if pos[a] else 0) | (nbit if neg[a] else 0) for a in range(CYCLE)]
    return events_from_levels(out)


def compile_profile(p, vr_ckp=False, vr_cam=0):
    """Returns (cycle_deg, events). VR = Hall-only compile followed by add_vr_lines."""
    validate(p)
    if vr_cam not in (0, 1, 2):
        raise SigError("BadArgument")
    state = [0] * CYCLE
    hall = (HALL_CKP, HALL_CMP1, HALL_CMP2)
    for i in range(3):
        c = p["ch"][i]
        if c is None:
            continue
        lv = base_level(p, i)
        inv = 1 if c["invert"] else 0
        for a in range(CYCLE):
            if lv[a] ^ inv:
                state[a] |= hall[i]
    ev = events_from_levels(state)
    c = p["ch"][0]
    if vr_ckp and c is not None:
        ev = add_vr_lines(ev, HALL_CKP, c["invert"], 0, c["polarity"])
    if vr_cam and p["ch"][vr_cam] is not None:
        c = p["ch"][vr_cam]
        ev = add_vr_lines(ev, hall[vr_cam], c["invert"], 1, c["polarity"])
    return cycle_deg(p), ev


def work_bound(p, vr_ckp=False, vr_cam=0):
    """Working capacity that always suffices for compile_profile (plan 13, section 6.6)."""
    total = 0
    for i in range(3):
        c = p["ch"][i]
        if c is None:
            continue
        revs = 2 if (i == 0 and cycle_deg(p) == 720) else 1
        if c["mode"] == MODE_SYM:
            n = 2 * c["teeth"]
        elif c["mode"] == MODE_MISS:
            n = 2 * sum(cnt if t == RUN_T else (1 if t == RUN_H else 0) for t, cnt in c["runs"])
        else:
            n = len(c["edges"])
        n *= revs
        if (i == 0 and vr_ckp) or (i and vr_cam == i):
            n *= 3
        total += n
    return max(total, 1)


# ---------------------------------------------------------------- record codec

def encode(p):
    validate(p)
    key, name, tags = (p[k].encode("utf-8") for k in ("key", "name", "tags"))
    flags = 0
    for i, c in enumerate(p["ch"]):
        if c:
            flags |= 1 << i
            if c["invert"]:
                flags |= 8 << i
    out = bytearray((0x50, 0x01, flags, len(key), len(name), len(tags)))
    out += key + name + tags
    for c in p["ch"]:
        if not c:
            continue
        cfg = c["mode"] | (c["sensor"] << 2) | (c["polarity"] << 4) | (c["ref"] << 5)
        if c["initial_high"]:
            cfg |= 0x80
        out += bytes((cfg, c["phase"] & 0xFF, c["phase"] >> 8))
        if c["mode"] in (MODE_SYM, MODE_MISS):
            out += bytes((c["teeth"] & 0xFF, c["teeth"] >> 8, c["num"], c["den"]))
            if c["mode"] == MODE_MISS:
                out.append(len(c["runs"]))
                for t, n in c["runs"]:
                    w = (t << 14) | n
                    out += bytes((w & 0xFF, w >> 8))
        else:
            out += bytes((len(c["edges"]) & 0xFF, len(c["edges"]) >> 8))
            for e in c["edges"]:
                out += bytes((e & 0xFF, e >> 8))
    return recrc(out)


def decode(b):
    """Order of checks is part of the contract (plan 13, section 6.8)."""
    if len(b) < 2:
        raise SigError("RecTooShort")
    if b[0] != 0x50:
        raise SigError("RecBadMagic")
    if b[1] != 0x01:
        raise SigError("RecBadVersion")
    if len(b) < MIN_RECORD:
        raise SigError("RecTooShort")
    if len(b) > MAX_RECORD:
        raise SigError("RecTooLong")
    if zlib.crc32(b[:-4]) != int.from_bytes(b[-4:], "little"):
        raise SigError("RecBadCrc")
    body = b[:-4]
    pos = [6]

    def take(n):
        if pos[0] + n > len(body):
            raise SigError("RecBadLayout")
        r = body[pos[0]:pos[0] + n]
        pos[0] += n
        return r

    flags, kl, nl, tl = b[2], b[3], b[4], b[5]
    if flags & 0xC0:
        raise SigError("RecBadLayout")
    for i in range(3):
        if (flags >> (3 + i)) & 1 and not (flags >> i) & 1:
            raise SigError("RecBadLayout")
    if not 1 <= kl <= MAX_STR or nl > MAX_STR or tl > MAX_STR:
        raise SigError("RecBadLayout")
    key = take(kl)
    check_key_bytes(key)
    name = take(nl)
    check_text_bytes(name)
    tags = take(tl)
    check_text_bytes(tags)
    chs = [None, None, None]
    pool = 0
    for i in range(3):
        if not (flags >> i) & 1:
            continue
        cfg, plo, phi = take(3)
        mode = cfg & 3
        if mode == 3:
            raise SigError("BadMode")
        c = channel(mode=mode, sensor=(cfg >> 2) & 3, polarity=(cfg >> 4) & 1, ref=(cfg >> 5) & 3,
                    initial_high=bool(cfg & 0x80), phase=plo | (phi << 8),
                    invert=bool((flags >> (3 + i)) & 1))
        if mode in (MODE_SYM, MODE_MISS):
            t = take(4)
            c["teeth"], c["num"], c["den"] = t[0] | (t[1] << 8), t[2], t[3]
            words = take(1)[0] if mode == MODE_MISS else 0
        else:
            n = take(2)
            words = n[0] | (n[1] << 8)
        pool += words
        if pool > MAX_POOL:
            raise SigError("PoolOverflow")
        for _ in range(words):
            w = take(2)
            w = w[0] | (w[1] << 8)
            if mode == MODE_MISS:
                c["runs"].append((w >> 14, w & 0x3FFF))
            else:
                c["edges"].append(w)
        chs[i] = c
    if pos[0] != len(body):
        raise SigError("RecBadLayout")
    p = dict(key=key.decode("ascii"), name=name.decode("utf-8"), tags=tags.decode("utf-8"), ch=chs)
    validate(p)
    return p


def recrc(body):
    return bytes(body) + zlib.crc32(bytes(body)).to_bytes(4, "little")


# ---------------------------------------------------------------- fixtures

TABLES = "contracts/fixtures/builtin_tables/builtin_tables.json"
# The input of this model. A new or changed built-in table is a contract change: this constant,
# builtin_events.json and plan 13 section 6.10 change together.
TABLES_SHA256 = "d881886aec39c63cffa85caf4dc51dca39856eaf6b479d582a9abfb8c90c36bc"
EVENTS_FIXTURE = "contracts/fixtures/builtin_events/builtin_events.json"
RECORDS_FIXTURE = "contracts/fixtures/profile_records/profile_records.json"


def load_tables():
    with open(TABLES, "rb") as fh:
        return json.loads(fh.read().decode("ascii"))["patterns"]


def check_tables():
    """Defects of builtin_tables.json, one text each; an empty list means the file is intact.

    The file is written by cycle 12 and compared with lib/patterns by test_builtin_tables_golden.
    This model only reads it. Every field that the table bytes determine is recomputed here, and
    the whole file is compared with a pinned hash: a change of any byte, also in a field the
    derivation never looks at (rpm_scaler_f32, a crc32 field), is reported by --check-fixtures."""
    try:
        with open(TABLES, "rb") as fh:
            raw = fh.read()
    except OSError as e:
        return ["cannot read %s: %s" % (TABLES, e)]
    bad = []
    try:
        doc = json.loads(raw.decode("ascii"))
        pats = doc["patterns"]
        if doc["format"] != "siggen.builtin_tables" or doc["version"] != 1:
            bad.append("format / version is not siggen.builtin_tables 1")
        if doc["count"] != len(pats):
            bad.append("count %d, but %d patterns" % (doc["count"], len(pats)))
        if doc["total_slots"] != sum(x["slot_count"] for x in pats):
            bad.append("total_slots %d, but the slot counts add up to %d"
                       % (doc["total_slots"], sum(x["slot_count"] for x in pats)))
        if len(set(x["name_key"] for x in pats)) != len(pats):
            bad.append("name_key values are not unique")
        for i, x in enumerate(pats):
            who = "pattern %d (%s)" % (i, x["name_key"])
            tbl = bytes.fromhex(x["table_hex"])
            if x["legacy_index"] != i:
                bad.append("%s: legacy_index %d" % (who, x["legacy_index"]))
            if not 1 <= len(tbl) <= 32768 or x["slot_count"] != len(tbl):
                bad.append("%s: slot_count %d, table has %d bytes" % (who, x["slot_count"], len(tbl)))
            if x["degrees"] not in (360, 720):
                bad.append("%s: degrees %d" % (who, x["degrees"]))
            lines = 0
            for b in tbl:
                lines |= b
            if lines & ~0x07 or x["channel_mask"] != lines:
                bad.append("%s: channel_mask %d, table bytes use lines 0x%02x" % (who, x["channel_mask"], lines))
            if x["crc32"] != "%08x" % zlib.crc32(tbl):
                bad.append("%s: crc32 field %s, table bytes give %08x" % (who, x["crc32"], zlib.crc32(tbl)))
    except (ValueError, KeyError, TypeError) as e:
        bad.append("not a siggen.builtin_tables document: %s: %s" % (type(e).__name__, e))
    have = hashlib.sha256(raw).hexdigest()
    if have != TABLES_SHA256:
        bad.append("sha256 %s, pinned %s (%d bytes)" % (have, TABLES_SHA256, len(raw)))
    return ["%s: %s" % (TABLES, t) for t in bad]


def render_builtin_events():
    pats = load_tables()
    lines = []
    total = 0
    for p in pats:
        tbl = bytes.fromhex(p["table_hex"])
        ev = table_to_events(tbl)
        assert check_events(ev)
        assert events_to_table(ev, len(tbl)) == tbl
        assert bytes(state_at(ev, bam(j, len(tbl))) for j in range(len(tbl))) == tbl
        eb = events_bytes(ev)
        total += len(ev)
        lines.append('    {"legacy_index": %d, "name_key": "%s", "slot_count": %d, "cycle_deg": %d, '
                     '"event_count": %d, "crc32": "%08x", "events_hex": "%s"}'
                     % (p["legacy_index"], p["name_key"], len(tbl), p["degrees"], len(ev),
                        zlib.crc32(eb), eb.hex()))
    head = ['{', '  "format": "siggen.builtin_events",', '  "version": 1,',
            '  "source": "contracts/fixtures/builtin_tables/builtin_tables.json",',
            '  "event_layout": "4 bytes per event: angle u16 little-endian, state u8, reserved u8 = 0",',
            '  "state_bits": {"hall_ckp": 0, "hall_cmp1": 1, "hall_cmp2": 2},',
            '  "crc32_algorithm": "CRC-32/ISO-HDLC over the event bytes (zlib.crc32)",',
            '  "count": %d,' % len(pats), '  "total_events": %d,' % total, '  "patterns": [']
    return ("\n".join(head) + "\n" + ",\n".join(lines) + "\n  ]\n}\n").encode("ascii")


def ngc_runs():
    return [(RUN_T, 16), (RUN_M, 2), (RUN_T, 16), (RUN_H, 2)]


def golden_profiles():
    """Name, profile. Order is the fixture order."""
    g = []
    g.append(("min_record_16", profile("a", ckp=channel(MODE_WIN, edges=[]))))
    g.append(("min_record_17", profile("ab", ckp=channel(MODE_WIN, edges=[], initial_high=True))))
    g.append(("min_symmetric", profile("a", ckp=channel(MODE_SYM, teeth=1, num=1, den=2))))
    g.append(("sixty_minus_two", profile("sixty_minus_two", "60-2",
              ckp=channel(MODE_MISS, teeth=60, num=1, den=2, runs=[(RUN_T, 58), (RUN_M, 2)]))))
    g.append(("sixty_minus_two_halfmoon", profile("p_60_2_halfmoon", "60-2 + half-moon cam", "demo",
              ckp=channel(MODE_MISS, teeth=60, num=1, den=2, runs=[(RUN_T, 58), (RUN_M, 2)]),
              cmp1=channel(MODE_WIN, edges=[0, 32768]))))
    g.append(("odd_seven", profile("odd_seven", "7 teeth",
              ckp=channel(MODE_SYM, teeth=7, num=1, den=2))))
    g.append(("ngc_held_high", profile("ngc_36_2_2", "Chrysler NGC 36+2-2",
              ckp=channel(MODE_MISS, teeth=36, num=1, den=2, runs=ngc_runs(), sensor=1),
              cmp1=channel(MODE_WIN, edges=[1000, 9000, 30000, 60000], initial_high=True,
                           phase=8192, sensor=1, polarity=1))))
    g.append(("wrap_window_inverted", profile("wrap_cam", "wrap-around cam",
              ckp=channel(MODE_SYM, teeth=4, num=1, den=2),
              cmp1=channel(MODE_WIN, edges=[4096, 61440], initial_high=True, invert=True))))
    g.append(("three_channels", profile("three_ch", "3 channels", "tag1,tag2",
              ckp=channel(MODE_MISS, teeth=36, num=1, den=3, runs=[(RUN_T, 35), (RUN_M, 1)], phase=4660),
              cmp1=channel(MODE_SYM, teeth=7, num=2, den=5, phase=65535, sensor=2),
              cmp2=channel(MODE_WIN, edges=[1, 2, 40000, 65535]))))
    g.append(("constant_high_cam", profile("const_cam", "",
              ckp=channel(MODE_SYM, teeth=2, num=1, den=2),
              cmp2=channel(MODE_WIN, edges=[], initial_high=True))))
    g.append(("crank_windows", profile("crank_win", "crank windows",
              ckp=channel(MODE_WIN, edges=[0, 8192, 16385, 49153], phase=3),
              cmp1=channel(MODE_SYM, teeth=1, num=1, den=2))))
    g.append(("utf8_name", profile("utf8_name", "Zündung 60-2 ✓", "café",
              ckp=channel(MODE_SYM, teeth=60, num=1, den=2))))
    g.append(("vr_wrap_tooth", profile("vr_wrap_tooth", "tooth across the cycle wrap",
              ckp=channel(MODE_WIN, edges=[5000, 60000], initial_high=True, sensor=1))))
    return g


def vr_options(name):
    """(vr_ckp, vr_cam) used for the VR columns of the compile table."""
    return {"ngc_held_high": (True, 1), "three_channels": (True, 2),
            "sixty_minus_two_halfmoon": (True, 1), "constant_high_cam": (True, 2),
            "crank_windows": (True, 1), "wrap_window_inverted": (True, 1)}.get(name, (True, 0))


def compile_expectations():
    """Rows of the compile table in plan 13, section 6.9."""
    rows = []
    for name, p in golden_profiles():
        deg, ev = compile_profile(p)
        assert check_events(ev) and len(ev) <= work_bound(p)
        vck, vcam = vr_options(name)
        try:
            _, evv = compile_profile(p, vr_ckp=vck, vr_cam=vcam)
            assert check_events(evv) and len(evv) <= work_bound(p, vck, vcam)
            vr = ("Ok", len(evv), "%08x" % zlib.crc32(events_bytes(evv)))
        except SigError as e:
            vr = ("%s (%d)" % (e.name, e.code), 0, "-")
        rows.append((name, deg, len(ev), "%08x" % zlib.crc32(events_bytes(ev)), work_bound(p),
                     int(vck), vcam) + vr + (work_bound(p, vck, vcam),))
    return rows


def negative_records():
    """Name, bytes, expected status name. Every CRC is valid unless the name says otherwise."""
    gold = dict(golden_profiles())
    out = []

    def mut(name, base, status, fn, fix_crc=True):
        good = encode(gold[base])
        b = bytearray(good[:-4])
        r = fn(b)
        b = r if r is not None else b
        out.append((name, recrc(b) if fix_crc else bytes(b) + good[-4:], status))

    def setb(i, v):
        return lambda b: b.__setitem__(i, v)

    def orb(i, v):
        return lambda b: b.__setitem__(i, b[i] | v)

    hm = "sixty_minus_two_halfmoon"
    good = encode(gold[hm])
    body = good[:-4]
    kl, nl, tl = body[3], body[4], body[5]
    name0 = 6 + kl                             # first name byte
    tags0 = name0 + nl                         # first tags byte
    ck = tags0 + tl                            # CKP channel block
    cam = ck + 3 + 4 + 1 + 4                   # CMP1 channel block (after two runs)

    # length, magic, version, CRC
    out.append(("truncated_1", good[:1], "RecTooShort"))
    out.append(("truncated_15", good[:15], "RecTooShort"))
    out.append(("truncated_17_crc_wrong", good[:17], "RecBadCrc"))
    out.append(("future_version_2_bytes", bytes((0x50, 0x02)), "RecBadVersion"))
    out.append(("bad_magic_2_bytes", bytes((0x51, 0x01)), "RecBadMagic"))
    mut("too_long_1248", hm, "RecTooLong", lambda b: b + bytes(1244 - len(b)))
    out.append(("crc_flipped", good[:-1] + bytes((good[-1] ^ 1,)), "RecBadCrc"))
    mut("payload_flipped_crc_stale", hm, "RecBadCrc", lambda b: b.__setitem__(10, b[10] ^ 0x20), fix_crc=False)
    mut("bad_magic", hm, "RecBadMagic", setb(0, 0x51))
    mut("bad_version", hm, "RecBadVersion", setb(1, 0x02))
    # header and layout lies
    mut("reserved_flag", hm, "RecBadLayout", orb(2, 0x40))
    mut("invert_without_channel", hm, "RecBadLayout", orb(2, 0x20))
    mut("flags_extra_channel", "min_symmetric", "RecBadLayout", setb(2, 0x03))
    mut("flags_missing_channel", hm, "RecBadLayout", setb(2, 0x01))
    mut("key_len_zero", hm, "RecBadLayout", setb(3, 0))
    mut("key_len_64", hm, "RecBadLayout", setb(3, 64))
    mut("name_len_64", hm, "RecBadLayout", setb(4, 64))
    mut("tags_len_64", hm, "RecBadLayout", setb(5, 64))
    mut("key_past_body", "min_record_16", "RecBadLayout", setb(3, 63))
    mut("tags_len_lie", hm, "RecBadLayout", setb(5, 63))
    mut("name_len_lie", hm, "BadText", setb(4, nl + 1))
    mut("run_count_lie", "sixty_minus_two", "RecBadLayout", lambda b: b.__setitem__(len(b) - 5, 3))
    mut("trailing_byte", hm, "RecBadLayout", lambda b: b + b"\x00")
    mut("missing_last_edge", hm, "RecBadLayout", lambda b: b[:-2])
    mut("sym_fields_past_body", "min_symmetric", "RecBadLayout", lambda b: b[:-2])
    mut("edge_count_past_body", "min_record_17", "RecBadLayout", lambda b: b[:-1])
    mut("run_count_past_body", "sixty_minus_two", "RecBadLayout", lambda b: b[:-5])
    # Revision 3: a field that runs past the body but NOT past the record. A decoder that lacks
    # one "past the body" check then reads CRC bytes as content. Nothing is read outside the
    # record, so no sanitizer is needed to see it: the status is no longer RecBadLayout. Where
    # the wrong status depends on a CRC byte, the phase of the first channel is the free value:
    # the lowest phase whose CRC has the stated property is taken.
    mut("name_past_body", "min_record_16", "RecBadLayout", setb(4, 7))

    def raw(name, make, crc_ok):
        for phase in range(CYCLE):
            rec = recrc(make(bytes((phase & 0xFF, phase >> 8))))
            if crc_ok(rec[-4:]):
                out.append((name, rec, "RecBadLayout"))
                return
        raise AssertionError("no phase gives %s its CRC property" % name)

    two = bytes((0x50, 0x01, 0x03, 0x01, 0x00, 0x00, 0x61))         # CKP and CMP1 present, key "a"
    # CMP1 has no byte at all: its cfg would be CRC byte 0, whose mode bits say 3 (BadMode)
    raw("second_channel_absent", lambda ph: two + b"\x00" + ph + b"\x01\x00\x01\x02",
        lambda crc: crc[0] & 3 == 3)
    # CKP symmetric ends after `teeth`: duty would be CRC bytes 0-1 and CMP1's cfg CRC byte 2
    raw("sym_cut_second_channel_absent", lambda ph: two + b"\x00" + ph + b"\x01\x00",
        lambda crc: crc[2] & 3 == 3)
    # CKP windows, 2 edges claimed, 1 present: edge 2 would be CRC bytes 0-1, CMP1's cfg byte 2
    raw("edges_cut_second_channel_absent", lambda ph: two + b"\x02" + ph + b"\x02\x00\x10\x00",
        lambda crc: crc[2] & 3 == 3)
    # CKP fills the pool (512 edges); CMP1 missing-tooth without its run count: the count would
    # be CRC byte 0, and any count above 0 is then a PoolOverflow
    full = b"\x02\x00\x00\x00\x02" + b"".join(bytes((k & 0xFF, k >> 8)) for k in range(512))
    raw("run_count_absent_pool_full", lambda ph: two + full + b"\x01" + ph + b"\x01\x00\x01\x02",
        lambda crc: crc[0] >= 1)
    # texts
    mut("key_bad_char", hm, "BadKey", setb(6, 0x2D))
    mut("key_nul", hm, "BadKey", setb(7, 0x00))
    mut("name_nul", hm, "BadText", setb(name0 + 2, 0x00))
    mut("name_control_byte", hm, "BadText", setb(name0 + 2, 0x1F))
    mut("name_del", hm, "BadText", setb(name0 + 2, 0x7F))
    mut("name_utf8_bad_continuation", hm, "BadText", lambda b: b.__setitem__(slice(name0, name0 + 2), b"\xc3\x28"))
    mut("name_utf8_overlong", hm, "BadText", lambda b: b.__setitem__(slice(name0, name0 + 2), b"\xc0\xaf"))
    mut("name_utf8_surrogate", hm, "BadText", lambda b: b.__setitem__(slice(name0, name0 + 3), b"\xed\xa0\x80"))
    mut("name_utf8_above_10ffff", hm, "BadText", lambda b: b.__setitem__(slice(name0, name0 + 4), b"\xf4\x90\x80\x80"))
    mut("tags_utf8_truncated", hm, "BadText", setb(tags0 + tl - 1, 0xC3))
    # channel content
    mut("mode_three", hm, "BadMode", orb(ck, 3))
    mut("sensor_three", hm, "BadSensor", orb(ck, 0x0C))
    mut("tooth_ref_reserved", hm, "BadSensor", orb(ck, 0x20))
    mut("initial_high_on_missing", hm, "NotCanonical", orb(ck, 0x80))
    mut("teeth_zero", "min_symmetric", "BadTeeth", lambda b: b.__setitem__(slice(len(b) - 4, len(b) - 2), b"\x00\x00"))
    mut("too_fine", "min_symmetric", "TooFine", lambda b: b.__setitem__(slice(len(b) - 4, len(b) - 2), b"\x01\x20"))
    mut("duty_num_ge_den", hm, "BadDuty", setb(ck + 5, 2))
    mut("run_sum_mismatch", hm, "BadRuns", setb(ck + 8, 57))
    mut("run_type_three", hm, "BadRuns", orb(ck + 9, 0xC0))
    mut("edges_not_increasing", hm, "BadEdges", lambda b: b.__setitem__(slice(cam + 5, cam + 7), b"\x01\x80"))
    mut("edge_count_odd", "min_record_16", "BadEdges", lambda b: b.__setitem__(slice(len(b) - 2, len(b)), b"\x01\x00") or b + b"\x05\x00")
    # pool: every record below has a valid CRC and a length within the limits
    def many_edges(n):
        return lambda b: b.__setitem__(slice(len(b) - 2, len(b)), bytes((n & 0xFF, n >> 8))) or \
            b + b"".join(bytes((k & 0xFF, k >> 8)) for k in range(n))
    mut("pool_overflow_614_edges", "min_record_16", "PoolOverflow", many_edges(614))
    mut("pool_overflow_615_edges", "min_record_16", "PoolOverflow", many_edges(615))
    mut("pool_overflow_count_only", "min_record_16", "PoolOverflow",
        lambda b: b.__setitem__(slice(len(b) - 2, len(b)), b"\x58\x02"))
    def two_channels(b):
        b[2] = 0x03
        b[len(b) - 2:len(b)] = bytes((400 & 0xFF, 400 >> 8))
        b += b"".join(bytes((k & 0xFF, k >> 8)) for k in range(400))
        b += bytes((0x02, 0, 0, 200, 0)) + b"".join(bytes((k & 0xFF, k >> 8)) for k in range(200))
    mut("pool_overflow_second_channel", "min_record_16", "PoolOverflow", two_channels)
    # The same property for a record that was already in revision 2: with the "edge count past
    # the body" check missing, the count's high byte is CRC byte 0 and must exceed the pool.
    by_name = dict((n, b) for n, b, _ in out)
    assert by_name["edge_count_past_body"][-4] >= 3
    assert len(by_name) == len(out)
    return out


def render_profile_records():
    rec_lines = []
    for name, p in golden_profiles():
        rec = encode(p)
        assert encode(decode(rec)) == rec
        rec_lines.append('    {"name": "%s", "length": %d, "record_hex": "%s"}' % (name, len(rec), rec.hex()))
    neg_lines = []
    for name, b, status in negative_records():
        neg_lines.append('    {"name": "%s", "status": %d, "record_hex": "%s"}' % (name, ST[status], b.hex()))
    head = ['{', '  "format": "siggen.profile_records",', '  "version": 1,',
            '  "record_layout": "contracts/profile_record/README.md",',
            '  "crc32_algorithm": "CRC-32/ISO-HDLC (zlib.crc32), stored little-endian",',
            '  "count": %d,' % len(rec_lines), '  "negative_count": %d,' % len(neg_lines),
            '  "records": [']
    return ("\n".join(head) + "\n" + ",\n".join(rec_lines) + "\n  ],\n  \"negative_records\": [\n"
            + ",\n".join(neg_lines) + "\n  ]\n}\n").encode("ascii")


def small_vectors():
    v = []
    sym = lambda **k: channel(MODE_SYM, **k)
    win = lambda e, **k: channel(MODE_WIN, edges=e, **k)
    half = win([0, 32768])
    v.append(("one_tooth", profile("k", ckp=sym(teeth=1, num=1, den=2)), False, 0))
    v.append(("odd_three_teeth_1_3", profile("k", ckp=sym(teeth=3, num=1, den=3)), False, 0))
    v.append(("held_high_wrap", profile("k", ckp=channel(MODE_MISS, teeth=4, num=1, den=2,
              runs=[(RUN_T, 1), (RUN_M, 1), (RUN_T, 1), (RUN_H, 1)])), False, 0))
    v.append(("window_wrap", profile("k", ckp=win([4096, 61440], initial_high=True)), False, 0))
    v.append(("phase_later", profile("k", ckp=sym(teeth=1, num=1, den=4, phase=8192)), False, 0))
    v.append(("phase_wraps", profile("k", ckp=sym(teeth=1, num=1, den=4, phase=57344)), False, 0))
    v.append(("crank_duplicated", profile("k", ckp=sym(teeth=1, num=1, den=2), cmp1=half), False, 0))
    v.append(("cam_phase_wrap", profile("k", ckp=sym(teeth=1, num=1, den=2),
              cmp1=win([0, 32768], phase=49152)), False, 0))
    v.append(("crank_phase_in_720", profile("k", ckp=sym(teeth=1, num=1, den=4, phase=8192), cmp1=half), False, 0))
    v.append(("crank_odd_phase_in_720", profile("k", ckp=sym(teeth=1, num=1, den=4, phase=1), cmp1=half), False, 0))
    v.append(("crank_window_1000_1001", profile("k", ckp=win([1000, 1001]), cmp1=half), False, 0))
    v.append(("crank_window_1001_1002", profile("k", ckp=win([1001, 1002]), cmp1=half), False, 0))
    v.append(("crank_window_last_unit", profile("k", ckp=win([65534, 65535]), cmp1=half), False, 0))
    v.append(("invert_ckp", profile("k", ckp=sym(teeth=1, num=1, den=2, invert=True)), False, 0))
    v.append(("cam_only_constant", profile("k", cmp2=win([], initial_high=True)), False, 0))
    v.append(("vr_centre", profile("k", ckp=sym(teeth=1, num=1, den=2)), True, 0))
    v.append(("vr_centre_inverted", profile("k", ckp=sym(teeth=1, num=1, den=2, polarity=1)), True, 0))
    v.append(("vr_hall_inverted", profile("k", ckp=sym(teeth=1, num=1, den=2, invert=True)), True, 0))
    v.append(("vr_cam2_pair", profile("k", ckp=sym(teeth=1, num=1, den=2),
              cmp2=win([8192, 16384])), False, 2))
    v.append(("vr_wrap_in_second_half", profile("k", ckp=win([5000, 60000], initial_high=True)), True, 0))
    v.append(("vr_wrap_in_first_half", profile("k", ckp=win([3000, 64000], initial_high=True)), True, 0))
    v.append(("vr_wrap_at_crossing", profile("k", ckp=win([4000, 61536], initial_high=True)), True, 0))
    v.append(("vr_teeth_one_unit_apart", profile("k", ckp=win([0, 1000, 1001, 2000])), True, 0))
    v.append(("vr_odd_width", profile("k", ckp=win([100, 105])), True, 0))
    v.append(("vr_too_narrow", profile("k", ckp=win([100, 101])), True, 0))
    return v


def raster_vectors():
    """Profiles whose edges lie strictly between slot boundaries: centre and start sampling differ."""
    win = lambda e: profile("k", ckp=channel(MODE_WIN, edges=e))
    return [("win_10000_40000", win([10000, 40000]), 4),
            ("win_3000_30000", win([3000, 30000]), 8),
            ("win_9000_17000", win([9000, 17000]), 4),
            ("odd_seven", dict(golden_profiles())["odd_seven"], 5)]


def shift_vectors():
    """Rows of the shift table in plan 13, section 6.9: name, events, line mask, delta."""
    pair = [(0, 0x08), (100, 0x10), (200, 0x00)]                   # a bare VR CKP pulse
    vr = [(0, 0x09), (16384, 0x11), (32768, 0x00)]                 # small vector "VR centre"
    cam = [(0, 0x01), (8192, 0x25), (12288, 0x45), (16384, 0x00), (32768, 0x01), (49152, 0x00)]
    wrap = [(5000, 0x00), (60000, 0x09), (65268, 0x11)]            # small vector, tooth across the wrap
    both = [(0, 0x18), (100, 0x00)]                                # violates EV6
    return [
        ("pair_whole", pair, 0x18, 150),
        ("pair_whole_across_wrap", pair, 0x18, 65436),
        ("pair_pos_only", pair, 0x08, 150),
        ("pair_neg_only", pair, 0x10, 150),
        ("pair_pos_only_delta_0", pair, 0x08, 0),
        ("mask_bit_7", pair, 0x98, 150),
        ("hall_only", vr, 0x01, 100),
        ("ckp_pair_only", vr, 0x18, 8192),
        ("ckp_hall_and_pair", vr, 0x19, 8192),
        ("ckp_hall_and_pos_only", vr, 0x09, 8192),
        ("cmp_pair_and_cmp2", cam, 0x64, 60000),
        ("cmp_pair_only", cam, 0x60, 4096),
        ("cmp_pos_only", cam, 0x20, 1),
        ("cmp2_and_neg_only", cam, 0x44, 1),
        ("wrap_tooth_all_lines", wrap, 0x7F, 1000),
        ("input_both_pins_high", both, 0x7F, 1),
        ("input_both_pins_high_mask_0", both, 0x00, 1),
        ("input_not_increasing", [(100, 0x01), (50, 0x00)], 0x01, 1),
        ("split_mask_and_bad_input", both, 0x08, 1),
    ]


def shift_result(ev, mask, delta):
    try:
        return "Ok", shift_lines(ev, mask, delta)
    except SigError as e:
        return e.name, None


def crank_lane_720(tbl):
    return [x & 1 for x in tbl]


def selfcheck():
    # 1. angle vectors
    vec = [(0, 120, 0), (1, 120, 546), (60, 120, 32768), (119, 120, 64990), (120, 120, 0),
           (1, 3, 21845), (2, 3, 43691), (1, 7, 9362), (3, 14, 14043), (5, 14, 23406),
           (13, 14, 60855), (1, 9, 7282), (1, 240, 273), (7, 240, 1911), (1, 1080, 61),
           (539, 1080, 32707), (1, 2, 32768), (1, 65536, 1), (1, 131072, 1)]
    for n, d, want in vec:
        assert bam(n, d) == want, (n, d, bam(n, d), want)
    # 2. built-in events
    be = render_builtin_events()
    print("builtin_events bytes=%d lines=%d sha256=%s" % (len(be), be.count(b"\n"), hashlib.sha256(be).hexdigest()))
    doc = json.loads(be.decode("ascii"))
    print("builtin_events count=%d total_events=%d" % (doc["count"], doc["total_events"]))
    # 3. records
    pr = render_profile_records()
    print("profile_records bytes=%d lines=%d sha256=%s" % (len(pr), pr.count(b"\n"), hashlib.sha256(pr).hexdigest()))
    for name, p in golden_profiles():
        rec = encode(p)
        print("  rec %s len=%d %s" % (name, len(rec), rec.hex() if len(rec) <= 48 else rec.hex()[:40] + "..."))
    negs = negative_records()
    for name, b, status in negs:
        try:
            decode(b)
            got = "Ok"
        except SigError as e:
            got = e.name
        assert got == status, (name, got, status)
        assert name.startswith("too_long") or len(b) <= MAX_RECORD
        print("  neg %s -> %s (%d) len=%d" % (name, status, ST[status], len(b)))
    print("  records=%d negatives=%d distinct negative statuses=%s" % (
        len(golden_profiles()), len(negs), sorted(set(ST[s] for _, _, s in negs))))
    flips = 0
    for name, p in golden_profiles():
        good = encode(p)
        for i in range(len(good) * 8):
            bad = bytearray(good)
            bad[i // 8] ^= 1 << (i % 8)
            try:
                decode(bytes(bad))
                raise AssertionError("bit flip %d of %s accepted" % (i, name))
            except SigError:
                flips += 1
    print("  single-bit flips rejected: %d" % flips)
    # 4. compile expectations
    for row in compile_expectations():
        print("  compile | `%s` | %d | %d | `%s` | %d | %d, %d | %s | %d | `%s` | %d |" % row)
    by = dict(golden_profiles())
    _, ev = compile_profile(by["sixty_minus_two"])
    tabs = {x["name_key"]: x for x in load_tables()}
    assert ev == table_to_events(bytes.fromhex(tabs["sixty_minus_two"]["table_hex"]))
    print("  profile sixty_minus_two == events of built-in table sixty_minus_two: True")
    # equal waveforms compile identically, also for a crank in a 720-degree cycle
    cam = channel(MODE_WIN, edges=[0, 32768])
    pairs = 0
    for teeth, n, d in ((64, 1, 2), (1, 1, 4), (16, 3, 8)):
        edges = []
        for t in range(teeth):
            edges += [bam(t * d, teeth * d), bam(t * d + n, teeth * d)]
        for phi in (0, 1, 3, 12345, 65535):
            sym = channel(MODE_SYM, teeth=teeth, num=n, den=d, phase=phi)
            a = compile_profile(profile("k", ckp=sym, cmp1=cam))
            b = compile_profile(profile("k", ckp=channel(MODE_WIN, edges=edges, phase=phi), cmp1=cam))
            moved = sorted((e + phi) & 0xFFFF for e in edges)
            ih = bool(domain_level(sym)[65535])
            c = compile_profile(profile("k", ckp=channel(MODE_WIN, edges=moved, initial_high=ih), cmp1=cam))
            assert a == b == c, (teeth, n, d, phi)
            pairs += 1
    print("  exactly equal crank waveforms (symmetric, windows + phase, windows) compile identically in a 720-degree cycle: %d cases" % pairs)
    # a second anchor that does not come from section 6: crank lane of a with-cam built-in
    _, ev = compile_profile(by["sixty_minus_two_halfmoon"])
    lane = events_from_levels([x & 1 for x in expand(ev)])
    ref = [x & 1 for x in expand(table_to_events(bytes.fromhex(tabs["sixty_minus_two_with_cam"]["table_hex"])))]
    rots = [k for k in range(240)
            if events_from_levels([ref[(a - bam(k, 240)) & 0xFFFF] for a in range(CYCLE)]) == lane]
    print("  CKP lane of sixty_minus_two_halfmoon == crank lane of built-in sixty_minus_two_with_cam, event for event, at slot rotations %s" % rots)
    # 5. small vectors
    for name, p, vck, vcam in small_vectors():
        try:
            deg, ev = compile_profile(p, vr_ckp=vck, vr_cam=vcam)
            txt = " ".join("%d:%02x" % e for e in ev)
        except SigError as e:
            deg, txt = cycle_deg(p), "status %s (%d)" % (e.name, e.code)
        print("  small %-26s deg=%d  %s" % (name, deg, txt))
    # 6. raster vectors: centre sampling (contract) versus start sampling (must differ)
    for name, p, n in raster_vectors():
        _, ev = compile_profile(p)
        centre = events_to_table(ev, n)
        start = bytes(state_at(ev, bam(j, n)) for j in range(n))
        assert centre != start
        print("  raster %-16s slots=%d centre=%s start=%s" % (name, n, centre.hex(), start.hex()))
    # 7. VR: pair is 0 wherever the tooth is LOW; equal areas; on golden profiles and built-ins
    for name, p in golden_profiles():
        vck, vcam = vr_options(name)
        try:
            _, evv = compile_profile(p, vr_ckp=vck, vr_cam=vcam)
        except SigError:
            continue
        lv = expand(evv)
        for hbit, inv, pb, nb in ((HALL_CKP, p["ch"][0] and p["ch"][0]["invert"], VR_CKP_P, VR_CKP_N),
                                  ((0, HALL_CMP1, HALL_CMP2)[vcam], vcam and p["ch"][vcam] and p["ch"][vcam]["invert"], VR_CMP_P, VR_CMP_N)):
            if not hbit:
                continue
            for x in lv:
                tooth = bool(x & hbit) != bool(inv)
                assert tooth or not (x & (pb | nb)), name
            assert sum(1 for x in lv if x & pb) == sum(1 for x in lv if x & nb), name
    worst = (0, "")
    for x in load_tables():
        ev = table_to_events(bytes.fromhex(x["table_hex"]))
        n0 = len(ev)
        ev = add_vr_lines(ev, HALL_CKP, False, 0, 0)
        if x["channel_mask"] & 2:
            ev = add_vr_lines(ev, HALL_CMP1, False, 1, 0)
        assert check_events(ev)
        if len(ev) > worst[0]:
            worst = (len(ev), "%s (hall-only %d)" % (x["name_key"], n0))
    print("  built-ins with VR CKP + VR CMP1: max events = %d for %s" % worst)
    # 8. anchor that does not come from section 6: the NGC built-in crank lanes
    _, ev = compile_profile(profile("k", ckp=channel(MODE_MISS, teeth=36, num=1, den=2, runs=ngc_runs())))
    lane = list(events_to_table(ev, 360)) * 2
    for x in load_tables():
        if x["legacy_index"] in (29, 30, 31):
            ref = crank_lane_720(bytes.fromhex(x["table_hex"]))
            rots = [k for k in range(720) if ref[k:] + ref[:k] == lane]
            print("  ngc anchor %d %s: rotations %s" % (x["legacy_index"], x["name_key"], rots))
    # 9. which 720-degree built-ins have a crank lane that differs between the two revolutions
    odd = []
    for x in load_tables():
        t = bytes.fromhex(x["table_hex"])
        if x["degrees"] == 720:
            lane0 = crank_lane_720(t)
            h = len(t) // 2
            if len(t) % 2 or lane0[:h] != lane0[h:]:
                odd.append(x["name_key"])
    print("  720-degree built-ins whose crank lane is not 360-periodic: %s" % odd)
    # 10. shiftLines on lists that carry VR lines (revision 3)
    pair = [(0, 0x08), (100, 0x10), (200, 0x00)]
    broken = shift_levels(pair, 0x08, 150)        # the bare transform, one pin of the pair delayed
    assert broken == [(100, 0x10), (150, 0x18), (200, 0x08), (250, 0x00)] and not check_events(broken)
    print("  shift without the mask rule: %s -> EV6 violated" % " ".join("%d:%02x" % e for e in broken))
    for name, ev, mask, delta in shift_vectors():
        status, got = shift_result(ev, mask, delta)
        txt = " ".join("%d:%02x" % e for e in got) if got else "status %s (%d)" % (status, ST[status])
        print("  shift %-28s %-44s mask=%02x delta=%-5d  %s"
              % (name, " ".join("%d:%02x" % e for e in ev), mask, delta, txt))
    tally = {}
    for mask in range(256):
        want = "BadArgument" if (mask & 0x80 or mask_splits_vr_pair(mask)) else "Ok"
        for delta in (0, 1, 150):
            status, got = shift_result(pair, mask, delta)
            assert status == want, (mask, delta, status)
            if got is not None and (delta == 0 or mask == 0):
                assert got == pair
            if got is not None:
                back = shift_lines(got, mask, (CYCLE - delta) & 0xFFFF)
                assert back == pair, (mask, delta)
        tally[want] = tally.get(want, 0) + 1
    print("  shift masks 0..255 on the bare pulse: %d Ok (every result a valid list, and restored by "
          "the opposite shift), %d BadArgument" % (tally["Ok"], tally["BadArgument"]))
    shifted = 0
    for name, p in golden_profiles():
        vck, vcam = vr_options(name)
        try:
            _, evv = compile_profile(p, vr_ckp=vck, vr_cam=vcam)
        except SigError:
            continue
        for mask in (0x18, 0x60, 0x19, 0x78, 0x7F):
            assert check_events(shift_lines(evv, mask, 32768 + 1))
            shifted += 1
    print("  golden profiles with VR lines, pair-whole masks: %d shifts, every result a valid list" % shifted)
    # 11. the input of this model
    tb = check_tables()
    for t in tb:
        print("  FAIL " + t)
    assert not tb
    with open(TABLES, "rb") as fh:
        raw = fh.read()
    print("builtin_tables bytes=%d lines=%d sha256=%s" % (len(raw), raw.count(b"\n"), hashlib.sha256(raw).hexdigest()))
    print("selfcheck ok")


def check_fixtures():
    failures = 0
    for text in check_tables():
        print("FAIL " + text)
        failures += 1
    for path, render in ((EVENTS_FIXTURE, render_builtin_events), (RECORDS_FIXTURE, render_profile_records)):
        try:
            data = render()
        except (SigError, AssertionError, ValueError, KeyError, TypeError, OSError) as e:
            print("FAIL %s cannot be derived: %s: %s" % (path, type(e).__name__, e))
            failures += 1
            continue
        try:
            with open(path, "rb") as fh:
                have = fh.read()
        except OSError as e:
            print("FAIL cannot read %s: %s" % (path, e))
            failures += 1
            continue
        if have != data:
            n = min(len(have), len(data))
            off = next((i for i in range(n) if have[i] != data[i]), n)
            print("FAIL %s differs from the reference at byte %d (file %d bytes, reference %d bytes)"
                  % (path, off, len(have), len(data)))
            failures += 1
    for name, b, status in negative_records():
        try:
            decode(b)
            got = "Ok"
        except SigError as e:
            got = e.name
        if got != status:
            print("FAIL negative record %s: %s, expected %s" % (name, got, status))
            failures += 1
    print("sig-reference: 3 fixtures, %d failure(s)" % failures)
    return 1 if failures else 0


def main(argv):
    if argv[1:] == ["--check-fixtures"]:
        return check_fixtures()
    if argv[1:] == ["--selfcheck"]:
        selfcheck()
        return 0
    if argv[1:] == ["--emit", "builtin_events"]:
        sys.stdout.buffer.write(render_builtin_events())
        return 0
    if argv[1:] == ["--emit", "profile_records"]:
        sys.stdout.buffer.write(render_profile_records())
        return 0
    sys.stderr.write(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
