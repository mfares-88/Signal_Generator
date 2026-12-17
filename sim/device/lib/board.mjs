// sim/device/lib/board.mjs - what the bench tools share (cycle 20 gate L4, plan 20 section 20.4): a request/ack session
// over the link client, paging through the library, the test-record prefixes. Tool code: it may open sockets.
import { LinkClient } from "./link_client.mjs";

export const PREFIXES = ["c20t_", "c20f_"];           // the only keys a bench tool may create or delete (K16)

export function parseToolArgs(argv, defaults = {}) {
  const a = { host: null, transport: "ws", wsPort: 3334, tcpPort: 3333, ...defaults, rest: [] };
  for (let i = 0; i < argv.length; i++) {
    const k = argv[i];
    if (k === "--host") a.host = argv[++i];
    else if (k === "--transport") a.transport = argv[++i];
    else if (k === "--ws-port") a.wsPort = Number(argv[++i]);
    else if (k === "--tcp-port") a.tcpPort = Number(argv[++i]);
    else if (k.startsWith("--")) { const v = argv[i + 1] !== undefined && !argv[i + 1].startsWith("--") ? argv[++i] : "true"; a[k.slice(2).replace(/-([a-z])/g, (_, c) => c.toUpperCase())] = v; }
    else a.rest.push(k);
  }
  return a;
}

export function need(cond, usage) { if (!cond) { console.error(usage); process.exit(2); } }

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
export { sleep };

export class Session {
  constructor(client) { this.c = client; this.id = 1; this.caps = null; }

  static async open(host, a, tries = 1, gapMs = 500) {
    let last = null;
    for (let i = 0; i < tries; i++) {
      const c = new LinkClient(a.transport, host, a.transport === "ws" ? a.wsPort : a.tcpPort);
      try {
        await c.connect();
        const s = new Session(c);
        await s.hello();
        return s;
      } catch (e) { last = e; c.end(); await sleep(gapMs); }
    }
    throw last || new Error("cannot connect");
  }

  async hello() {
    this.c.send({ t: "hello", proto: 2, id: this.id });
    const caps = await this.c.until((f) => f.t === "caps", 4000);
    if (!caps) throw new Error("no caps (not a protocol-2 device)");
    this.caps = caps;
    return caps;
  }

  // One request; resolves with the closing ack, or null on timeout. Rows (`prof`) go to `rows`.
  async request(frame, ms = 8000, rows = null) {
    const id = ++this.id;
    this.c.send({ ...frame, id });
    const end = Date.now() + ms;
    for (;;) {
      const f = await this.c.next(Math.max(1, end - Date.now()));
      if (f === null) return null;
      if (f.t === "prof" && rows && f.id === id) rows.push(f);
      else if (f.t === "ack" && f.id === id) return f;
      if (Date.now() >= end) return null;
    }
  }

  async put(rec64) { return this.request({ t: "profile.put", rec: rec64 }); }
  async del(key) { return this.request({ t: "profile.delete", key }); }

  // Every row of the library (paged).
  async listAll() {
    const all = [];
    let from = 0;
    for (;;) {
      const rows = [];
      const ack = await this.request({ t: "profile.list", from }, 8000, rows);
      if (!ack || ack.ok !== true) throw new Error("profile.list failed: " + JSON.stringify(ack));
      all.push(...rows);
      if (ack.next < 0 || rows.length === 0) return { rows: all, total: ack.total, gen: ack.gen };
      from = ack.next;
    }
  }

  end() { this.c.end(); }
}

export const hasPrefix = (key) => PREFIXES.some((p) => key.startsWith(p));
export function p95(xs) { if (!xs.length) return 0; const s = [...xs].sort((a, b) => a - b); return s[Math.min(s.length - 1, Math.ceil(0.95 * s.length) - 1)]; }
export const kv = (o) => Object.entries(o).map(([k, v]) => k + "=" + v).join(" ");
