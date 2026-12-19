// sim/device/lib/link_client.mjs - a link client for the runners and the bench tools (cycle 20 gate L4).
// Two transports behind one interface: TCP lines and a hand-made RFC 6455 client (so that a test can send
// an over-long message and read the close code). Frames that arrive are queued; `next()` waits for one.
// This is tool code, not a Studio spec: raw sockets are allowed here (plan 20 section 6.7).
import net from "node:net";
import crypto from "node:crypto";

export class LinkClient {
  constructor(transport, host, port, opts = {}) {
    this.transport = transport;
    this.host = host;
    this.port = port;
    this.origin = opts.origin ?? null;
    this.queue = [];          // parsed frames not yet taken
    this.waiters = [];
    this.closeCode = null;    // WebSocket: the code of a close frame that arrived
    this.closed = false;
    this.rx = Buffer.alloc(0);
    this.head = null;         // WebSocket: the HTTP reply head until the 101
    this.status = null;
    this.badText = 0;
  }

  connect() {
    return new Promise((resolve, reject) => {
      this.sock = net.connect(this.port, this.host);
      this.sock.setNoDelay(true);
      this.sock.on("error", (e) => { this.closed = true; this.wake(); if (!this._up) reject(e); });
      this.sock.on("close", () => { this.closed = true; this.wake(); });
      this.sock.on("data", (d) => this.onData(d));
      this.sock.on("connect", () => {
        if (this.transport === "tcp") { this._up = true; resolve(); return; }
        const key = crypto.randomBytes(16).toString("base64");
        this._ready = () => { this._up = true; resolve(); };
        this._fail = (code) => { this._up = true; reject(new Error("handshake " + code)); };
        this.sock.write("GET /ws HTTP/1.1\r\nHost: " + this.host + ":" + this.port + "\r\nUpgrade: websocket\r\n" +
          "Connection: Upgrade\r\nSec-WebSocket-Key: " + key + "\r\nSec-WebSocket-Version: 13\r\n" +
          (this.origin ? "Origin: " + this.origin + "\r\n" : "") + "\r\n");
      });
    });
  }

  onData(d) {
    this.rx = Buffer.concat([this.rx, d]);
    if (this.transport === "tcp") {
      let nl;
      while ((nl = this.rx.indexOf(10)) >= 0) {
        const line = this.rx.subarray(0, nl).toString("utf8").replace(/\r$/, "");
        this.rx = this.rx.subarray(nl + 1);
        if (line.length) this.push(line);
      }
      return;
    }
    if (this.head === null) {
      const e = this.rx.indexOf("\r\n\r\n");
      if (e < 0) return;
      this.head = this.rx.subarray(0, e).toString("latin1");
      this.rx = this.rx.subarray(e + 4);
      const m = /^HTTP\/1\.[01] (\d{3})/.exec(this.head);
      this.status = m ? Number(m[1]) : 0;
      if (this.status === 101) this._ready(); else this._fail(this.status);
    }
    for (;;) {
      if (this.rx.length < 2) return;
      const op = this.rx[0] & 15;
      let len = this.rx[1] & 127, at = 2;
      if (len === 126) { if (this.rx.length < 4) return; len = this.rx.readUInt16BE(2); at = 4; }
      else if (len === 127) { if (this.rx.length < 10) return; len = Number(this.rx.readBigUInt64BE(2)); at = 10; }
      if (this.rx.length < at + len) return;
      const payload = this.rx.subarray(at, at + len);
      this.rx = this.rx.subarray(at + len);
      if (op === 1) { for (const l of payload.toString("utf8").split("\n")) if (l.length) this.push(l); }
      else if (op === 8) { this.closeCode = payload.length >= 2 ? payload.readUInt16BE(0) : 1005; this.wake(); }
      else if (op === 9) this.wsFrame(10, payload);
    }
  }

  push(line) {
    try { this.queue.push(JSON.parse(line)); } catch { ++this.badText; this.queue.push({ $unparsed: line }); }
    this.wake();
  }

  wake() { const w = this.waiters; this.waiters = []; for (const f of w) f(); }

  wsFrame(op, payload) {
    const mask = crypto.randomBytes(4);
    let h;
    const n = payload.length;
    if (n < 126) h = Buffer.from([0x80 | op, 0x80 | n]);
    else if (n < 65536) { h = Buffer.alloc(4); h[0] = 0x80 | op; h[1] = 0x80 | 126; h.writeUInt16BE(n, 2); }
    else { h = Buffer.alloc(10); h[0] = 0x80 | op; h[1] = 0x80 | 127; h.writeBigUInt64BE(BigInt(n), 2); }
    const body = Buffer.from(payload);
    for (let i = 0; i < n; i++) body[i] ^= mask[i & 3];
    this.sock.write(Buffer.concat([h, mask, body]));
  }

  // Sends an object, or the text of {$raw: "..."}.
  send(frameOrRaw) {
    const text = frameOrRaw && typeof frameOrRaw === "object" && "$raw" in frameOrRaw ? frameOrRaw.$raw : JSON.stringify(frameOrRaw);
    if (this.transport === "tcp") this.sock.write(text + "\n");
    else this.wsFrame(1, Buffer.from(text, "utf8"));
  }

  // The next frame, or null after `ms` milliseconds of nothing.
  async next(ms) {
    const end = Date.now() + ms;
    for (;;) {
      if (this.queue.length) return this.queue.shift();
      const left = end - Date.now();
      if (left <= 0 || this.closed) return null;
      await new Promise((res) => { const t = setTimeout(res, left); this.waiters.push(() => { clearTimeout(t); res(); }); });
    }
  }

  // Waits for a frame that `pred` accepts; others are dropped. null on timeout.
  async until(pred, ms) {
    const end = Date.now() + ms;
    for (;;) {
      const f = await this.next(Math.max(1, end - Date.now()));
      if (f === null) return null;
      if (pred(f)) return f;
      if (Date.now() >= end) return null;
    }
  }

  async waitClose(ms) {
    const end = Date.now() + ms;
    while (this.closeCode === null && !this.closed && Date.now() < end) {
      await new Promise((res) => { const t = setTimeout(res, Math.max(1, end - Date.now())); this.waiters.push(() => { clearTimeout(t); res(); }); });
    }
    return this.closeCode;
  }

  end() { try { this.sock.destroy(); } catch { /* already gone */ } }
}
