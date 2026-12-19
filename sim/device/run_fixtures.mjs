#!/usr/bin/env node
// sim/device/run_fixtures.mjs - the protocol fixtures against a device (cycle 20 gate L4, plan 20 sections 6.7, D-L24).
//
//   run_fixtures.mjs <ws|tcp> --bin <sim_device>      the simulator rows (board rows are skipped); the runner starts the
//                                                     simulator itself with --control, one instance per distinct `opts`
//   run_fixtures.mjs <ws|tcp> --host <ip>             the board rows only, against ws://<ip>:3334/ws and <ip>:3333
//   options: --fixtures <dir>  (default contracts/fixtures/protocol)   --ws-port <n> --tcp-port <n> (board)
//            --verbose        one line per row
//
// Last line: `protocol fixtures: transport=<t> ok=<n> total=<n> failures=<n> device=<sim|board>`; exit 1 on any
// failure or on zero rows. A `tel` or `link` frame that the step does not expect is ignored; where a step expects
// one, the first such frame after the request satisfies it (plan 20 section 6.5, P3).
import fs from "node:fs";
import path from "node:path";
import { spawn } from "node:child_process";
import { fileURLToPath } from "node:url";
import { LinkClient } from "./lib/link_client.mjs";

const HERE = path.dirname(fileURLToPath(import.meta.url));
const REPO = path.resolve(HERE, "../..");

function parseArgs(argv) {
  const a = { transport: null, bin: null, host: null, fixtures: path.join(REPO, "contracts/fixtures/protocol"),
    wsPort: 3334, tcpPort: 3333, verbose: false };
  for (let i = 0; i < argv.length; i++) {
    const k = argv[i];
    if (k === "ws" || k === "tcp") a.transport = k;
    else if (k === "--bin") a.bin = argv[++i];
    else if (k === "--host") a.host = argv[++i];
    else if (k === "--fixtures") a.fixtures = argv[++i];
    else if (k === "--ws-port") a.wsPort = Number(argv[++i]);
    else if (k === "--tcp-port") a.tcpPort = Number(argv[++i]);
    else if (k === "--verbose") a.verbose = true;
    else { console.error("unknown argument " + k); process.exit(2); }
  }
  return a;
}

// ---- matching ---------------------------------------------------------------------------------------------

function kind(v) { return v === null ? "null" : Array.isArray(v) ? "array" : typeof v; }

function equalJ(want, got) {
  if (kind(want) !== kind(got)) return false;
  if (Array.isArray(want)) return want.length === got.length && want.every((w, i) => equalJ(w, got[i]));
  if (want && typeof want === "object") {
    const wk = Object.keys(want), gk = Object.keys(got);
    return wk.length === gk.length && wk.every((k) => k in got && equalJ(want[k], got[k]));
  }
  return want === got;
}

function loadVolatile(protocolFile) {
  const p = JSON.parse(fs.readFileSync(protocolFile, "utf8"));
  const vol = {};
  for (const [name, f] of Object.entries(p.frames || {})) {
    for (const [m, spec] of Object.entries(f.members || {})) if (spec.volatile === true) (vol[name] ||= []).push(m);
  }
  return vol;
}

function frameMatches(want, got, vol) {
  if (want.t !== got.t) return false;
  const v = vol[want.t] || [];
  for (const [k, w] of Object.entries(want)) {
    if (!(k in got)) return false;
    if (v.includes(k) ? kind(w) !== kind(got[k]) : !equalJ(w, got[k])) return false;
  }
  return true;
}

const isLive = (f) => f.t === "tel" || f.t === "link";
const short = (o) => JSON.stringify(o).slice(0, 300);

// Runs the expectations of one step against the frames the client delivers. Returns "" or the reason.
async function checkStep(c, expect, vol, settleMs) {
  for (const w of expect) {
    if ("$close" in w) {
      const code = await c.waitClose(3000);
      if (code !== w.$close) return "expected close " + w.$close + " got " + code;
      continue;
    }
    if ("$catalog" in w) {
      let f = await c.until((x) => x.t === "catBegin", 3000);
      if (!f) return "catalog missing";
      let n = 0;
      for (;;) {
        f = await c.until((x) => x.t === "pat" || x.t === "catEnd", 3000);
        if (!f) return "catEnd missing";
        if (f.t === "catEnd") break;
        ++n;
      }
      continue;
    }
    const f = await c.until((x) => !(isLive(x) && x.t !== w.t), 3000);
    if (!f) return "expected " + short(w) + " got nothing";
    if (!frameMatches(w, f, vol)) return "expected " + short(w) + " got " + short(f);
  }
  // nothing else may follow, except tel and link
  const end = Date.now() + settleMs;
  while (Date.now() < end) {
    const f = await c.next(Math.max(1, end - Date.now()));
    if (f === null) break;
    if (!isLive(f)) return "unexpected frame " + short(f);
  }
  return "";
}

async function runRow(row, tr, ep, vol) {
  const c = new LinkClient(tr, ep.host, tr === "ws" ? ep.wsPort : ep.tcpPort);
  try { await c.connect(); } catch (e) { return "connect: " + e.message; }
  try {
    let si = 0;
    for (const st of row.steps) {
      if ("send" in st) c.send(st.send);
      const why = await checkStep(c, st.expect || [], vol, st.expect && st.expect.length ? 40 : 120);
      if (why) return "step " + si + ": " + why;
      ++si;
    }
    if (c.badText) return "a frame was not JSON";
    return "";
  } finally { c.end(); }
}

// ---- the simulator process ----------------------------------------------------------------------------------

class Sim {
  constructor(bin, opts) { this.bin = bin; this.opts = opts; this.waiting = []; this.buf = ""; }
  start() {
    return new Promise((resolve, reject) => {
      const args = ["--ws", "0", "--tcp", "0", "--control", ...this.opts.split(/\s+/).filter(Boolean)];
      this.p = spawn(this.bin, args, { stdio: ["pipe", "pipe", "pipe"] });
      this.err = "";
      this.p.stderr.on("data", (d) => { this.err += d; });
      this.p.on("exit", (code, sig) => { this.exited = true; for (const w of this.waiting.splice(0)) w("exited " + (code ?? sig)); });
      this.p.stdout.on("data", (d) => {
        this.buf += d;
        let nl;
        while ((nl = this.buf.indexOf("\n")) >= 0) {
          const line = this.buf.slice(0, nl);
          this.buf = this.buf.slice(nl + 1);
          const m = /^SIMDEV ws=(\d+) tcp=(\d+) pid=(\d+)$/.exec(line);
          if (m) { this.wsPort = Number(m[1]); this.tcpPort = Number(m[2]); resolve(); }
          else if (line.startsWith("CTL ")) { const w = this.waiting.shift(); if (w) w(line); }
        }
      });
      setTimeout(() => reject(new Error("simulator did not start: " + this.err.slice(0, 300))), 8000);
    });
  }
  control(cmd) {
    return new Promise((resolve) => {
      const t = setTimeout(() => resolve("CTL error timeout"), 8000);
      this.waiting.push((l) => { clearTimeout(t); resolve(l); });
      this.p.stdin.write(cmd + "\n");
    });
  }
  async stop() {
    if (this.exited) return;
    this.p.kill("SIGTERM");
    await new Promise((res) => { this.p.on("exit", res); setTimeout(res, 3000); });
  }
}

// ---- main ---------------------------------------------------------------------------------------------------

async function main() {
  const a = parseArgs(process.argv.slice(2));
  if (!a.transport || (!a.bin && !a.host) || (a.bin && a.host)) {
    console.error("usage: run_fixtures.mjs <ws|tcp> (--bin <sim_device> | --host <ip>) [--fixtures <dir>] [--verbose]");
    process.exit(2);
  }
  const board = !!a.host;
  const vol = loadVolatile(path.join(REPO, "contracts/protocol.json"));
  const rows = [];
  for (const f of fs.readdirSync(a.fixtures).filter((x) => x.endsWith(".ndjson")).sort()) {
    for (const line of fs.readFileSync(path.join(a.fixtures, f), "utf8").split("\n")) {
      if (!line.trim()) continue;
      const r = JSON.parse(line);
      if (!(r.transports || ["tcp", "ws"]).includes(a.transport)) continue;
      if ((r.board === true) !== board) continue;
      rows.push(r);
    }
  }
  let ok = 0, failures = 0;
  const fail = (r, why) => { ++failures; console.log("FAIL " + r.section + "/" + r.name + " [" + a.transport + "] " + why); };

  if (board) {
    for (const r of rows) {
      const why = await runRow(r, a.transport, { host: a.host, wsPort: a.wsPort, tcpPort: a.tcpPort }, vol);
      if (why) fail(r, why); else { ++ok; if (a.verbose) console.log("ok " + r.section + "/" + r.name); }
    }
  } else {
    const groups = new Map();
    for (const r of rows) { const k = r.opts || ""; if (!groups.has(k)) groups.set(k, []); groups.get(k).push(r); }
    for (const [opts, list] of groups) {
      const sim = new Sim(path.resolve(a.bin), opts);
      try { await sim.start(); } catch (e) { for (const r of list) fail(r, e.message); continue; }
      for (const r of list) {
        let cmd = "reset";
        if (r.store) cmd = "load " + path.join(REPO, "contracts/fixtures/profile_store", r.store);
        const res = await sim.control(cmd);
        if (res !== "CTL ok") { fail(r, "control " + cmd + ": " + res); continue; }
        const why = await runRow(r, a.transport, { host: "127.0.0.1", wsPort: sim.wsPort, tcpPort: sim.tcpPort }, vol);
        if (why) fail(r, why); else { ++ok; if (a.verbose) console.log("ok " + r.section + "/" + r.name); }
        if (sim.exited) { fail(r, "the simulator exited: " + sim.err.slice(0, 400)); break; }
      }
      await sim.stop();
      if (/ERROR: AddressSanitizer|runtime error/.test(sim.err)) { ++failures; console.log("FAIL sanitizer report from the simulator: " + sim.err.slice(0, 600)); }
    }
  }
  const total = rows.length;
  if (total === 0) failures = failures || 1;
  console.log("protocol fixtures: transport=" + a.transport + " ok=" + ok + " total=" + total + " failures=" + failures +
    " device=" + (board ? "board" : "sim"));
  process.exit(failures > 0 ? 1 : 0);
}

main().catch((e) => { console.error(e); console.log("protocol fixtures: transport=? ok=0 total=0 failures=1 device=?"); process.exit(1); });
