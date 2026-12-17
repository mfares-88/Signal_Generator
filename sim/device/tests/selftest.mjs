#!/usr/bin/env node
// sim/device/tests/selftest.mjs - tests of the simulator and of its runner (cycle 20 gate L4).
//   node sim/device/tests/selftest.mjs [--bin <sim_device>]
// The runner must fail when it should (a wrong expectation, an unexpected frame, no rows); the control channel,
// the coverage rule of plan 20 section 6.7 and --proto1 must behave as written. Last line:
//   selftest ok=<n> failed=<n>
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { spawn, spawnSync } from "node:child_process";
import { fileURLToPath } from "node:url";
import { LinkClient } from "../lib/link_client.mjs";

const HERE = path.dirname(fileURLToPath(import.meta.url));
const REPO = path.resolve(HERE, "../../..");
const argv = process.argv.slice(2);
const bin = path.resolve(argv.includes("--bin") ? argv[argv.indexOf("--bin") + 1] : path.join(REPO, "sim/device/build/sim_device"));
const runner = path.join(REPO, "sim/device/run_fixtures.mjs");
const work = fs.mkdtempSync(path.join(process.env.SIMDEV_TMP || os.tmpdir(), "simdev-selftest-"));

let ok = 0, failed = 0;
function check(name, cond, detail = "") {
  if (cond) { ++ok; } else { ++failed; console.log("FAIL " + name + (detail ? ": " + detail : "")); }
}

// ---- the runner ------------------------------------------------------------------------------------------------
const HELLO = { t: "hello", proto: 2, id: 1 };
function fixtureDir(name, rows) {
  const d = path.join(work, name);
  fs.mkdirSync(d, { recursive: true });
  fs.writeFileSync(path.join(d, "x.ndjson"), rows.map((r) => JSON.stringify(r)).join("\n") + "\n");
  return d;
}
function run(dir, tr) {
  const r = spawnSync("node", [runner, tr, "--bin", bin, "--fixtures", dir], { encoding: "utf8" });
  const last = r.stdout.trim().split("\n").pop();
  return { code: r.status, last, out: r.stdout };
}
const goodRow = { section: "x", name: "status", steps: [{ send: { t: "profile.status", id: 2 }, expect: [] }] };

{
  const d = fixtureDir("good", [{ section: "x", name: "good", steps: [
    { send: HELLO, expect: [{ t: "caps", id: 1, proto: 2 }] },
    { send: { t: "profile.status", id: 2 }, expect: [{ t: "ack", id: 2, ok: true, applied: false }] }] }]);
  for (const tr of ["ws", "tcp"]) { const r = run(d, tr); check("runner passes a correct row " + tr, r.code === 0 && /ok=1 total=1 failures=0/.test(r.last), r.out); }
}
{
  const d = fixtureDir("wrong", [{ section: "x", name: "wrong", steps: [
    { send: HELLO, expect: [{ t: "caps", id: 1, proto: 3 }] }] }]);
  const r = run(d, "ws");
  check("runner fails a wrong expectation", r.code === 1 && /ok=0 total=1 failures=1/.test(r.last), r.out);
}
{
  const d = fixtureDir("extra", [{ section: "x", name: "extra", steps: [
    { send: HELLO, expect: [{ t: "caps", id: 1, proto: 2 }] },
    { send: { t: "profile.status", id: 2 }, expect: [] }] }]);
  const r = run(d, "tcp");
  check("runner fails an unexpected frame", r.code === 1 && /failures=1/.test(r.last) && /unexpected frame/.test(r.out), r.out);
}
{
  const d = fixtureDir("missing", [{ section: "x", name: "missing", steps: [
    { send: { t: "nonsense", id: 5 }, expect: [{ t: "ack", id: 5, ok: false }] }] }]);
  const r = run(d, "ws");
  check("runner fails a frame that never comes", r.code === 1 && /got nothing/.test(r.out), r.out);
}
{
  const d = fixtureDir("board_only", [{ ...goodRow, board: true }]);
  const r = run(d, "ws");
  check("runner exits 1 on zero rows (board rows are skipped)", r.code === 1 && /total=0/.test(r.last), r.out);
}
{
  const d = fixtureDir("close", [{ section: "x", name: "over", transports: ["ws"], steps: [
    { send: HELLO, expect: [{ t: "caps", id: 1 }] },
    { send: { $raw: "{\"t\":\"profile.status\",\"id\":2,\"pad\":\"" + "x".repeat(2100) + "\"}" }, expect: [{ $close: 1009 }] }] }]);
  const r = run(d, "ws");
  check("runner reads a WebSocket close code", r.code === 0 && /ok=1 total=1/.test(r.last), r.out);
  const wrong = fixtureDir("close_wrong", [{ section: "x", name: "over", transports: ["ws"], steps: [
    { send: HELLO, expect: [{ t: "caps", id: 1 }] },
    { send: { $raw: "{\"t\":\"profile.status\",\"id\":2,\"pad\":\"" + "x".repeat(2100) + "\"}" }, expect: [{ $close: 1002 }] }] }]);
  const r2 = run(wrong, "ws");
  check("runner fails a wrong close code", r2.code === 1, r2.out);
}

// ---- the simulator ---------------------------------------------------------------------------------------------
class Proc {
  constructor(args) { this.args = args; this.buf = ""; this.waiting = []; this.err = ""; }
  start() {
    return new Promise((resolve, reject) => {
      this.p = spawn(bin, ["--ws", "0", "--tcp", "0", ...this.args], { stdio: ["pipe", "pipe", "pipe"] });
      this.p.stderr.on("data", (d) => { this.err += d; });
      this.p.stdout.on("data", (d) => {
        this.buf += d;
        let nl;
        while ((nl = this.buf.indexOf("\n")) >= 0) {
          const line = this.buf.slice(0, nl); this.buf = this.buf.slice(nl + 1);
          const m = /^SIMDEV ws=(\d+) tcp=(\d+) pid=(\d+)$/.exec(line);
          if (m) { this.ws = +m[1]; this.tcp = +m[2]; this.pid = +m[3]; resolve(); }
          else if (line.startsWith("CTL ")) { const w = this.waiting.shift(); if (w) w(line); }
        }
      });
      this.p.on("exit", (c) => { this.exitCode = c; this.exited = true; });
      setTimeout(() => reject(new Error("no SIMDEV line")), 6000);
    });
  }
  control(c) { return new Promise((res) => { this.waiting.push(res); setTimeout(() => res("CTL timeout"), 6000); this.p.stdin.write(c + "\n"); }); }
  async stop() { this.p.kill("SIGTERM"); await new Promise((r) => { if (this.exited) r(); else { this.p.on("exit", r); setTimeout(r, 4000); } }); }
}
async function connect(tr, p, origin) { const c = new LinkClient(tr, "127.0.0.1", tr === "ws" ? p.ws : p.tcp, { origin }); await c.connect(); await c.next(1000); return c; }
async function call(c, frame, want = (f) => f.t === "ack" || f.t === "caps") { c.send(frame); return c.until(want, 3000); }
const PUT = { t: "profile.put", rec: "UAEBAQAAYQIAAAAAQbPxxw==", id: 2 };
const PUT2 = { t: "profile.put", rec: "UAEBCQcAb2RkX3NldmVuNyB0ZWV0aAAAAAcAAQKcTcUg", id: 3 };
const packs = path.join(REPO, "contracts/fixtures/profile_store");

{ // control channel
  const p = new Proc(["--control"]);
  await p.start();
  let c = await connect("ws", p);
  const list = async () => (await call(c, { t: "profile.list", id: 9 }, (f) => f.t === "ack")).total;
  await call(c, HELLO);
  check("control: starts empty", (await list()) === 0);
  check("control: load answers ok", (await p.control("load " + path.join(packs, "pack_3.sgpk"))) === "CTL ok");
  c.end(); c = await connect("ws", p); await call(c, HELLO);
  check("control: load replaces the store", (await list()) === 3);
  const put = await call(c, PUT);
  check("control: put works", put.ok === true && put.key !== undefined, JSON.stringify(put));
  check("control: put survived a re-open", (await p.control("drop")) === "CTL ok");
  await new Promise((r) => setTimeout(r, 100));
  check("control: drop closes the client", c.closed === true);
  check("control: reset answers ok", (await p.control("reset")) === "CTL ok");
  c = await connect("ws", p); await call(c, HELLO);
  check("control: reset empties the store", (await list()) === 0);
  await call(c, PUT);
  check("control: fail-sync answers ok", (await p.control("fail-sync 1")) === "CTL ok");
  const bad = await call(c, PUT2);
  check("control: the failing sync is reported", bad.ok === false && bad.code === "STORE_IO", JSON.stringify(bad));
  check("control: load pack_3 again", (await p.control("load " + path.join(packs, "pack_3.sgpk"))) === "CTL ok");
  check("control: damage answers ok", (await p.control("damage")) === "CTL ok");
  c.end(); c = await connect("ws", p); await call(c, HELLO);
  check("control: damage loses the damaged entry", (await list()) === 2);
  const dm = await call(c, PUT);
  check("control: a damaged store refuses a write", dm.ok === false && dm.code === "STORE_DAMAGED", JSON.stringify(dm));
  check("control: unknown command", (await p.control("explode")).startsWith("CTL error"));
  check("control: bad load", (await p.control("load /nonexistent/file")).startsWith("CTL error"));
  c.end();
  await p.stop();
  check("control: a clean exit", p.exitCode === 0, "exit " + p.exitCode + " " + p.err.slice(0, 300));
}

{ // coverage rule
  const cov = path.join(work, "cov");
  const p = new Proc(["--control", "--coverage", cov]);
  await p.start();
  const ORIGIN = "http://127.0.0.1:8018";
  let c = await connect("ws", p, ORIGIN);
  await call(c, { t: "profile.status", id: 1 }, () => true).catch(() => null);        // before the hello: unknown, ignored
  await call(c, HELLO);                                                                 // counted
  await call(c, { t: "profile.status", id: 2 });                                        // counted
  await call(c, { t: "profile.get", key: "nope", id: 3 });                              // ok:false: not counted
  await call(c, PUT);                                                                   // counted
  c.end();
  c = await connect("ws", p);                                                           // no Origin: a program, not a page
  await call(c, HELLO); await call(c, { t: "profile.status", id: 2 });
  c.end();
  c = await connect("tcp", p, ORIGIN);                                                  // TCP: never counted
  await call(c, HELLO); await call(c, { t: "profile.status", id: 2 });
  c.end();
  await p.stop();
  const f = path.join(cov, "cov." + p.pid + ".txt");
  check("coverage: a file per process", fs.existsSync(f));
  const kv = Object.fromEntries(fs.existsSync(f) ? fs.readFileSync(f, "utf8").trim().split("\n").map((l) => l.split("=")) : []);
  check("coverage: hello counted once (page only)", kv["verb.hello"] === "1", JSON.stringify(kv));
  check("coverage: profile.status counted once", kv["verb.profile.status"] === "1", JSON.stringify(kv));
  check("coverage: profile.put counted once", kv["verb.profile.put"] === "1", JSON.stringify(kv));
  check("coverage: an error reply is not counted", kv["verb.profile.get"] === "0", JSON.stringify(kv));
  check("coverage: all nine verbs listed", Object.keys(kv).length === 9, JSON.stringify(kv));
}

{ // a protocol-1 device
  const p = new Proc(["--proto1"]);
  await p.start();
  const c = await connect("tcp", p);
  c.send(HELLO);
  const f = await c.until((x) => x.t === "caps" || x.t === "catEnd", 2000);
  check("proto1: a protocol-2 hello gets the protocol-1 sequence, no caps", f !== null && f.t === "catEnd");
  c.send({ t: "profile.status", id: 4 });
  const g = await c.next(300);
  check("proto1: a protocol-2 verb is unknown", g === null || g.t === "tel");
  c.end();
  await p.stop();
}

{ // caps follow the options
  const p = new Proc(["--ui-class", "expanded", "--records", "7", "--max-bytes", "5000", "--events-max", "99"]);
  await p.start();
  const c = await connect("tcp", p);
  const caps = await call(c, HELLO);
  check("caps: ui_class", caps.ui_class === "expanded");
  check("caps: limits", caps.limits.store_records === 7 && caps.limits.store_bytes === 5000 && caps.limits.events_max === 99, JSON.stringify(caps.limits));
  check("caps: host_sim, no wifi", caps.board === "host_sim" && caps.features.wifi === false && caps.features.dsl === false);
  check("caps: the wifi verbs are not served", !["scan", "provision", "forgetWifi", "loadDsl", "save"].some((v) => caps.verbs.includes(v)));
  c.send({ t: "scan", id: 8 });
  const u = await c.until((x) => x.t === "ack", 2000);
  check("unsupported verb: protocol-1 form without a code", u && u.ok === false && u.err === "unsupported" && !("code" in u), JSON.stringify(u));
  c.end();
  await p.stop();
}

{ // the handshake: loopback only is checked by the acceptance row; here the HTTP head limit and the greeting
  const p = new Proc([]);
  await p.start();
  const c = new LinkClient("ws", "127.0.0.1", p.ws);
  await c.connect();
  const g = await c.next(1000);
  check("ws: the greeting is a link frame", g && g.t === "link" && g.mode === "STA");
  c.end();
  const t = new LinkClient("tcp", "127.0.0.1", p.tcp);
  await t.connect();
  const tg = await t.next(1000);
  check("tcp: the greeting is a link frame", tg && tg.t === "link");
  const tel = await t.until((x) => x.t === "tel", 1000);
  check("tcp: tel frames arrive unasked", tel !== null);
  t.end();
  await p.stop();
}

{ // the bench tools and the --host runner, against the simulator (the board itself is hardware-deferred)
  const tools = path.join(REPO, "sim/device/tools");
  const p = new Proc([]);
  await p.start();
  const base = ["--host", "127.0.0.1", "--ws-port", String(p.ws), "--tcp-port", String(p.tcp)];
  const node = (script, args) => spawnSync("node", [script, ...args], { encoding: "utf8" });
  const lastOf = (r) => r.stdout.trim().split("\n").pop();
  const f = node(path.join(tools, "board_fill.mjs"), [...base, "--n", "60"]);
  check("board_fill: fills 60 and reports", f.status === 0 && /^fill_records=60 fill_bytes=\d+ put_ms_p95=[\d.]+ put_ms_max=[\d.]+ failures=0$/.test(lastOf(f)), f.stdout + f.stderr);
  check("board_fill: bytes as the store counts them", /fill_bytes=3136 /.test(lastOf(f)), lastOf(f));
  const cl = node(path.join(tools, "board_clean.mjs"), base);
  check("board_clean: removes the fill and observes a compaction", cl.status === 0 && /deleted=60 compact_ms=[\d.]+ .*left_c20t=0 left_c20f=0 records=0$/.test(lastOf(cl)), cl.stdout + cl.stderr);
  const full = node(path.join(tools, "board_fill.mjs"), [...base, "--n", "1001"]);
  check("board_fill: a full library is a failure", full.status === 1 && /error=STORE_FULL/.test(lastOf(full)), lastOf(full));
  node(path.join(tools, "board_clean.mjs"), base);
  const none = node(path.join(tools, "board_clean.mjs"), ["--host", "127.0.0.1", "--ws-port", "1"]);
  check("board_clean: no device is a failure", none.status === 1);
  // the --host runner: a board row the simulator can satisfy, and one it cannot (board caps)
  const ok = fixtureDir("hostrow", [{ section: "x", name: "board_hello", board: true, steps: [{ send: HELLO, expect: [{ t: "caps", id: 1, proto: 2 }] }] }]);
  const r = spawnSync("node", [runner, "ws", ...base, "--fixtures", ok], { encoding: "utf8" });
  check("run_fixtures --host: runs board rows and says device=board", r.status === 0 && /ok=1 total=1 failures=0 device=board$/.test(r.stdout.trim()), r.stdout);
  const bad = fixtureDir("hostbad", [{ section: "x", name: "board_player", board: true, steps: [{ send: HELLO, expect: [{ t: "caps", id: 1, player: "table" }] }] }]);
  const rb = spawnSync("node", [runner, "tcp", ...base, "--fixtures", bad], { encoding: "utf8" });
  check("run_fixtures --host: a board row that does not hold fails", rb.status === 1 && /failures=1 device=board$/.test(rb.stdout.trim()), rb.stdout);
  const skip = fixtureDir("hostskip", [{ section: "x", name: "sim_only", steps: [{ send: HELLO, expect: [{ t: "caps", id: 1 }] }] }]);
  const rs = spawnSync("node", [runner, "ws", ...base, "--fixtures", skip], { encoding: "utf8" });
  check("run_fixtures --host: skips simulator rows (no rows is a failure)", rs.status === 1 && /total=0/.test(rs.stdout), rs.stdout);
  await p.stop();
  const pc = node(path.join(tools, "board_powercut.mjs"), ["--sim", bin, "--cuts", "4"]);
  check("board_powercut --sim: cuts, no acknowledged record lost", pc.status === 0 && /^cuts=4 lost_acked=0 damaged=0 boot_store_ok=4 /.test(lastOf(pc)), pc.stdout + pc.stderr);
  const sl = node(path.join(tools, "board_stop_latency.mjs"), ["--sim", bin, "--n", "20"]);
  check("board_stop_latency --sim: stop answered while profile traffic runs", sl.status === 0 && /^stop_ms_max=[\d.]+ stop_ms_p95=[\d.]+ n=20 failures=0 profile_ops=\d+ busy=\d+$/.test(lastOf(sl)) && Number(/profile_ops=(\d+)/.exec(lastOf(sl))?.[1]) > 0, sl.stdout + sl.stderr);
  const slx = node(path.join(tools, "board_stop_latency.mjs"), ["--host", "127.0.0.1", "--ws-port", "1", "--tcp-port", "1", "--n", "2"]);
  check("board_stop_latency: no device is a failure", slx.status === 1, slx.stdout + slx.stderr);
}

fs.rmSync(work, { recursive: true, force: true });
console.log("selftest ok=" + ok + " failed=" + failed);
process.exit(failed ? 1 : 0);
