#!/usr/bin/env python3
"""Reference model of the signal core - executable form of plan 13, section 6.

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

What it is not
  * It is not a second compiler for any product. Nothing ships it, nothing imports it. The one
    compiler is `core/sig_compile` (master plan, section 2).
  * It is not a template for the C++ code. It paints a 65,536-entry level array per output line,
    which the firmware core cannot and must not do; the core works on edge lists.

Owner: the architect. A change here is a contract change (skill `architecture-contracts`).
Python 3.8+, standard library only. Run from the repository root (FILE = this file's path):

  python3 -I -S FILE --selfcheck                    every number quoted in plan 13
  python3 -I -S FILE --emit builtin_events          fixture bytes on standard output
  python3 -I -S FILE --emit profile_records         fixture bytes on standard output
  python3 -I -S FILE --check-fixtures               committed fixtures equal the reference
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

# Status codes (plan 13, section 6.1).
OK = 0
ST = {
    "Ok": 0, "BadArgument": 1, "BadTable": 2, "TooManyEvents": 3, "BadEvents": 4,
    "NoChannel": 10, "BadKey": 11, "BadText": 12, "BadMode": 13, "BadSensor": 14,
    "BadTeeth": 15, "BadDuty": 16, "TooFine": 17, "BadRuns": 18, "BadEdges": 19,
    "PoolOverflow": 20, "NotCanonical": 21,
    "VrToothTooNarrow": 30, "VrOverlap": 31,
    "RecTooShort": 40, "RecBadMagic": 41, "RecBadVersion": 42, "RecBadCrc": 43,
    "RecBadLayout": 44, "RecTooLong": 45,
}

MODE_SYM, MODE_MISS, MODE_WIN = 0, 1, 2
RUN_T, RUN_M, RUN_H = 0, 1, 2
REF_CENTRE, REF_RISE, REF_FALL = 0, 1, 2
MAX_POOL = 512
MAX_STR = 63
MAX_RECORD = 1247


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
    """state: list of 65,536 bundle values. Events = change points (plan 13, section 6.3)."""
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


def shift_lines(ev, line_mask, delta):
    """Delay the lines in line_mask by delta binary-angle units; other lines unchanged."""
    lv = expand(ev)
    out = [(lv[a] & ~line_mask) | (lv[(a - delta) & 0xFFFF] & line_mask) for a in range(CYCLE)]
    return events_from_levels(out)


# ---------------------------------------------------------------- profile model

def channel(mode=MODE_SYM, teeth=0, num=0, den=0, runs=(), edges=(), initial_high=False,
            phase=0, invert=False, sensor=0, polarity=0, ref=0):
    return dict(enabled=True, mode=mode, teeth=teeth, num=num, den=den, runs=list(runs),
                edges=list(edges), initial_high=initial_high, phase=phase, invert=invert,
                sensor=sensor, polarity=polarity, ref=ref)


def profile(key, name="", tags="", ckp=None, cmp1=None, cmp2=None):
    return dict(key=key, name=name, tags=tags, ch=[ckp, cmp1, cmp2])


def _check_text(s, key):
    b = s.encode("utf-8")
    if key:
        if not 1 <= len(b) <= MAX_STR:
            raise SigError("BadKey")
        for c in b:
            if not (48 <= c <= 57 or 65 <= c <= 90 or 97 <= c <= 122 or c == 95):
                raise SigError("BadKey")
    else:
        if len(b) > MAX_STR or any(c < 0x20 or c == 0x7F for c in b):
            raise SigError("BadText")


def validate(p):
    """Order of checks is part of the contract (plan 13, section 6.4)."""
    _check_text(p["key"], True)
    _check_text(p["name"], False)
    _check_text(p["tags"], False)
    if not any(p["ch"]):
        raise SigError("NoChannel")
    pool = 0
    for i, c in enumerate(p["ch"]):
        if c is None:
            continue
        if c["mode"] not in (MODE_SYM, MODE_MISS, MODE_WIN):
            raise SigError("BadMode")
        if c["sensor"] > 2 or c["polarity"] > 1 or c["ref"] > 2:
            raise SigError("BadSensor")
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


def base_level(p, idx):
    """Level of one channel over the cycle, after phase, before invert. 65,536 entries."""
    c = p["ch"][idx]
    revs = 2 if (idx == 0 and cycle_deg(p) == 720) else 1
    lv = [0] * CYCLE
    if c["mode"] in (MODE_SYM, MODE_MISS):
        d, n, teeth = c["den"], c["num"], c["teeth"]
        kinds = []
        if c["mode"] == MODE_SYM:
            kinds = [RUN_T] * teeth
        else:
            for t, cnt in c["runs"]:
                kinds += [t] * cnt
        m = revs * teeth * d
        for s in range(m):
            kind = kinds[(s // d) % teeth]
            high = (kind == RUN_H) or (kind == RUN_T and (s % d) < n)
            if high:
                a0 = bam(s, m)
                a1 = bam(s + 1, m) if s + 1 < m else CYCLE
                for a in range(a0, a1):
                    lv[a] = 1
    else:
        toggles = [0] * CYCLE
        for e in c["edges"]:
            if revs == 2:
                toggles[e >> 1] ^= 1
                toggles[(e >> 1) + HALF] ^= 1
            else:
                toggles[e] ^= 1
        cur = 1 if c["initial_high"] else 0
        for a in range(CYCLE):
            cur ^= toggles[a]
            lv[a] = cur
    phi = (c["phase"] >> 1) if revs == 2 else c["phase"]
    if phi:
        lv = [lv[(a - phi) & 0xFFFF] for a in range(CYCLE)]
    return lv


def vr_lines(lv, polarity, ref):
    """Three-level VR drive from a tooth-level array. Returns (pos, neg) arrays."""
    pos = [0] * CYCLE
    neg = [0] * CYCLE
    rises = [a for a in range(CYCLE) if lv[a] and not lv[a - 1]]
    if not rises:
        return pos, neg                      # constant level: no teeth
    used = [0] * CYCLE
    for r in rises:
        w = 0
        while lv[(r + w) & 0xFFFF]:
            w += 1
        hw = w // 2
        if hw == 0:
            raise SigError("VrToothTooNarrow")
        z = {REF_CENTRE: r + hw, REF_RISE: r, REF_FALL: r + w}[ref] & 0xFFFF
        for k in range(hw):
            a_first = (z - hw + k) & 0xFFFF   # half before the zero crossing
            a_second = (z + k) & 0xFFFF       # half after the zero crossing
            if used[a_first] or used[a_second]:
                raise SigError("VrOverlap")
            used[a_first] = used[a_second] = 1
            (pos if polarity == 0 else neg)[a_first] = 1
            (neg if polarity == 0 else pos)[a_second] = 1
    return pos, neg


def add_vr_lines(ev, src_line, src_inverted, pair, polarity, ref):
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
    pos, neg = vr_lines(tooth, polarity, ref)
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
        ev = add_vr_lines(ev, HALL_CKP, c["invert"], 0, c["polarity"], c["ref"])
    if vr_cam and p["ch"][vr_cam] is not None:
        c = p["ch"][vr_cam]
        ev = add_vr_lines(ev, hall[vr_cam], c["invert"], 1, c["polarity"], c["ref"])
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
    crc = zlib.crc32(bytes(out))
    out += crc.to_bytes(4, "little")
    return bytes(out)


def decode(b):
    if len(b) < 18:                      # 6 header + 1 key + 7 smallest channel + 4 crc
        raise SigError("RecTooShort")
    if len(b) > MAX_RECORD:
        raise SigError("RecTooLong")
    if b[0] != 0x50:
        raise SigError("RecBadMagic")
    if b[1] != 0x01:
        raise SigError("RecBadVersion")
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
    try:
        key, name, tags = take(kl).decode("utf-8"), take(nl).decode("utf-8"), take(tl).decode("utf-8")
    except UnicodeDecodeError:
        raise SigError("BadText")      # reference only; the C++ codec does not check UTF-8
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
        words = 0
        if mode in (MODE_SYM, MODE_MISS):
            t = take(4)
            c["teeth"], c["num"], c["den"] = t[0] | (t[1] << 8), t[2], t[3]
            if mode == MODE_MISS:
                words = take(1)[0]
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
    p = dict(key=key, name=name, tags=tags, ch=chs)
    validate(p)
    return p


# ---------------------------------------------------------------- fixtures

TABLES = "contracts/fixtures/builtin_tables/builtin_tables.json"


def load_tables():
    with open(TABLES, "rb") as fh:
        return json.loads(fh.read().decode("ascii"))["patterns"]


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
    g.append(("min_symmetric", profile("a", ckp=channel(MODE_SYM, teeth=1, num=1, den=2))))
    g.append(("sixty_minus_two", profile("sixty_minus_two", "60-2",
              ckp=channel(MODE_MISS, teeth=60, num=1, den=2, runs=[(RUN_T, 58), (RUN_M, 2)]))))
    g.append(("sixty_minus_two_halfmoon", profile("p_60_2_halfmoon", "60-2 + half-moon cam", "demo",
              ckp=channel(MODE_MISS, teeth=60, num=1, den=2, runs=[(RUN_T, 58), (RUN_M, 2)]),
              cmp1=channel(MODE_WIN, edges=[0, 32768]))))
    g.append(("odd_seven", profile("odd_seven", "7 teeth",
              ckp=channel(MODE_SYM, teeth=7, num=1, den=2))))
    g.append(("ngc_held_high", profile("ngc_36_2_2", "Chrysler NGC 36+2-2",
              ckp=channel(MODE_MISS, teeth=36, num=1, den=2, runs=ngc_runs(), sensor=1, ref=REF_CENTRE),
              cmp1=channel(MODE_WIN, edges=[1000, 9000, 30000, 60000], initial_high=True,
                           phase=8192, sensor=1, polarity=1, ref=REF_FALL))))
    g.append(("wrap_window_inverted", profile("wrap_cam", "wrap-around cam",
              ckp=channel(MODE_SYM, teeth=4, num=1, den=2),
              cmp1=channel(MODE_WIN, edges=[4096, 61440], initial_high=True, invert=True))))
    g.append(("three_channels", profile("three_ch", "3 channels", "tag1,tag2",
              ckp=channel(MODE_MISS, teeth=36, num=1, den=3, runs=[(RUN_T, 35), (RUN_M, 1)], phase=4660),
              cmp1=channel(MODE_SYM, teeth=7, num=2, den=5, phase=65535, sensor=2),
              cmp2=channel(MODE_WIN, edges=[1, 2, 40000, 65535], ref=REF_RISE))))
    g.append(("constant_high_cam", profile("const_cam", "",
              ckp=channel(MODE_SYM, teeth=2, num=1, den=2),
              cmp2=channel(MODE_WIN, edges=[], initial_high=True))))
    g.append(("crank_windows", profile("crank_win", "crank windows",
              ckp=channel(MODE_WIN, edges=[0, 8192, 16385, 49153], phase=3),
              cmp1=channel(MODE_SYM, teeth=1, num=1, den=2))))
    g.append(("vr_overlap", profile("vr_overlap", "wide tooth then a close narrow tooth",
              ckp=channel(MODE_WIN, edges=[0, 32768, 36864, 40960], sensor=1, ref=REF_FALL))))
    return g


def vr_options(name):
    """(vr_ckp, vr_cam) used for the "events_vr" entry; None when VR compile must fail."""
    return {"ngc_held_high": (True, 1), "three_channels": (True, 2),
            "sixty_minus_two_halfmoon": (True, 1), "odd_seven": (True, 0),
            "sixty_minus_two": (True, 0), "min_symmetric": (True, 0),
            "wrap_window_inverted": (True, 1), "constant_high_cam": (True, 2),
            "crank_windows": (True, 1), "vr_overlap": (True, 0)}[name]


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
            vr = (0, len(evv), "%08x" % zlib.crc32(events_bytes(evv)))
        except SigError as e:
            vr = (e.code, 0, "-")
        rows.append((name, deg, len(ev), "%08x" % zlib.crc32(events_bytes(ev)), int(vck), vcam) + vr)
    return rows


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


def recrc(body):
    return bytes(body) + zlib.crc32(bytes(body)).to_bytes(4, "little")


def negative_records():
    """Name, bytes, expected status name. Built from the 'sixty_minus_two_halfmoon' record."""
    good = encode(dict(golden_profiles())["sixty_minus_two_halfmoon"])
    body = bytearray(good[:-4])
    out = []

    def mut(name, status, fn, fix_crc=True):
        b = bytearray(body)
        r = fn(b)
        b = r if r is not None else b
        out.append((name, recrc(b) if fix_crc else bytes(b) + good[-4:], status))

    out.append(("truncated_17", good[:17], "RecTooShort"))
    out.append(("crc_flipped", good[:-1] + bytes((good[-1] ^ 1,)), "RecBadCrc"))
    mut("payload_flipped", "RecBadCrc", lambda b: b.__setitem__(10, b[10] ^ 0x20), fix_crc=False)
    mut("bad_magic", "RecBadMagic", lambda b: b.__setitem__(0, 0x51))
    mut("bad_version", "RecBadVersion", lambda b: b.__setitem__(1, 0x02))
    mut("reserved_flag", "RecBadLayout", lambda b: b.__setitem__(2, b[2] | 0x40))
    mut("invert_without_channel", "RecBadLayout", lambda b: b.__setitem__(2, b[2] | 0x20))
    mut("trailing_byte", "RecBadLayout", lambda b: b + b"\x00")
    mut("missing_last_edge", "RecBadLayout", lambda b: b[:-2])
    mut("key_bad_char", "BadKey", lambda b: b.__setitem__(6, 0x2D))
    mut("key_len_zero", "RecBadLayout", lambda b: b.__setitem__(3, 0))
    kl, nl, tl = body[3], body[4], body[5]
    ck = 6 + kl + nl + tl                      # CKP channel block
    cam = ck + 3 + 4 + 1 + 4                   # CMP1 channel block (two runs)
    mut("mode_three", "BadMode", lambda b: b.__setitem__(ck, b[ck] | 3))
    mut("duty_num_ge_den", "BadDuty", lambda b: b.__setitem__(ck + 5, 2))
    mut("run_sum_mismatch", "BadRuns", lambda b: b.__setitem__(ck + 8, 57))
    mut("run_type_three", "BadRuns", lambda b: b.__setitem__(ck + 9, b[ck + 9] | 0xC0))
    mut("edges_not_increasing", "BadEdges", lambda b: b.__setitem__(cam + 5, 1) or b.__setitem__(cam + 6, 0x80))
    mut("initial_high_on_missing", "NotCanonical", lambda b: b.__setitem__(ck, b[ck] | 0x80))
    mut("sensor_three", "BadSensor", lambda b: b.__setitem__(ck, b[ck] | 0x0C))
    return out


def selfcheck():
    # 1. angle vectors
    vec = [(0, 120, 0), (1, 120, 546), (60, 120, 32768), (119, 120, 64990), (120, 120, 0),
           (1, 3, 21845), (2, 3, 43691), (1, 7, 9362), (3, 14, 14043), (1, 9, 7282),
           (1, 65536, 1), (1, 131072, 1), (1, 1080, 61), (539, 1080, 32707), (1, 2, 32768)]
    for n, d, want in vec:
        assert bam(n, d) == want, (n, d, bam(n, d), want)
    # 2. built-in events
    be = render_builtin_events()
    print("builtin_events bytes=%d sha256=%s" % (len(be), hashlib.sha256(be).hexdigest()))
    doc = json.loads(be.decode("ascii"))
    print("builtin_events count=%d total_events=%d" % (doc["count"], doc["total_events"]))
    for k in ("sixty_minus_two", "sixty_minus_two_with_cam", "optispark_lt1", "audi_135_with_cam",
              "dizzy_four_trigger_return", "four_minus_one_with_cam"):
        e = [x for x in doc["patterns"] if x["name_key"] == k][0]
        print("  %s events=%d crc32=%s first=%s" % (k, e["event_count"], e["crc32"], e["events_hex"][:16]))
    # 3. records
    pr = render_profile_records()
    print("profile_records bytes=%d sha256=%s" % (len(pr), hashlib.sha256(pr).hexdigest()))
    for name, p in golden_profiles():
        print("  rec %s len=%d %s" % (name, len(encode(p)), encode(p).hex()))
    for name, b, status in negative_records():
        try:
            decode(b)
            got = "Ok"
        except SigError as e:
            got = e.name
        assert got == status, (name, got, status)
        print("  neg %s -> %s (%d)" % (name, status, ST[status]))
    # every single-bit flip of every good record is rejected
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
        print("  compile %-26s deg=%d events=%d crc=%s | vr_ckp=%d vr_cam=%d status=%d events=%d crc=%s" % row)
    by = dict(golden_profiles())
    _, ev = compile_profile(by["sixty_minus_two"])
    tbl = bytes.fromhex([x for x in load_tables() if x["name_key"] == "sixty_minus_two"][0]["table_hex"])
    assert ev == table_to_events(tbl)
    print("  profile sixty_minus_two == events of built-in table sixty_minus_two: True")
    # 5. small hand-checkable vectors
    for name, p, vck, vcam in small_vectors():
        try:
            deg, ev = compile_profile(p, vr_ckp=vck, vr_cam=vcam)
            txt = " ".join("%d:%02x" % e for e in ev)
        except SigError as e:
            deg, txt = cycle_deg(p), "status %s (%d)" % (e.name, e.code)
        print("  small %-22s deg=%d  %s" % (name, deg, txt))
    # 6. VR on the built-in tables (capacity input for Phase 4)
    worst = (0, "")
    for x in load_tables():
        ev = table_to_events(bytes.fromhex(x["table_hex"]))
        n0 = len(ev)
        ev = add_vr_lines(ev, HALL_CKP, False, 0, 0, REF_CENTRE)
        if x["channel_mask"] & 2:
            ev = add_vr_lines(ev, HALL_CMP1, False, 1, 0, REF_CENTRE)
        assert check_events(ev)
        if len(ev) > worst[0]:
            worst = (len(ev), "%s (hall-only %d)" % (x["name_key"], n0))
    print("  built-ins with VR CKP + VR CMP1 (centre): max events = %d for %s" % worst)
    print("selfcheck ok")


def small_vectors():
    v = []
    sym = lambda **k: channel(MODE_SYM, **k)
    v.append(("one_tooth", profile("k", ckp=sym(teeth=1, num=1, den=2)), False, 0))
    v.append(("odd_three_teeth_1_3", profile("k", ckp=sym(teeth=3, num=1, den=3)), False, 0))
    v.append(("held_high_wrap", profile("k", ckp=channel(MODE_MISS, teeth=4, num=1, den=2,
              runs=[(RUN_T, 1), (RUN_M, 1), (RUN_T, 1), (RUN_H, 1)])), False, 0))
    v.append(("window_wrap", profile("k", ckp=channel(MODE_WIN, edges=[4096, 61440], initial_high=True)), False, 0))
    v.append(("phase_quarter", profile("k", ckp=sym(teeth=2, num=1, den=2, phase=16384)), False, 0))
    v.append(("crank_duplicated", profile("k", ckp=sym(teeth=1, num=1, den=2),
              cmp1=channel(MODE_WIN, edges=[0, 32768])), False, 0))
    v.append(("cam_phase_wrap", profile("k", ckp=sym(teeth=1, num=1, den=2),
              cmp1=channel(MODE_WIN, edges=[0, 32768], phase=49152)), False, 0))
    v.append(("crank_phase_in_720", profile("k", ckp=sym(teeth=1, num=1, den=2, phase=16384),
              cmp1=channel(MODE_WIN, edges=[0, 32768])), False, 0))
    v.append(("invert_ckp", profile("k", ckp=sym(teeth=1, num=1, den=2, invert=True)), False, 0))
    v.append(("cam_only_constant", profile("k", cmp2=channel(MODE_WIN, edges=[], initial_high=True)), False, 0))
    v.append(("vr_centre", profile("k", ckp=sym(teeth=1, num=1, den=2)), True, 0))
    v.append(("vr_centre_inverted", profile("k", ckp=sym(teeth=1, num=1, den=2, polarity=1)), True, 0))
    v.append(("vr_ref_rise", profile("k", ckp=sym(teeth=1, num=1, den=4, ref=REF_RISE)), True, 0))
    v.append(("vr_ref_fall", profile("k", ckp=sym(teeth=1, num=1, den=4, ref=REF_FALL)), True, 0))
    v.append(("vr_hall_inverted", profile("k", ckp=sym(teeth=1, num=1, den=2, invert=True)), True, 0))
    v.append(("vr_cam2_pair", profile("k", ckp=sym(teeth=1, num=1, den=2),
              cmp2=channel(MODE_WIN, edges=[8192, 16384])), False, 2))
    v.append(("vr_overlap", profile("k", ckp=channel(MODE_WIN, edges=[0, 32768, 36864, 40960], ref=REF_FALL)), True, 0))
    v.append(("vr_same_teeth_centre", profile("k", ckp=channel(MODE_WIN, edges=[0, 32768, 36864, 40960])), True, 0))
    v.append(("vr_too_narrow", profile("k", ckp=channel(MODE_WIN, edges=[100, 101])), True, 0))
    return v


EVENTS_FIXTURE = "contracts/fixtures/builtin_events/builtin_events.json"
RECORDS_FIXTURE = "contracts/fixtures/profile_records/profile_records.json"


def check_fixtures():
    failures = 0
    for path, data in ((EVENTS_FIXTURE, render_builtin_events()), (RECORDS_FIXTURE, render_profile_records())):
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
    print("sig-reference: 2 fixtures, %d failure(s)" % failures)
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
