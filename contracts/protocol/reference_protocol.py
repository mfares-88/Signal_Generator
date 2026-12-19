#!/usr/bin/env python3
"""Reference model of the device link protocol 2 (plan 20 section 6.5) and the pack store file
format (plan 20 section 6.4). Executable form of the contract and the only generator of
  contracts/fixtures/protocol/*.ndjson
  contracts/fixtures/profile_store/*.sgpk and packs.json
No C++ program can write those files; the C++ runners only compare against them.

What it is not: it is not a second profile compiler. Edge lists, ecrc and cycle_deg come from
`contracts/signal_model/reference_model.py` (the normative signal reference, loaded by path),
and the one parity row (`compile_builtin_parity`) is also checked against
`contracts/fixtures/builtin_events`.

Run from the repository root:
  python3 -I -S contracts/protocol/reference_protocol.py --emit        write every fixture file
  python3 -I -S contracts/protocol/reference_protocol.py --check-fixtures
        rebuild everything in memory; compare byte for byte with the files; replay every row
        from the files against the model with the runner's matching rules; anchor checks.
Python 3.8+, standard library only. Owner: the architect; a change is a contract change.
"""
import base64
import binascii
import importlib.util
import json
import os
import re
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
FIX = os.path.join(ROOT, "contracts", "fixtures", "protocol")
PACKS = os.path.join(ROOT, "contracts", "fixtures", "profile_store")
BUILTIN_EVENTS = os.path.join(ROOT, "contracts", "fixtures", "builtin_events", "builtin_events.json")

_spec = importlib.util.spec_from_file_location(
    "reference_model", os.path.join(ROOT, "contracts", "signal_model", "reference_model.py"))
rm = importlib.util.module_from_spec(_spec)
sys.modules["reference_model"] = rm
_spec.loader.exec_module(rm)

PROTO_MIN, PROTO_MAX = 1, 2
MAX_LINE = 2048
with open(os.path.join(ROOT, "contracts", "protocol.json"), encoding="utf-8") as _fh:
    MAX_MEMBERS = json.load(_fh)["framing"]["max_members"]   # R-L3: members of a client frame that are read
LIST_PAGE, COMPILE_PAGE = 32, 256
REC_MIN, REC_MAX = 16, 1247
ID_MAX = 2147483647

ERRORS = ["BAD_FRAME", "UNKNOWN_VERB", "BAD_ARGS", "BAD_BASE64", "BAD_RECORD", "TOO_LARGE", "BAD_KEY",
          "NOT_FOUND", "STORE_FULL", "STORE_IO", "STORE_DAMAGED", "COMPILE", "PERIOD_TOO_SHORT",
          "NO_PROFILE", "UNSUPPORTED", "BUSY", "QUEUE_FULL", "TOO_MANY_EVENTS", "PLAYER_LIMIT"]
ERR_TEXT = {c: c.lower().replace("_", " ") for c in ERRORS}
ERR_TEXT["BUSY"] = "stop the output to save"   # D-L22: a store write while the output runs (board only)

LEGACY = ["hello", "list", "scan", "provision", "forgetWifi", "rpm", "start", "stop", "invert",
          "selBuiltin", "selNamed", "loadDsl", "sweep", "comp", "capStart", "capStop", "save"]
UNSUPPORTED_ON_SIM = ["scan", "provision", "forgetWifi", "loadDsl", "save"]
V2_VERBS = ["profile.put", "profile.get", "profile.list", "profile.delete", "profile.apply",
            "profile.status", "profile.compile", "phase.set"]
SIM_VERBS = ["hello", "list", "rpm", "start", "stop", "invert", "selBuiltin", "selNamed", "sweep",
             "capStart", "capStop"] + V2_VERBS

# ------------------------------------------------------------------------------ helpers

def jdump(o):
    return json.dumps(o, separators=(",", ":"), ensure_ascii=False)


def b64e(b):
    return base64.b64encode(b).decode("ascii")


def b64d(s):
    """Strict RFC 4648: alphabet, padding, no whitespace, canonical trailing bits."""
    if not isinstance(s, str) or not re.fullmatch(r"(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?", s):
        raise ValueError("base64")
    try:
        b = base64.b64decode(s, validate=True)
    except (binascii.Error, ValueError):
        raise ValueError("base64")
    if base64.b64encode(b).decode("ascii") != s:
        raise ValueError("base64")
    return b


def rec_crc(rec):
    return int.from_bytes(rec[-4:], "little")


def pad4(n):
    return (n + 3) & ~3


# ------------------------------------------------------------------------------ pack file

def pack_header(base_seq=0, version=1, bad_crc=False):
    h = b"SGPK" + struct.pack("<HHI", version, 16, base_seq)
    c = zlib.crc32(h)
    if bad_crc:
        c ^= 0xFFFFFFFF
    return h + struct.pack("<I", c)


def pack_entry(kind, key, rec, seq):
    kb = key.encode("ascii")
    body = kb + rec
    hdr = struct.pack("<HBBHHI", 0xA5C3, kind, len(kb), len(rec), 0, seq)
    crc = zlib.crc32(hdr + body)
    return hdr + struct.pack("<I", crc) + body + b"\0" * (pad4(len(body)) - len(body))


def entry_size(key, rec):
    return 16 + pad4(len(key) + (len(rec) if rec is not None else 0))


def _entry_at(data, off, last_seq):
    """Valid entry at off -> (kind, key, rec, seq, next_off) or None."""
    if off + 16 > len(data):
        return None
    sync, kind, kl, rl, zero, seq, crc = struct.unpack_from("<HBBHHII", data, off)
    if sync != 0xA5C3 or kind not in (1, 2) or not 1 <= kl <= 63 or zero != 0:
        return None
    if kind == 1 and not REC_MIN <= rl <= REC_MAX:
        return None
    if kind == 2 and rl != 0:
        return None
    end = off + 16 + pad4(kl + rl)
    if end > len(data):
        return None
    body = data[off + 16:off + 16 + kl + rl]
    if zlib.crc32(data[off:off + 12] + body) != crc:
        return None
    if seq <= last_seq:
        return None
    return kind, body[:kl].decode("ascii", "replace"), body[kl:], seq, end


def open_pack(data, idx_cap=1000):
    """Plan 20 section 6.4 rules 3-5. Returns a dict describing the result."""
    out = dict(result="Ok", live={}, entries=0, damaged=0, overflow=0, dropped=0, truncated_at=None, rewritten=False)
    n = len(data)
    if n == 0:
        out["rewritten"] = True
        return out
    if n < 16:
        out["rewritten"] = True
        out["truncated_at"] = 0
        return out
    magic, version, hlen, base, crc = struct.unpack_from("<4sHHII", data, 0)
    valid = magic == b"SGPK" and hlen == 16 and zlib.crc32(data[:12]) == crc
    if valid and version > 1:
        out["result"] = "Version"
        return out
    if valid and version != 1:
        valid = False
    entries = []
    off, last = 16, -1
    while off < n:
        e = _entry_at(data, off, last)
        if e:
            entries.append(e)
            last = e[3]
            off = e[4]
            continue
        found = None
        o = off + 4
        while o + 16 <= n:
            f = _entry_at(data, o, last)
            if f:
                found = o
                break
            o += 4
        if found is None:
            out["truncated_at"] = off
        else:
            out["damaged"] = 1
            off = found
            continue
        break
    if not valid:
        if n == 16:
            out["rewritten"] = True
            return out
        if not entries:
            out["result"] = "Damaged"
            return out
        out["damaged"] = 1
    live = {}
    for kind, key, rec, seq, _ in entries:
        if kind == 1:
            live[key] = rec
        else:
            live.pop(key, None)
    # entries are in seq order; the first idx_cap live keys by seq of their newest entry
    order = []
    seen = {}
    for kind, key, rec, seq, _ in entries:
        if kind == 1:
            seen[key] = seq
        else:
            seen.pop(key, None)
    order = sorted(seen.items(), key=lambda kv: kv[1])
    if len(order) > idx_cap:
        keep = set(k for k, _ in order[:idx_cap])
        out["overflow"] = 1
        out["dropped"] = len(order) - idx_cap
        live = {k: v for k, v in live.items() if k in keep}
    out["live"] = live
    out["entries"] = len(entries)
    return out


def build_pack(ops, base_seq=0):
    """ops: list of ('put', key, rec) / ('del', key). Returns the file bytes."""
    data = bytearray(pack_header(base_seq))
    seq = base_seq + 1
    for op in ops:
        if op[0] == "put":
            data += pack_entry(1, op[1], op[2], seq)
        else:
            data += pack_entry(2, op[1], b"", seq)
        seq += 1
    return bytes(data)


# ------------------------------------------------------------------------------ profiles

def mk(key, name="", tags="", teeth=4, phase=0, extra=None):
    ck = rm.channel(rm.MODE_SYM, teeth=teeth, num=1, den=2, phase=phase)
    cam = None
    if extra == "cam":
        cam = rm.channel(rm.MODE_WIN, edges=[0, 32768], phase=phase)
    return rm.profile(key, name, tags, ckp=ck, cmp1=cam)


def mkrec(*a, **k):
    return rm.encode(mk(*a, **k))


GOLD = dict((n, rm.encode(p)) for n, p in rm.golden_profiles())

_events_cache = {}


def compiled(rec):
    """(cycle_deg, event bytes) of a record, through the reference model."""
    if rec not in _events_cache:
        p = rm.decode(rec)
        deg, ev = rm.compile_profile(p)
        _events_cache[rec] = (deg, rm.events_bytes(ev), len(ev))
    return _events_cache[rec]


def phases_of(p):
    return [c["phase"] if c else 0 for c in p["ch"]]


# ------------------------------------------------------------------------------ device model

class Device:
    def __init__(self, opts="", store=None, board=False):
        a = opts.split()
        self.board = bool(board)
        self.running = False
        self.records = 1000
        self.max_bytes = 262144
        self.events_max = 16384 if self.board else 163840
        self.ui_class = "headless"
        self.proto1 = False
        i = 0
        while i < len(a):
            if a[i] == "--records":
                self.records = int(a[i + 1]); i += 2
            elif a[i] == "--max-bytes":
                self.max_bytes = int(a[i + 1]); i += 2
            elif a[i] == "--events-max":
                self.events_max = int(a[i + 1]); i += 2
            elif a[i] == "--ui-class":
                self.ui_class = a[i + 1]; i += 2
            elif a[i] == "--proto1":
                self.proto1 = True; i += 1
            else:
                raise ValueError("opt " + a[i])
        self.live = {}
        self.file_bytes = 16
        self.gen = 0
        if store:
            data = open(os.path.join(PACKS, store), "rb").read()
            o = open_pack(data, self.records)
            assert o["result"] == "Ok" and not o["damaged"], store
            self.live = dict(o["live"])
            self.gen = o["entries"]
            self.file_bytes = len(data) if o["truncated_at"] is None else o["truncated_at"]
        self.applied = None   # dict(key, scratch, p, crc)

    def player_fields(self, deg):
        """Plan 20 rev 3 D-L21: the board plays through a 1 degree table raster; the simulator plays events."""
        if self.board:
            return dict(player="table", slots=deg, q_units=65536 // deg)
        return dict(player="events", slots=0, q_units=1)

    # -- store
    def live_bytes(self):
        return 16 + sum(entry_size(k, r) for k, r in self.live.items())

    def put(self, key, rec):
        new = key not in self.live
        sz = entry_size(key, rec)
        if (new and len(self.live) >= self.records) or self.file_bytes + sz > self.max_bytes:
            self.live_compact()
            if (new and len(self.live) >= self.records) or self.file_bytes + sz > self.max_bytes:
                return False
        self.live[key] = rec
        self.file_bytes += sz
        self.gen += 1
        return True

    def live_compact(self):
        self.file_bytes = self.live_bytes()
        self.gen = len(self.live)

    def delete(self, key):
        sz = entry_size(key, None)
        if self.file_bytes + sz > self.max_bytes:
            self.live_compact()
            if self.file_bytes + sz > self.max_bytes:
                return False
        del self.live[key]
        self.file_bytes += sz
        self.gen += 1
        return True

    def caps(self, proto, id_):
        f = {"t": "caps"}
        if id_ is not None:
            f["id"] = id_
        f.update({"proto": proto, "proto_min": PROTO_MIN, "proto_max": PROTO_MAX, "fw": "sim-1",
                  "board": "jc4827w543" if self.board else "host_sim", "player": "table" if self.board else "events",
                  "ui_class": self.ui_class, "transports": ["tcp", "ws"],
                  "max_line": MAX_LINE,
                  "limits": {"rec_min": REC_MIN, "rec_max": REC_MAX, "key_max": 63, "name_max": 63,
                             "pool_words": 512, "channels": 3, "player_slots_360": 360 if self.board else 0, "store_records": self.records,
                             "store_bytes": self.max_bytes, "list_page": LIST_PAGE,
                             "compile_page": COMPILE_PAGE, "events_max": self.events_max},
                  "features": {"dsl": False, "profile_store": True, "profile_play": True, "phase": True,
                               "wifi": self.board, "store_write_running": not self.board},
                  "verbs": list(SIM_VERBS)})
        return f

    def link(self):
        return {"t": "link", "mode": "STA", "ssid": "sim", "ip": "127.0.0.1", "rssi": 0, "mdns": "siggen"}

    def tel(self):
        return {"t": "tel", "rpm": 0, "baseRpm": 1000, "run": False, "pat": "", "deg": 360, "mask": 1,
                "inv": False, "edge": 0, "cycUs": 0, "drop": 0, "stall": 0}


def err(code, id_=None, status=None):
    f = {"t": "ack"}
    if id_ is not None:
        f["id"] = id_
    f.update({"ok": False, "err": ERR_TEXT[code], "code": code})
    if status:
        f["status"] = status
    return f


def ok(id_, **kw):
    f = {"t": "ack"}
    if id_ is not None:
        f["id"] = id_
    f["ok"] = True
    f.update(kw)
    return f


CATALOG = {"$catalog": True}


class _Frame(dict):
    """The members the device reads (the first MAX_MEMBERS; a repeated name: the last wins) and the values of
    the later ones, which are still checked for nesting."""
    later = ()


def _first_members(pairs):
    f = _Frame(pairs[:MAX_MEMBERS])
    f.later = [v for _, v in pairs[MAX_MEMBERS:]]
    return f


class Session:
    """One connection. handle(raw_line_text) -> list of frames, or [{'$close': code}]."""

    def __init__(self, dev, transport):
        self.d = dev
        self.t = transport
        self.v2 = False

    def greeting(self):
        return [self.d.link()]

    def handle(self, text):
        d = self.d
        if len(text.encode("utf-8")) > MAX_LINE:
            return [{"$close": 1009}] if self.t == "ws" else [err("BAD_FRAME")]
        try:
            obj = json.loads(text, object_pairs_hook=_first_members)
        except ValueError:
            obj = None
        bad = (not isinstance(obj, dict) or not isinstance(obj.get("t"), str)
               or any(isinstance(v, (dict, list)) for v in obj.values())
               or any(isinstance(v, (dict, list)) for v in getattr(obj, "later", ())))
        if bad:
            return [err("BAD_FRAME")] if self.v2 else []
        id_ = obj.get("id")
        if isinstance(id_, bool) or not isinstance(id_, int) or not 0 <= id_ <= ID_MAX:
            id_ = None
        t = obj["t"]
        if t == "hello":
            return self.hello(obj, id_)
        if t in LEGACY:
            return self.legacy(t, obj, id_)
        if self.v2 and (t in V2_VERBS):
            if id_ is None:
                return [err("BAD_ARGS")]
            return self.v2verb(t, obj, id_)
        if self.v2:
            return [err("UNKNOWN_VERB", id_)] if id_ is not None else []
        return []

    # -- protocol 1 and the version rule
    def hello(self, o, id_):
        d = self.d
        if "proto" in o:
            p = o["proto"]
            if isinstance(p, bool) or not isinstance(p, int) or p < 0:
                return [err("BAD_ARGS", id_)]
        else:
            p = 0
        if p <= 1 or d.proto1:
            return [d.link(), d.tel(), dict(CATALOG)]
        self.v2 = True
        return [d.caps(min(p, PROTO_MAX), id_), d.link(), d.tel()]

    def legacy(self, t, o, id_):
        def ack(okv, text=None):
            f = {"t": "ack"}
            if id_ is not None:
                f["id"] = id_
            if okv:
                f["ok"] = True
            else:
                f["ok"] = False
                f["err"] = text
            return [f]
        if t == "list":
            return [dict(CATALOG)]
        if t in UNSUPPORTED_ON_SIM or t == "comp":
            return ack(False, "unsupported")
        if t == "rpm":
            v = o.get("v")
            return ack(True) if isinstance(v, int) and not isinstance(v, bool) else ack(False, "bad rpm")
        if t in ("start", "stop"):
            self.d.running = (t == "start")
            return ack(True)
        if t in ("invert", "sweep", "capStart", "capStop"):
            return ack(True)
        if t == "selBuiltin":
            i = o.get("i")
            if not isinstance(i, int) or isinstance(i, bool) or i < 0:
                return ack(False, "bad index")
            return ack(False, "bad index")   # the simulator has no catalog rows
        if t == "selNamed":
            if not isinstance(o.get("key"), str):
                return ack(False, "bad key")
            return ack(False, "unknown key")
        return []

    # -- protocol 2
    def v2verb(self, t, o, id_):
        d = self.d
        try:
            return getattr(self, "v_" + t.replace(".", "_"))(o, id_)
        except Reject as r:
            return [err(r.code, id_, r.status)]

    def key_arg(self, o):
        k = o.get("key")
        if not isinstance(k, str):
            raise Reject("BAD_ARGS")
        try:
            rm.check_key_bytes(k.encode("utf-8"))
        except rm.SigError:
            raise Reject("BAD_KEY", "BadKey")
        return k

    def rec_arg(self, o):
        try:
            if not isinstance(o.get("rec"), str):
                raise Reject("BAD_ARGS")
            raw = b64d(o["rec"])
        except ValueError:
            raise Reject("BAD_BASE64")
        if len(raw) > REC_MAX:
            raise Reject("TOO_LARGE", "RecTooLong")
        try:
            p = rm.decode(raw)
        except rm.SigError as e:
            if e.name == "BadKey":
                raise Reject("BAD_KEY", e.name)
            raise Reject("BAD_RECORD", e.name)
        return raw, p

    def int_arg(self, o, name, lo, hi, default=None):
        if name not in o:
            if default is None:
                raise Reject("BAD_ARGS")
            return default
        v = o[name]
        if isinstance(v, bool) or not isinstance(v, int) or not lo <= v <= hi:
            raise Reject("BAD_ARGS")
        return v

    def v_profile_put(self, o, id_):
        raw, p = self.rec_arg(o)
        if self.d.board and self.d.running:
            raise Reject("BUSY")
        if not self.d.put(p["key"], raw):
            raise Reject("STORE_FULL")
        return [ok(id_, key=p["key"], crc=rec_crc(raw), len=len(raw), gen=self.d.gen)]

    def v_profile_get(self, o, id_):
        k = self.key_arg(o)
        if k not in self.d.live:
            raise Reject("NOT_FOUND")
        r = self.d.live[k]
        return [ok(id_, key=k, rec=b64e(r), crc=rec_crc(r))]

    def v_profile_delete(self, o, id_):
        k = self.key_arg(o)
        if self.d.board and self.d.running:
            raise Reject("BUSY")
        if k not in self.d.live:
            raise Reject("NOT_FOUND")
        if not self.d.delete(k):
            raise Reject("STORE_FULL")
        return [ok(id_, key=k, gen=self.d.gen)]

    def v_profile_list(self, o, id_):
        frm = self.int_arg(o, "from", 0, ID_MAX, 0)
        mx = self.int_arg(o, "max", 1, ID_MAX, LIST_PAGE)
        mx = min(mx, LIST_PAGE)
        keys = sorted(self.d.live, key=lambda k: k.encode())
        total = len(keys)
        page = keys[frm:frm + mx] if frm < total else []
        out = []
        for j, k in enumerate(page):
            r = self.d.live[k]
            out.append({"t": "prof", "id": id_, "i": frm + j, "key": k, "name": rm.decode(r)["name"],
                        "len": len(r), "crc": rec_crc(r)})
        nxt = frm + len(page) if frm + len(page) < total else -1
        out.append(ok(id_, n=len(page), total=total, next=nxt, gen=self.d.gen))
        return out

    def pick(self, o):
        has_rec, has_key = "rec" in o, "key" in o
        if has_rec == has_key:
            raise Reject("BAD_ARGS")
        if has_rec:
            raw, p = self.rec_arg(o)
            return raw, p, True
        k = self.key_arg(o)
        if k not in self.d.live:
            raise Reject("NOT_FOUND")
        raw = self.d.live[k]
        return raw, rm.decode(raw), False

    def check_events(self, raw):
        deg, eb, n = compiled(raw)
        if n > self.d.events_max:
            raise Reject("TOO_MANY_EVENTS")
        if self.d.board:
            ang = [int.from_bytes(eb[4 * i:4 * i + 2], "little") for i in range(n)]
            gaps = [ang[(i + 1) % n] - ang[i] + (65536 if i + 1 == n else 0) for i in range(n)]
            if n and min(gaps) * deg < 65536:       # two edges closer than one 1 degree slot
                raise Reject("PLAYER_LIMIT")
        return deg, eb, n

    def state_fields(self):
        a = self.d.applied
        deg, eb, n = a["ev"]
        ph = phases_of(a["p"])
        return dict(ecrc=zlib.crc32(eb), events=n, cycle_deg=deg, p0=ph[0], p1=ph[1], p2=ph[2],
                    **self.d.player_fields(deg))

    def v_profile_apply(self, o, id_):
        raw, p, scratch = self.pick(o)
        deg, eb, n = self.check_events(raw)
        self.d.applied = dict(key=p["key"], scratch=scratch, p=p, crc=rec_crc(raw), ev=(deg, eb, n))
        return [ok(id_, key=p["key"], crc=rec_crc(raw), **self.state_fields())]

    def v_profile_status(self, o, id_):
        a = self.d.applied
        if not a:
            return [ok(id_, applied=False)]
        return [ok(id_, applied=True, scratch=a["scratch"], key=a["key"], crc=a["crc"], **self.state_fields())]

    def v_profile_compile(self, o, id_):
        raw, p, _ = self.pick(o)
        frm = self.int_arg(o, "from", 0, ID_MAX, 0)
        mx = min(self.int_arg(o, "max", 1, ID_MAX, COMPILE_PAGE), COMPILE_PAGE)
        deg, eb, n = self.check_events(raw)
        page = eb[4 * frm:4 * (frm + mx)] if frm < n else b""
        cnt = len(page) // 4
        nxt = frm + cnt if frm + cnt < n else -1
        return [ok(id_, total=n, n=cnt, next=nxt, cycle_deg=deg, ecrc=zlib.crc32(eb), ev=b64e(page))]

    def v_phase_set(self, o, id_):
        ch = self.int_arg(o, "ch", 0, 2)
        units = self.int_arg(o, "units", 0, 65535)
        a = self.d.applied
        if not a:
            raise Reject("NO_PROFILE")
        if not a["p"]["ch"][ch]:
            raise Reject("BAD_ARGS")
        a["p"]["ch"][ch]["phase"] = units
        deg, ev = rm.compile_profile(a["p"])
        a["ev"] = (deg, rm.events_bytes(ev), len(ev))
        f = self.state_fields()
        return [ok(id_, ch=ch, units=units, ecrc=f["ecrc"], events=f["events"], p0=f["p0"], p1=f["p1"], p2=f["p2"],
                   player=f["player"], slots=f["slots"], q_units=f["q_units"])]


class Reject(Exception):
    def __init__(self, code, status=None):
        Exception.__init__(self, code)
        self.code = code
        self.status = status


# ------------------------------------------------------------------------------ matching (runner rules)

def _same_type(a, b):
    if isinstance(a, bool) or isinstance(b, bool):
        return isinstance(a, bool) and isinstance(b, bool)
    if isinstance(a, (int, float)) and isinstance(b, (int, float)):
        return True
    return type(a) == type(b)


def frame_matches(want, got, volatile):
    """want and got are parsed frames. Members listed in want must equal got (volatile: same type)."""
    if "$catalog" in want:
        return got.get("t") in ("catBegin",)   # the catalog is matched as a block by the runner
    if want.get("t") != got.get("t"):
        return False
    for k, v in want.items():
        if k not in got:
            return False
        vol = k in volatile.get(want["t"], ())
        if vol:
            if not _same_type(v, got[k]):
                return False
        elif v != got[k]:
            return False
    return True


def load_volatile():
    p = json.load(open(os.path.join(ROOT, "contracts", "protocol.json"), encoding="utf-8"))
    return {name: set(m for m, spec in f.get("members", {}).items() if spec.get("volatile"))
            for name, f in p["frames"].items()}


def replay(row, volatile):
    """Runs one fixture row against the model. Returns a list of failure strings."""
    fails = []
    for tr in row.get("transports", ["tcp", "ws"]):
        s = Session(Device(row.get("opts", ""), row.get("store") or None, row.get("board") is True), tr)
        pending = list(s.greeting())
        for si, st in enumerate(row["steps"]):
            if "send" in st:
                snd = st["send"]
                text = snd["$raw"] if isinstance(snd, dict) and "$raw" in snd else jdump(snd)
                got = s.handle(text)
            else:
                got = pending
                pending = []
            want = st.get("expect", [])
            gi = 0
            for w in want:
                if "$close" in w:
                    if not any(g == w for g in got[gi:]):
                        fails.append("%s/%s step %d: close %s missing" % (row["section"], row["name"], si, w))
                    gi = len(got)
                    continue
                if "$catalog" in w:
                    names = [g.get("t") for g in got[gi:]]
                    if "$catalog" not in [g.get("t", "$catalog") if "$catalog" in g else None for g in got[gi:]] and names[:1] != ["catBegin"]:
                        fails.append("%s/%s step %d: catalog missing" % (row["section"], row["name"], si))
                    gi = len(got)
                    continue
                while gi < len(got) and "$catalog" not in got[gi] and got[gi].get("t") in ("tel", "link") and got[gi].get("t") != w.get("t"):
                    gi += 1
                if gi >= len(got) or not frame_matches(w, got[gi], volatile):
                    fails.append("%s/%s step %d (%s): expected %s got %s" % (
                        row["section"], row["name"], si, tr, jdump(w), jdump(got[gi]) if gi < len(got) else "nothing"))
                    break
                gi += 1
            rest = [g for g in got[gi:] if not ("$catalog" in g) and g.get("t") not in ("tel", "link")]
            if rest:
                fails.append("%s/%s step %d (%s): unexpected frames %s" % (row["section"], row["name"], si, tr, jdump(rest)))
    return fails


# ------------------------------------------------------------------------------ fixture rows

def build_rows():
    rows = []

    def row(section, name, steps, transports=None, opts=None, store=None, neg=False, board=False):
        r = {"section": section, "name": name}
        if board:
            r["board"] = True
        if transports:
            r["transports"] = transports
        if opts:
            r["opts"] = opts
        if store:
            r["store"] = store
        if neg:
            r["neg"] = True
        r["steps"] = steps
        rows.append(r)

    H2 = {"t": "hello", "proto": 2, "id": 1}

    def run(r_opts, r_store, sends, tr="tcp", pre_hello=True):
        """Builds steps from send frames, expectations from the model."""
        dev = Device(r_opts or "", r_store)
        s = Session(dev, tr)
        steps = []
        for snd in sends:
            text = snd["$raw"] if isinstance(snd, dict) and "$raw" in snd else jdump(snd)
            got = s.handle(text)
            steps.append({"send": snd, "expect": got})
        return steps

    def with_hello(sends):
        return [H2] + sends

    def R(section, name, sends, hello=True, **kw):
        sends = with_hello(sends) if hello else sends
        row(section, name, run(kw.get("opts"), kw.get("store"), sends), **kw)

    # greeting
    dev = Device()
    row("greeting", "link_on_accept", [{"expect": [dev.link()]}])

    # legacy_hello
    for nm, snd in (("no_proto", {"t": "hello"}), ("proto_1", {"t": "hello", "proto": 1}),
                    ("with_id", {"t": "hello", "id": 5})):
        R("legacy_hello", nm, [snd], hello=False)
    R("legacy_hello", "list_catalog", [{"t": "list"}], hello=False)

    # legacy_control (no opt-in) and the same after opt-in
    ctl = [("rpm_ok", {"t": "rpm", "v": 2500, "id": 7}), ("rpm_no_id", {"t": "rpm", "v": 900}),
           ("rpm_bad", {"t": "rpm", "id": 8}), ("start", {"t": "start", "id": 9}),
           ("stop", {"t": "stop", "id": 10}), ("invert_1", {"t": "invert", "v": 1, "id": 11}),
           ("invert_0", {"t": "invert", "v": 0}), ("capStart", {"t": "capStart", "revs": 2, "id": 12}),
           ("capStop", {"t": "capStop", "id": 13}),
           ("sweep", {"t": "sweep", "lo": 600, "hi": 6000, "mode": 1, "iv": 2000, "id": 14}),
           ("selBuiltin_bad", {"t": "selBuiltin", "id": 15}), ("selNamed_bad", {"t": "selNamed", "id": 16}),
           ("comp", {"t": "comp", "on": True, "cyl": 4, "thr": 3000, "peak": 100, "dyn": False, "id": 17})]
    badctl = ("rpm_bad", "selBuiltin_bad", "selNamed_bad")
    for nm, snd in ctl:
        R("legacy_control", nm, [snd], hello=False, neg=nm in badctl)
    for nm, snd in ctl[:4]:
        R("legacy_control", "v2_" + nm, [snd], hello=True, neg=nm in badctl)

    # legacy_unsupported
    for i, v in enumerate(UNSUPPORTED_ON_SIM):
        snd = {"t": v, "id": 20 + i}
        if v == "provision":
            snd.update({"ssid": "x", "pass": "yyyyyyyy"})
        if v == "loadDsl":
            snd["src"] = "x"
        if v == "save":
            snd.update({"key": "k", "src": "x"})
        R("legacy_unsupported", v + "_id", [snd], hello=False)
        nid = dict(snd); del nid["id"]
        R("legacy_unsupported", v + "_noid", [nid], hello=False)

    # hello_caps
    R("hello_caps", "default", [], hello=True)
    row("hello_caps", "no_id", run("", None, [{"t": "hello", "proto": 2}]))
    row("hello_caps", "ui_compact", run("--ui-class compact", None, [H2]), opts="--ui-class compact")
    row("hello_caps", "ui_expanded", run("--ui-class expanded", None, [H2]), opts="--ui-class expanded")
    row("hello_caps", "limits_follow_opts", run("--records 3 --max-bytes 4096 --events-max 64", None, [H2]),
        opts="--records 3 --max-bytes 4096 --events-max 64")
    row("hello_caps", "twice", run("", None, [H2, {"t": "hello", "proto": 2, "id": 2}]))

    # hello_version
    for v in (0, 1, 2, 3, 99, "2", 2.5, -1):
        for with_id in (True, False):
            snd = {"t": "hello", "proto": v}
            if with_id:
                snd["id"] = 3
            row("hello_version", "proto_%s_%s" % (jdump(v).replace('"', "s").replace(".", "p").replace("-", "m"), "id" if with_id else "noid"),
                run("", None, [snd]), neg=(v in ("2", 2.5, -1)))
    row("hello_version", "proto1_device", run("--proto1", None, [{"t": "hello", "proto": 2, "id": 3}]), opts="--proto1")
    row("hello_version", "proto1_device_verb_ignored",
        run("--proto1", None, [{"t": "hello", "proto": 2, "id": 3}, {"t": "profile.status", "id": 4}]), opts="--proto1")

    # unknown_verb
    R("unknown_verb", "after_hello_with_id", [{"t": "nonsense", "id": 4}])
    R("unknown_verb", "after_hello_no_id", [{"t": "nonsense"}, {"t": "profile.status", "id": 5}])
    R("unknown_verb", "dotted_unknown", [{"t": "profile.frobnicate", "id": 6}])
    R("unknown_verb", "before_hello_ignored", [{"t": "nonsense", "id": 4}, {"t": "rpm", "v": 1000, "id": 5}], hello=False)
    R("unknown_verb", "v2_verb_before_hello_ignored", [{"t": "profile.status", "id": 4}, {"t": "rpm", "v": 1000, "id": 5}], hello=False)

    # frame_errors
    raws = [("not_json", {"$raw": "this is not json"}), ("array", {"$raw": "[1,2]"}), ("number", {"$raw": "17"}),
            ("no_t", {"$raw": '{"id":3}'}), ("t_not_string", {"$raw": '{"t":5,"id":3}'}),
            ("nested_object", {"$raw": '{"t":"rpm","v":{"a":1},"id":3}'}),
            ("nested_array", {"$raw": '{"t":"rpm","v":[1],"id":3}'}), ("empty_object", {"$raw": "{}"})]
    for nm, snd in raws:
        R("frame_errors", nm, [snd, {"t": "profile.status", "id": 9}], neg=True)
    for nm, snd in raws[:3]:
        R("frame_errors", "before_hello_" + nm, [snd, {"t": "rpm", "v": 1000, "id": 9}], hello=False, neg=True)
    for nm, idv in (("id_string", "7"), ("id_float", 7.5), ("id_negative", -1), ("id_too_big", 2147483648), ("id_bool", True), ("id_null", None)):
        R("frame_errors", nm, [{"t": "profile.status", "id": idv}], neg=True)
    R("frame_errors", "no_id", [{"t": "profile.status"}], neg=True)
    R("frame_errors", "id_zero_ok", [{"t": "profile.status", "id": 0}])
    R("frame_errors", "id_max_ok", [{"t": "profile.status", "id": 2147483647}])

    # put_get
    for nm, rec in GOLD.items():
        R("put_get", nm, [{"t": "profile.put", "rec": b64e(rec), "id": 2},
                          {"t": "profile.get", "key": rm.decode(rec)["key"], "id": 3}])
    R("put_get", "get_missing", [{"t": "profile.get", "key": "nothing_here", "id": 2}])
    R("put_get", "get_bad_key", [{"t": "profile.get", "key": "no good", "id": 2}], neg=True)
    R("put_get", "get_no_key", [{"t": "profile.get", "id": 2}], neg=True)

    # put_replace
    a, b = GOLD["min_record_16"], GOLD["min_symmetric"]
    R("put_replace", "same_key_two_records", [{"t": "profile.put", "rec": b64e(a), "id": 2},
                                               {"t": "profile.put", "rec": b64e(b), "id": 3},
                                               {"t": "profile.get", "key": "a", "id": 4},
                                               {"t": "profile.list", "id": 5}])
    R("put_replace", "same_record_twice", [{"t": "profile.put", "rec": b64e(a), "id": 2},
                                            {"t": "profile.put", "rec": b64e(a), "id": 3},
                                            {"t": "profile.list", "id": 4}])

    # list_paging
    P = "pack_70.sgpk"
    L = lambda **k: dict({"t": "profile.list", "id": 2}, **k)
    for nm, snd in (("default", L()), ("page2", L(**{"from": 32})), ("page3_tail", L(**{"from": 64})),
                    ("max_10", L(max=10)), ("max_clamped", L(max=1000)), ("from_end", L(**{"from": 70})),
                    ("from_past_end", L(**{"from": 500})), ("from_mid_max_1", L(**{"from": 5, "max": 1}))):
        R("list_paging", nm, [snd], store=P)
    R("list_paging", "max_zero", [L(max=0)], store=P, neg=True)
    R("list_paging", "from_negative", [L(**{"from": -1})], store=P, neg=True)
    R("list_paging", "from_text", [L(**{"from": "1"})], store=P, neg=True)
    R("list_paging", "empty_store", [L()])

    # list_escape
    R("list_escape", "quote_backslash_utf8", [L()], store="pack_escape.sgpk")
    R("list_escape", "get_it_back", [L(), {"t": "profile.get", "key": "esc_a", "id": 3}], store="pack_escape.sgpk")

    # delete
    R("delete", "existing", [{"t": "profile.delete", "key": "k000", "id": 2}, {"t": "profile.get", "key": "k000", "id": 3}], store="pack_3.sgpk")
    R("delete", "twice", [{"t": "profile.delete", "key": "k000", "id": 2}, {"t": "profile.delete", "key": "k000", "id": 3}], store="pack_3.sgpk")
    R("delete", "missing", [{"t": "profile.delete", "key": "zzz", "id": 2}], store="pack_3.sgpk")
    R("delete", "bad_key", [{"t": "profile.delete", "key": "", "id": 2}], neg=True)
    R("delete", "playing_profile_unchanged", [{"t": "profile.apply", "key": "k000", "id": 2},
                                              {"t": "profile.delete", "key": "k000", "id": 3},
                                              {"t": "profile.status", "id": 4}], store="pack_3.sgpk")
    R("delete", "list_after", [{"t": "profile.delete", "key": "k001", "id": 2}, L()], store="pack_3.sgpk")

    # apply_scratch
    for nm in ("sixty_minus_two", "odd_seven", "three_channels", "ngc_held_high", "min_record_16"):
        R("apply_scratch", nm, [{"t": "profile.apply", "rec": b64e(GOLD[nm]), "id": 2}, {"t": "profile.list", "id": 3}])
    R("apply_scratch", "bad_base64", [{"t": "profile.apply", "rec": "***", "id": 2}], neg=True)
    R("apply_scratch", "rec_and_key", [{"t": "profile.apply", "rec": b64e(GOLD["odd_seven"]), "key": "odd_seven", "id": 2}], neg=True)
    R("apply_scratch", "neither", [{"t": "profile.apply", "id": 2}], neg=True)
    bad = bytearray(GOLD["odd_seven"]); bad[8] ^= 1
    R("apply_scratch", "bad_crc", [{"t": "profile.apply", "rec": b64e(bytes(bad)), "id": 2}], neg=True)

    # apply_stored
    R("apply_stored", "key", [{"t": "profile.apply", "key": "k001", "id": 2}, {"t": "profile.status", "id": 3}], store="pack_3.sgpk")
    R("apply_stored", "not_found", [{"t": "profile.apply", "key": "nope", "id": 2}], store="pack_3.sgpk")
    R("apply_stored", "bad_key", [{"t": "profile.apply", "key": "a b", "id": 2}], store="pack_3.sgpk", neg=True)

    # status
    R("status", "nothing_applied", [{"t": "profile.status", "id": 2}])
    R("status", "after_scratch", [{"t": "profile.apply", "rec": b64e(GOLD["odd_seven"]), "id": 2}, {"t": "profile.status", "id": 3}])
    R("status", "after_stored", [{"t": "profile.apply", "key": "k002", "id": 2}, {"t": "profile.status", "id": 3}], store="pack_3.sgpk")
    R("status", "copy_survives_replace", [{"t": "profile.put", "rec": b64e(GOLD["min_record_16"]), "id": 2},
                                           {"t": "profile.apply", "key": "a", "id": 3},
                                           {"t": "profile.put", "rec": b64e(GOLD["min_symmetric"]), "id": 4},
                                           {"t": "profile.status", "id": 5}])

    # compile_paging
    S = b64e(GOLD["sixty_minus_two"])
    C = lambda **k: dict({"t": "profile.compile", "rec": S, "id": 2}, **k)
    for nm, snd in (("whole", C()), ("from_100", C(**{"from": 100})), ("max_10", C(max=10)),
                    ("max_clamped", C(max=100000)), ("past_end", C(**{"from": 116})), ("last_one", C(**{"from": 115, "max": 4}))):
        R("compile_paging", nm, [snd])
    R("compile_paging", "stored_key", [{"t": "profile.put", "rec": S, "id": 2}, {"t": "profile.compile", "key": "sixty_minus_two", "max": 5, "id": 3}])
    R("compile_paging", "both_rec_and_key", [dict(C(), key="x")], neg=True)
    R("compile_paging", "three_channel_pages", [{"t": "profile.compile", "rec": b64e(GOLD["three_channels"]), "max": 100, "id": 2},
                                                {"t": "profile.compile", "rec": b64e(GOLD["three_channels"]), "from": 100, "max": 100, "id": 3},
                                                {"t": "profile.compile", "rec": b64e(GOLD["three_channels"]), "from": 200, "max": 100, "id": 4}])

    # compile_builtin_parity
    R("compile_builtin_parity", "sixty_minus_two_whole", [C(max=256)])
    R("compile_builtin_parity", "sixty_minus_two_two_pages", [C(max=100), C(**{"from": 100, "max": 100})])

    # phase
    O = {"t": "profile.apply", "rec": b64e(GOLD["three_channels"]), "id": 2}
    P_ = lambda ch, u, i=3: {"t": "phase.set", "ch": ch, "units": u, "id": i}
    R("phase", "absolute", [O, P_(0, 1000), {"t": "profile.status", "id": 4}])
    R("phase", "repeated_same_state", [O, P_(0, 1000), P_(0, 1000, 4), {"t": "profile.status", "id": 5}])
    R("phase", "wrap_max", [O, P_(1, 65535)])
    R("phase", "zero", [O, P_(2, 0)])
    R("phase", "all_channels", [O, P_(0, 100), P_(1, 200, 4), P_(2, 300, 5), {"t": "profile.status", "id": 6}])
    R("phase", "no_profile", [P_(0, 10)])
    R("phase", "bad_channel", [O, P_(3, 10)], neg=True)
    R("phase", "units_out_of_range", [O, P_(0, 65536)], neg=True)
    R("phase", "units_negative", [O, P_(0, -1)], neg=True)
    R("phase", "absent_channel", [{"t": "profile.apply", "rec": b64e(GOLD["odd_seven"]), "id": 2}, P_(1, 10)], neg=True)
    R("phase", "reapply_restores_record_phase", [O, P_(0, 1000), O, {"t": "profile.status", "id": 5}])
    R("phase", "compile_reflects_phase", [O, P_(0, 1000), {"t": "profile.compile", "rec": b64e(GOLD["three_channels"]), "max": 3, "id": 4}])

    # too_many_events
    E64 = "--events-max 64"
    R("too_many_events", "apply", [{"t": "profile.apply", "rec": S, "id": 2}], opts=E64)
    R("too_many_events", "compile", [C()], opts=E64)
    R("too_many_events", "small_still_ok", [{"t": "profile.apply", "rec": b64e(GOLD["min_symmetric"]), "id": 2}], opts=E64)
    R("too_many_events", "applied_unchanged", [{"t": "profile.apply", "rec": b64e(GOLD["min_symmetric"]), "id": 2},
                                               {"t": "profile.apply", "rec": S, "id": 3}, {"t": "profile.status", "id": 4}], opts=E64)

    # errors: one row per code a host device can produce without a control channel
    R("errors", "BAD_FRAME", [{"$raw": "{{"}], neg=True)
    R("errors", "UNKNOWN_VERB", [{"t": "zzz", "id": 5}])
    R("errors", "BAD_ARGS", [{"t": "profile.get", "id": 5}], neg=True)
    R("errors", "BAD_BASE64", [{"t": "profile.put", "rec": "@@@@", "id": 5}], neg=True)
    R("errors", "BAD_RECORD", [{"t": "profile.put", "rec": b64e(bytes(bad)), "id": 5}], neg=True)
    R("errors", "TOO_LARGE", [{"t": "profile.put", "rec": b64e(b"\0" * 1248), "id": 5}], neg=True)
    R("errors", "BAD_KEY", [{"t": "profile.get", "key": "bad key!", "id": 5}], neg=True)
    R("errors", "NOT_FOUND", [{"t": "profile.get", "key": "none", "id": 5}])
    R("errors", "STORE_FULL_records", [{"t": "profile.put", "rec": b64e(mkrec("n%d" % i)), "id": 10 + i} for i in range(5)], opts="--records 3")
    R("errors", "STORE_FULL_bytes", [{"t": "profile.put", "rec": b64e(mkrec("b%d" % i)), "id": 10 + i} for i in range(8)], opts="--max-bytes 200")
    R("errors", "STORE_FULL_replace_allowed", [{"t": "profile.put", "rec": b64e(mkrec("n%d" % (i % 3), teeth=2 + i)), "id": 10 + i} for i in range(6)], opts="--records 3")
    R("errors", "NO_PROFILE", [{"t": "phase.set", "ch": 0, "units": 1, "id": 5}])
    R("errors", "TOO_MANY_EVENTS", [{"t": "profile.apply", "rec": S, "id": 5}], opts=E64)
    R("errors", "BAD_KEY_from_record", [{"t": "profile.put", "rec": b64e(rm.recrc(bytearray(GOLD["min_record_16"][:6] + b"!" + GOLD["min_record_16"][7:-4]))), "id": 5}], neg=True)

    # limits
    pad = lambda n: {"t": "profile.status", "id": 3, "pad": ""}
    def sized(n):
        base = {"t": "profile.status", "id": 3, "pad": ""}
        extra = n - len(jdump(base).encode())
        base["pad"] = "x" * extra
        assert len(jdump(base).encode()) == n
        return base
    for tr, big in (("tcp", jdump(sized(2049))), ("ws", jdump(sized(2049)))):
        pass
    for tr in ("tcp", "ws"):
        row("limits", "line_max_%s" % tr, run("", None, [H2, sized(2048)], tr), transports=[tr])
    row("limits", "line_over_tcp", run("", None, [H2, {"$raw": jdump(sized(2049))}, {"t": "profile.status", "id": 4}], "tcp"), transports=["tcp"], neg=True)
    row("limits", "line_over_ws", run("", None, [H2, {"$raw": jdump(sized(2049))}], "ws"), transports=["ws"], neg=True)
    row("limits", "line_over_before_hello_tcp", run("", None, [{"$raw": jdump(sized(2049))}], "tcp"), transports=["tcp"], neg=True)
    junk = b"\x01" + b"\0" * 1246
    R("limits", "record_1247_boundary", [{"t": "profile.put", "rec": b64e(junk), "id": 2}], neg=True)
    R("limits", "record_1248_too_large", [{"t": "profile.put", "rec": b64e(junk + b"\0"), "id": 2}], neg=True)
    R("limits", "apply_1248_too_large", [{"t": "profile.apply", "rec": b64e(junk + b"\0"), "id": 2}], neg=True)
    R("limits", "record_15_too_short", [{"t": "profile.put", "rec": b64e(GOLD["min_record_16"][:15]), "id": 2}], neg=True)

    # base64
    g = GOLD["odd_seven"]
    for nm, s in (("whitespace_inside", b64e(g)[:8] + " " + b64e(g)[8:]), ("newline_inside", b64e(g)[:8] + "\n" + b64e(g)[8:]),
                  ("illegal_char", "!" + b64e(g)[1:]), ("url_safe_alphabet", b64e(g).replace("+", "-").replace("/", "_") if ("+" in b64e(g) or "/" in b64e(g)) else b64e(g)[:-1] + "-"),
                  ("missing_padding", b64e(GOLD["min_record_16"]).rstrip("=")), ("extra_padding", b64e(GOLD["min_record_16"]) + "="),
                  ("trailing_space", b64e(g) + " ")):
        R("base64", nm, [{"t": "profile.put", "rec": s, "id": 2}], neg=True)
    R("base64", "empty", [{"t": "profile.put", "rec": "", "id": 2}], neg=True)
    R("base64", "not_a_string", [{"t": "profile.put", "rec": 5, "id": 2}], neg=True)
    seen = set()
    for nm, rec in GOLD.items():
        if len(rec) % 3 not in seen:
            seen.add(len(rec) % 3)
            R("base64", "pad_%d_valid_roundtrip" % (len(rec) % 3), [{"t": "profile.put", "rec": b64e(rec), "id": 2},
                                                                     {"t": "profile.get", "key": rm.decode(rec)["key"], "id": 3}])
    # non-canonical trailing bits: change the last base64 char before padding to a different one
    s = b64e(GOLD["min_record_16"])
    if s.endswith("="):
        alt = s[:-2] + ("B" if s[-2] != "B" else "C") + s[-1]
        R("base64", "noncanonical_trailing_bits", [{"t": "profile.put", "rec": alt, "id": 2}], neg=True)
    # ---- board rows (plan 20 rev 3, D-L24): run against a real board; keys start c20t_; no store, no opts.
    # They avoid anything that depends on what the board holds already (gen, list totals, caps limits).
    def bkey(n):
        return "c20t_" + n

    def brec(n, **k):
        kind = k.pop("kind", "sym")
        if kind == "sym":
            return rm.encode(rm.profile(bkey(n), "board " + n, "",
                                        ckp=rm.channel(rm.MODE_SYM, teeth=k.get("teeth", 4), num=1, den=2, phase=k.get("phase", 0))))
        if kind == "cam":
            return rm.encode(rm.profile(bkey(n), "board " + n, "",
                                        ckp=rm.channel(rm.MODE_SYM, teeth=6, num=1, den=2),
                                        cmp1=rm.channel(rm.MODE_WIN, edges=[0, 32768])))
        if kind == "miss":
            return rm.encode(rm.profile(bkey(n), "board " + n, "",
                                        ckp=rm.channel(rm.MODE_MISS, teeth=60, num=1, den=2, runs=[(rm.RUN_T, 58), (rm.RUN_M, 2)])))
        if kind == "three":
            return rm.encode(rm.profile(bkey(n), "board " + n, "",
                                        ckp=rm.channel(rm.MODE_SYM, teeth=8, num=1, den=2),
                                        cmp1=rm.channel(rm.MODE_WIN, edges=[4096, 20480]),
                                        cmp2=rm.channel(rm.MODE_SYM, teeth=2, num=1, den=2)))
        if kind == "win":
            return rm.encode(rm.profile(bkey(n), "board " + n, "",
                                        ckp=rm.channel(rm.MODE_WIN, edges=[0, 8192, 16384, 49152])))
        raise ValueError(kind)

    def trim(frames):
        out = []
        for f in frames:
            f = dict(f)
            if f.get("t") == "caps":
                f = {k: f[k] for k in ("t", "id", "proto", "proto_min", "proto_max") if k in f}
            if f.get("t") == "ack" and f.get("ok") is True and "gen" in f:
                del f["gen"]
            out.append(f)
        return out

    def B(section, name, sends, neg=False):
        dev = Device("", None, True)
        sess = Session(dev, "tcp")
        steps = []
        first = True
        for snd in [H2, {"t": "stop", "id": 2}] + sends:
            text = snd["$raw"] if isinstance(snd, dict) and "$raw" in snd else jdump(snd)
            steps.append({"send": snd, "expect": trim(sess.handle(text))})
        row(section, "board_" + name, steps, neg=neg, board=True)

    kinds = [("a", dict(kind="sym", teeth=4)), ("b", dict(kind="cam")), ("c", dict(kind="miss")),
             ("d", dict(kind="three")), ("e", dict(kind="sym", teeth=12, phase=8192)), ("f", dict(kind="win"))]
    for n, k in kinds:
        r_ = brec(n, **dict(k)); key = bkey(n); e = b64e(r_)
        B("put_get", "put_get_delete_" + n, [{"t": "profile.put", "rec": e, "id": 3}, {"t": "profile.get", "key": key, "id": 4},
                                              {"t": "profile.delete", "key": key, "id": 5}, {"t": "profile.get", "key": key, "id": 6}])
        B("apply_scratch", "apply_scratch_" + n, [{"t": "profile.apply", "rec": e, "id": 3}, {"t": "profile.status", "id": 4}])
        B("apply_stored", "apply_stored_" + n, [{"t": "profile.put", "rec": e, "id": 3}, {"t": "profile.apply", "key": key, "id": 4},
                                                {"t": "profile.status", "id": 5}, {"t": "profile.delete", "key": key, "id": 6}])
        B("compile_paging", "compile_pages_" + n, [{"t": "profile.compile", "rec": e, "max": 7, "id": 3},
                                                   {"t": "profile.compile", "rec": e, "from": 5, "max": 7, "id": 4},
                                                   {"t": "profile.compile", "rec": e, "from": 100000, "id": 5}])
        B("phase", "phase_absolute_" + n, [{"t": "profile.apply", "rec": e, "id": 3}, P_(0, 8192, 4), P_(0, 8192, 5),
                                           {"t": "profile.status", "id": 6}, P_(0, 0, 7)])
    ra, ea = brec("a", kind="sym", teeth=4), b64e(brec("a", kind="sym", teeth=4))
    rb = b64e(brec("a", kind="sym", teeth=6))
    B("put_replace", "replace", [{"t": "profile.put", "rec": ea, "id": 3}, {"t": "profile.put", "rec": rb, "id": 4},
                                 {"t": "profile.get", "key": bkey("a"), "id": 5}, {"t": "profile.delete", "key": bkey("a"), "id": 6}])
    B("delete", "delete_twice", [{"t": "profile.put", "rec": ea, "id": 3}, {"t": "profile.delete", "key": bkey("a"), "id": 4},
                                 {"t": "profile.delete", "key": bkey("a"), "id": 5}])
    B("delete", "delete_missing", [{"t": "profile.delete", "key": bkey("nothing"), "id": 3}])
    B("delete", "delete_bad_key", [{"t": "profile.delete", "key": "", "id": 3}], neg=True)
    B("put_get", "get_missing", [{"t": "profile.get", "key": bkey("nothing"), "id": 3}])
    B("put_get", "get_bad_key", [{"t": "profile.get", "key": "c20t bad key", "id": 3}], neg=True)
    B("apply_stored", "apply_missing_key", [{"t": "profile.apply", "key": bkey("nothing"), "id": 3}])
    B("status", "status_after_failed_apply", [{"t": "profile.apply", "rec": ea, "id": 3},
                                              {"t": "profile.apply", "key": bkey("nothing"), "id": 4}, {"t": "profile.status", "id": 5}])
    B("base64", "bad_char", [{"t": "profile.put", "rec": "!" + ea[1:], "id": 3}], neg=True)
    B("base64", "bad_padding", [{"t": "profile.put", "rec": ea.rstrip("=") + "=", "id": 3}], neg=True)
    B("base64", "whitespace", [{"t": "profile.put", "rec": ea[:8] + " " + ea[8:], "id": 3}], neg=True)
    bad2 = bytearray(brec("a", kind="sym", teeth=4)); bad2[8] ^= 1
    B("errors", "bad_record_crc", [{"t": "profile.put", "rec": b64e(bytes(bad2)), "id": 3}], neg=True)
    B("errors", "too_large", [{"t": "profile.put", "rec": b64e(b"\0" * 1248), "id": 3}], neg=True)
    B("limits", "record_1247_boundary", [{"t": "profile.put", "rec": b64e(b"\x01" + b"\0" * 1246), "id": 3}], neg=True)
    B("errors", "player_limit", [{"t": "profile.apply", "rec": b64e(brec("lim", kind="sym", teeth=200)), "id": 3}])
    B("errors", "player_limit_keeps_applied", [{"t": "profile.apply", "rec": ea, "id": 3},
                                               {"t": "profile.apply", "rec": b64e(brec("lim", kind="sym", teeth=200)), "id": 4},
                                               {"t": "profile.status", "id": 5}])
    B("errors", "put_while_running_busy", [{"t": "start", "id": 3}, {"t": "profile.put", "rec": ea, "id": 4}, {"t": "stop", "id": 5}])
    B("errors", "delete_while_running_busy", [{"t": "start", "id": 3}, {"t": "profile.delete", "key": bkey("a"), "id": 4}, {"t": "stop", "id": 5}])
    B("apply_scratch", "apply_while_running_ok", [{"t": "start", "id": 3}, {"t": "profile.apply", "rec": ea, "id": 4},
                                                  {"t": "profile.status", "id": 5}, {"t": "stop", "id": 6}])
    B("errors", "bad_args_no_key", [{"t": "profile.get", "id": 3}], neg=True)
    B("errors", "bad_args_both", [{"t": "profile.apply", "rec": ea, "key": bkey("a"), "id": 3}], neg=True)
    B("errors", "bad_args_neither", [{"t": "profile.compile", "id": 3}], neg=True)
    B("unknown_verb", "unknown_with_id", [{"t": "nonsense", "id": 3}])
    B("unknown_verb", "unknown_no_id", [{"t": "nonsense"}, {"t": "profile.status", "id": 4}])
    B("frame_errors", "raw_not_json", [{"$raw": "this is not json"}, {"t": "profile.status", "id": 4}], neg=True)
    B("frame_errors", "raw_nested", [{"$raw": '{"t":"rpm","v":{"a":1},"id":3}'}, {"t": "profile.status", "id": 4}], neg=True)
    B("frame_errors", "id_missing_v2", [{"t": "profile.status"}], neg=True)
    B("frame_errors", "id_string", [{"t": "profile.status", "id": "7"}], neg=True)
    B("frame_errors", "id_zero", [{"t": "profile.status", "id": 0}])
    for v in (0, 1, 3, 99):
        rows_before = len(rows)
        dev = Device("", None, True)
        sess = Session(dev, "tcp")
        snd = {"t": "hello", "proto": v, "id": 3}
        row("hello_version", "board_proto_%d" % v, [{"send": snd, "expect": trim(sess.handle(jdump(snd)))}], board=True)
    for v in ("2", 2.5, -1):
        dev = Device("", None, True)
        sess = Session(dev, "tcp")
        snd = {"t": "hello", "proto": v, "id": 3}
        row("hello_version", "board_proto_bad_%s" % jdump(v).replace('"', "s").replace(".", "p").replace("-", "m"),
            [{"send": snd, "expect": trim(sess.handle(jdump(snd)))}], neg=True, board=True)
    B("legacy_control", "legacy_rpm_ack", [{"t": "rpm", "v": 1500, "id": 3}])
    B("legacy_unsupported", "comp_unsupported", [{"t": "comp", "on": True, "id": 3}])
    return rows


# ------------------------------------------------------------------------------ pack fixtures

def build_packs():
    files, meta = {}, []

    def prof(i, name=None):
        return mkrec("k%03d" % i, name or "Profile %03d" % i, teeth=2 + (i % 7))

    files["pack_empty.sgpk"] = pack_header()
    files["pack_3.sgpk"] = build_pack([("put", "k%03d" % i, prof(i)) for i in range(3)])
    files["pack_70.sgpk"] = build_pack([("put", "k%03d" % i, prof(i)) for i in range(70)])
    esc = [("put", "esc_a", mkrec("esc_a", 'He said "hi" \\ back', teeth=3)),
           ("put", "esc_b", mkrec("esc_b", "Zündung ✓ 60-2", teeth=4)),
           ("put", "esc_c", mkrec("esc_c", "tab and emoji \U0001F697", teeth=5))]
    files["pack_escape.sgpk"] = build_pack(esc)
    files["pack_replace_delete.sgpk"] = build_pack([
        ("put", "k000", prof(0)), ("put", "k001", prof(1)), ("put", "k000", prof(5)), ("del", "k001"),
        ("put", "k002", prof(2)), ("put", "k003", prof(3))])
    four = [("put", "k%03d" % i, prof(i)) for i in range(4)]
    full4 = build_pack(four)
    files["pack_torn_tail.sgpk"] = full4[:-20]
    damaged = bytearray(full4)
    off2 = 16 + entry_size("k000", prof(0))
    damaged[off2 + 20] ^= 0xFF           # inside the key/record of the second entry
    files["pack_damaged_middle.sgpk"] = bytes(damaged)
    badh = bytearray(full4); badh[14] ^= 0xFF
    files["pack_header_bad_with_data.sgpk"] = bytes(badh)
    files["pack_header_bad_no_data.sgpk"] = pack_header(bad_crc=True) + bytes(range(1, 41))
    files["pack_newer_version.sgpk"] = pack_header(version=2) + full4[16:]
    files["pack_header_cut_5.sgpk"] = pack_header()[:5]
    files["pack_header_bad_only.sgpk"] = pack_header(bad_crc=True)
    for name in sorted(files):
        o = open_pack(files[name])
        meta.append({"file": name, "size": len(files[name]), "sha256_crc32": "%08x" % zlib.crc32(files[name]),
                     "open": o["result"], "records": len(o["live"]), "entries": o["entries"],
                     "keys": sorted(o["live"]), "damaged": o["damaged"], "truncated_at": o["truncated_at"],
                     "rewritten": o["rewritten"]})
    o = open_pack(files["pack_70.sgpk"], idx_cap=50)
    meta.append({"file": "pack_70.sgpk", "idx_cap": 50, "open": o["result"], "records": len(o["live"]),
                 "overflow": o["overflow"], "dropped": o["dropped"]})
    return files, meta


def packs_json(meta):
    return (json.dumps({"format": "siggen.pack_fixtures", "version": 1, "pack_format": "contracts/profile_store/README.md",
                        "packs": meta}, indent=1, ensure_ascii=False) + "\n").encode("utf-8")


def render_fixtures():
    out = {}
    by = {}
    for r in build_rows():
        by.setdefault(r["section"], []).append(r)
    for sec, rs in by.items():
        out[sec + ".ndjson"] = ("\n".join(jdump(r) for r in rs) + "\n").encode("utf-8")
    return out


# ------------------------------------------------------------------------------ anchors

def anchors():
    """Hand-written expectations: if the model drifts from the plan these fail first."""
    bad = []

    def chk(c, m):
        if not c:
            bad.append(m)
    d = Device()
    s = Session(d, "tcp")
    r = s.handle('{"t":"hello","proto":2,"id":1}')
    chk([f["t"] for f in r] == ["caps", "link", "tel"], "hello reply order")
    caps = r[0]
    chk(caps["proto"] == 2 and caps["proto_min"] == 1 and caps["proto_max"] == 2 and caps["id"] == 1, "caps versions")
    chk(caps["max_line"] == 2048 and caps["limits"]["events_max"] == 163840 and caps["limits"]["store_bytes"] == 262144
        and caps["limits"]["store_records"] == 1000 and caps["limits"]["list_page"] == 32, "caps limits")
    chk(len(ERRORS) == 19 and ERRORS[-1] == "PLAYER_LIMIT", "19 error codes")
    chk(MAX_MEMBERS == 16, "framing.max_members is 16")
    fill = "".join(',"m%d":1' % i for i in range(MAX_MEMBERS - 2))   # {"t",14 fillers,...}: 15 members
    s2 = Session(Device(), "tcp")
    s2.handle('{"t":"hello","proto":2,"id":1}')
    r = s2.handle('{"t":"profile.status"' + fill + ',"id":5}')            # the 16th member: read
    chk(len(r) == 1 and r[0].get("id") == 5, "member 16 is read")
    r = s2.handle('{"t":"profile.status"' + fill + ',"x":1,"id":5}')      # the 17th: ignored, so no id
    chk(len(r) == 1 and "id" not in r[0] and r[0].get("code") == "BAD_ARGS", "member 17 is ignored")
    r = s2.handle('{"t":"profile.status"' + fill + ',"x":1,"y":[1]}')     # still checked for nesting
    chk(len(r) == 1 and r[0].get("code") == "BAD_FRAME", "nested value after member 16 is BAD_FRAME")
    rec = GOLD["sixty_minus_two"]
    r = s.handle(jdump({"t": "profile.put", "rec": b64e(rec), "id": 2}))
    chk(r[0]["ok"] and r[0]["key"] == "sixty_minus_two" and r[0]["len"] == len(rec) and r[0]["gen"] == 1, "put reply")
    r = s.handle(jdump({"t": "profile.compile", "key": "sixty_minus_two", "max": 256, "id": 3}))
    be = json.load(open(BUILTIN_EVENTS))
    row60 = [p for p in be["patterns"] if p["name_key"] == "sixty_minus_two"][0]
    chk(r[0]["total"] == row60["event_count"] == 116 and r[0]["n"] == 116 and r[0]["next"] == -1, "60-2 event count")
    chk(base64.b64decode(r[0]["ev"]).hex() == row60["events_hex"], "60-2 events equal builtin_events")
    chk(r[0]["ecrc"] == int(row60["crc32"], 16), "60-2 ecrc equals builtin_events crc32")
    r = s.handle(jdump({"t": "profile.apply", "key": "sixty_minus_two", "id": 4}))
    chk(r[0]["ecrc"] == int(row60["crc32"], 16) and r[0]["cycle_deg"] == 360 and r[0]["events"] == 116, "apply reply")
    r1 = s.handle(jdump({"t": "phase.set", "ch": 0, "units": 4096, "id": 5}))
    r2 = s.handle(jdump({"t": "phase.set", "ch": 0, "units": 4096, "id": 6}))
    chk(r1[0]["ecrc"] == r2[0]["ecrc"] and r1[0]["p0"] == 4096, "phase.set is absolute")
    chk(s.handle(jdump({"t": "nonsense", "id": 7}))[0]["code"] == "UNKNOWN_VERB", "unknown verb")
    chk(b64d("QQ==") == b"A" and b64d("QUI=") == b"AB" and b64d("QUJD") == b"ABC", "base64 vectors")
    for badb in ("QQ", "QQ=", "QR==", "Q Q==", "QQ==\n", "Q-Q=", "QUJD=", ""[:0] + "A"):
        try:
            b64d(badb); chk(False, "base64 accepted " + repr(badb))
        except ValueError:
            pass
    return bad


# ------------------------------------------------------------------------------ main

def emit():
    os.makedirs(FIX, exist_ok=True)
    os.makedirs(PACKS, exist_ok=True)
    files, meta = build_packs()
    for name, data in files.items():
        open(os.path.join(PACKS, name), "wb").write(data)
    open(os.path.join(PACKS, "packs.json"), "wb").write(packs_json(meta))
    for name, data in render_fixtures().items():
        open(os.path.join(FIX, name), "wb").write(data)


def check_fixtures():
    bad = list(anchors())
    want = render_fixtures()
    have = sorted(f for f in os.listdir(FIX) if f.endswith(".ndjson")) if os.path.isdir(FIX) else []
    if have != sorted(want):
        bad.append("fixture files differ: have %s want %s" % (have, sorted(want)))
    for name, data in want.items():
        p = os.path.join(FIX, name)
        if not os.path.exists(p) or open(p, "rb").read() != data:
            bad.append("%s differs from the reference output" % name)
    files, meta = build_packs()
    for name, data in files.items():
        p = os.path.join(PACKS, name)
        if not os.path.exists(p) or open(p, "rb").read() != data:
            bad.append("pack %s differs" % name)
    p = os.path.join(PACKS, "packs.json")
    if not os.path.exists(p) or open(p, "rb").read() != packs_json(meta):
        bad.append("packs.json differs")
    expect_open = {"pack_torn_tail.sgpk": ("Ok", 3, 0, 0), "pack_damaged_middle.sgpk": ("Ok", 3, 1, None),
                   "pack_header_bad_with_data.sgpk": ("Ok", 4, 1, None), "pack_header_bad_no_data.sgpk": ("Damaged", 0, 0, None),
                   "pack_newer_version.sgpk": ("Version", 0, 0, None), "pack_header_cut_5.sgpk": ("Ok", 0, 0, None)}
    for m in meta:
        e = expect_open.get(m["file"])
        if e and "idx_cap" not in m:
            if m["open"] != e[0]:
                bad.append("pack open result %s: %s" % (m["file"], m["open"]))
    vol = load_volatile()
    rows = 0
    for name in sorted(want):
        for line in open(os.path.join(FIX, name), encoding="utf-8"):
            if not line.strip():
                continue
            row = json.loads(line)
            rows += 1
            bad += replay(row, vol)
    for b in bad:
        print("FAIL " + b)
    print("reference: rows=%d failures=%d" % (rows, len(bad)))
    return 1 if bad or rows == 0 else 0


def main(argv):
    if "--emit" in argv:
        emit()
        return 0
    if "--check-fixtures" in argv:
        return check_fixtures()
    sys.stderr.write(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
