// Device link: one WebSocket, request/reply by `id` (plan 20, section 6.8).
// States: idle | connecting | proto1 | ready | lost.
// No automatic retry and no automatic write after a reconnect (P6): connect() is only ever called by
// the page's own CONNECT action, and a request is sent only when its caller asks.

export const REQUEST_TIMEOUT_MS = 3000;
export const CAPS_TIMEOUT_MS = 1500;          // protocol.json limits.line_timeout_caps_ms

export class LinkError extends Error {
  constructor(code, text, verb, status) {
    super(text);
    this.code = code;       // a protocol error code, or TIMEOUT, LOST, NOT_READY
    this.verb = verb;
    this.status = status;   // the device's sig::Status name when it sent one
  }
}

export function describeError(e) {
  if (!(e instanceof LinkError)) return String(e && e.message ? e.message : e);
  const st = e.status ? `, ${e.status}` : "";
  return `${e.verb ? `${e.verb}: ` : ""}${e.code}${e.message && e.message !== e.code ? ` (${e.message}${st})` : ""}`;
}

export class Link {
  // hooks: onState(state, why), onFrame(frame) for frames that are not a reply (link, tel, ...)
  constructor(hooks = {}) {
    this.hooks = hooks;
    this.state = "idle";
    this.caps = null;
    this.lastLink = null;
    this.ws = null;
    this.nextId = 0;
    this.pending = new Map();   // id -> { verb, resolve, reject, timer, rows }
    this.capsTimer = null;
    this.wantClose = false;
  }

  setState(s, why = "") {
    this.state = s;
    if (this.hooks.onState) this.hooks.onState(s, why);
  }

  // Resolves when the device answered hello (ready) or stayed silent for 1,500 ms (proto1).
  connect(url) {
    if (this.state !== "idle" && this.state !== "lost") {
      return Promise.reject(new LinkError("NOT_READY", `cannot connect while ${this.state}`, "connect"));
    }
    this.caps = null;
    this.lastLink = null;
    this.wantClose = false;
    this.setState("connecting");
    return new Promise((resolve, reject) => {
      let ws;
      try {
        ws = new WebSocket(url);
      } catch (e) {
        this.setState("lost", "bad url");
        reject(new LinkError("LOST", `bad address: ${e.message}`, "connect"));
        return;
      }
      this.ws = ws;
      let settled = false;
      const done = (fn, v) => { if (!settled) { settled = true; fn(v); } };
      this._resolveConnect = () => done(resolve);
      ws.onopen = () => {
        const id = ++this.nextId;
        this.helloId = id;
        ws.send(JSON.stringify({ t: "hello", proto: 2, id }));
        this.capsTimer = setTimeout(() => {
          this.capsTimer = null;
          if (this.state === "connecting") { this.setState("proto1"); done(resolve); }
        }, CAPS_TIMEOUT_MS);
      };
      ws.onmessage = (ev) => this.onMessage(ev.data);
      ws.onerror = () => { /* the close event follows and carries the state change */ };
      ws.onclose = () => {
        if (this.ws !== ws) return;
        this.ws = null;
        clearTimeout(this.capsTimer);
        this.capsTimer = null;
        const wasUp = this.state === "ready" || this.state === "proto1";
        if (this.wantClose) {
          this.failAll("LOST", "link closed");
          this.setState("idle");
          done(reject, new LinkError("LOST", "link closed", "connect"));
        } else {
          this.failAll("LOST", "connection lost");
          this.setState("lost", wasUp ? "connection lost" : "connect failed");
          done(reject, new LinkError("LOST", wasUp ? "connection lost" : "cannot connect", "connect"));
        }
      };
    });
  }

  close() {
    if (!this.ws) { if (this.state !== "idle") this.setState("idle"); return; }
    this.wantClose = true;
    try { this.ws.close(1000); } catch { /* already closing */ }
  }

  failAll(code, text) {
    const all = [...this.pending.values()];
    this.pending.clear();
    for (const p of all) {
      clearTimeout(p.timer);
      p.reject(new LinkError(code, text, p.verb));
    }
  }

  onMessage(data) {
    if (typeof data !== "string") return;
    for (const line of data.split("\n")) {
      if (line.length === 0) continue;
      let f;
      try { f = JSON.parse(line); } catch { continue; }
      if (f === null || typeof f !== "object" || typeof f.t !== "string") continue;
      this.onFrame(f);
    }
  }

  onFrame(f) {
    if (f.t === "caps") {
      if (this.state !== "connecting") return;
      clearTimeout(this.capsTimer);
      this.capsTimer = null;
      this.caps = f;
      this.setState("ready");
      if (this._resolveConnect) this._resolveConnect();
      return;
    }
    if (f.t === "link") this.lastLink = f;
    if (f.t === "prof" && Number.isInteger(f.id)) {
      const p = this.pending.get(f.id);
      if (p && p.rows) p.rows.push(f);
      return;
    }
    if (f.t === "ack") {
      if (!Number.isInteger(f.id)) {
        // An ack without an id and with a BAD_* code fails every pending request with that code.
        if (f.ok === false && typeof f.code === "string" && f.code.startsWith("BAD_")) {
          this.failAll(f.code, f.err || f.code);
        }
        return;
      }
      const p = this.pending.get(f.id);
      if (!p) return;       // late reply of a timed-out request
      this.pending.delete(f.id);
      clearTimeout(p.timer);
      if (f.ok === true) { p.resolve(p.rows ? { ack: f, rows: p.rows } : f); return; }
      p.reject(new LinkError(typeof f.code === "string" ? f.code : "ERROR", f.err || "refused", p.verb, f.status));
      return;
    }
    if (this.hooks.onFrame) this.hooks.onFrame(f);
  }

  // One protocol-2 request. Resolves with the ack (or {ack, rows} when `withRows`); rejects with a
  // LinkError on an error ack, on the 3 s timeout, or when the link is lost first.
  request(frame, withRows = false) {
    if (this.state !== "ready" || !this.ws) {
      return Promise.reject(new LinkError("NOT_READY", `link is ${this.state}`, frame.t));
    }
    const id = ++this.nextId;
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.pending.delete(id);
        reject(new LinkError("TIMEOUT", `no reply within ${REQUEST_TIMEOUT_MS} ms`, frame.t));
      }, REQUEST_TIMEOUT_MS);
      this.pending.set(id, { verb: frame.t, resolve, reject, timer, rows: withRows ? [] : null });
      this.ws.send(JSON.stringify({ ...frame, id }));
    });
  }
}

// base64 of bytes and back (RFC 4648, padded, no line breaks): plain browser functions, no profile logic.
export function b64encode(bytes) {
  let s = "";
  for (let i = 0; i < bytes.length; i += 0x8000) s += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
  return btoa(s);
}

export function b64decode(text) {
  const s = atob(text);
  const out = new Uint8Array(s.length);
  for (let i = 0; i < s.length; i++) out[i] = s.charCodeAt(i);
  return out;
}
