#!/usr/bin/env node
// sim/device/tools/board_powercut.mjs - cut the device during a burst of puts and prove the store (plan 20 section 20.6, B-FW.8).
//   node sim/device/tools/board_powercut.mjs --host <ip> --port /dev/ttyACM0 --cuts 20 [--boot-wait-ms 25000] [--boot-log-secs 10]
//        [--burst-min 3] [--burst-max 25] [--transport ws|tcp] [--ws-port N] [--tcp-port N]
//   node sim/device/tools/board_powercut.mjs --sim <sim_device> --cuts 20      (the same checks against the simulator,
//        which is killed with SIGKILL and restarted over one pack file: it tests this tool, not flash)
// Each cut: put records c20t_pc<cut>_<k> one after the other; after a random number of puts (burst-min..burst-max) the
// board is reset through the serial port (tools/serial_reset.py); the puts go on until the connection breaks. After the boot: every record whose put was
// acknowledged must be listed with the CRC of the ack (lost_acked), the library must answer and accept a write
// (damaged), and the boot log must carry `[store] ok` (boot_store_ok). Last line:
//   cuts=<n> lost_acked=<n> damaged=<n> boot_store_ok=<n> acked=<n> inflight_present=<n>
// A cut is a reset line, not a power cut: the cable pulled during a save stays a user row (plan 20 section 20.9).
// Exit 1 on lost_acked > 0, damaged > 0, boot_store_ok < cuts or fewer cuts than asked.
import path from "node:path";
import { spawn } from "node:child_process";
import { fileURLToPath } from "node:url";
import fs from "node:fs";
import os from "node:os";
import { parseToolArgs, need, Session, sleep, kv } from "../lib/board.mjs";
import { symmetricRecord, b64 } from "../lib/record.mjs";

const HERE = path.dirname(fileURLToPath(import.meta.url));
const a = parseToolArgs(process.argv.slice(2), { cuts: "20", bootWaitMs: "25000", burstMin: "3", burstMax: "25" });
const cuts = Number(a.cuts), bootWait = Number(a.bootWaitMs), bmin = Number(a.burstMin), bmax = Number(a.burstMax);
const bootLogSecs = Number(a.bootLogSecs || 10);
const simBin = a.sim ? path.resolve(a.sim) : null;
need((a.host && a.port) || simBin, "usage: board_powercut.mjs --host <ip> --port <serial port> --cuts 20   |   --sim <sim_device> --cuts 20");
need(Number.isInteger(cuts) && cuts >= 1 && bmax >= bmin, "bad --cuts or burst window");

// ---- the device under cut ----------------------------------------------------------------------------------------
let sim = null, simLog = "", endpoint = { host: a.host, wsPort: a.wsPort, tcpPort: a.tcpPort };
const storeFile = simBin ? path.join(process.env.SIMDEV_TMP || os.tmpdir(), "powercut-" + process.pid + ".pack") : null;

function startSim() {
  return new Promise((resolve, reject) => {
    simLog = "";
    sim = spawn(simBin, ["--ws", "0", "--tcp", "0", "--store", storeFile], { stdio: ["ignore", "pipe", "pipe"] });
    let buf = "";
    sim.stderr.on("data", (d) => { simLog += d; });
    sim.stdout.on("data", (d) => {
      buf += d;
      const m = /SIMDEV ws=(\d+) tcp=(\d+)/.exec(buf);
      if (m) { endpoint = { host: "127.0.0.1", wsPort: Number(m[1]), tcpPort: Number(m[2]) }; resolve(); }
    });
    setTimeout(() => reject(new Error("simulator did not start")), 8000);
  });
}

function boardReset() {
  return new Promise((resolve) => {
    const p = spawn("python3", ["-I", path.join(HERE, "serial_reset.py"), "--port", a.port, "--read-secs", String(bootLogSecs)], { stdio: ["ignore", "pipe", "pipe"] });
    let out = "";
    p.stdout.on("data", (d) => { out += d; });
    p.stderr.on("data", (d) => { out += "ERR " + d; });
    p.on("exit", () => resolve(out));
  });
}

// ---- the run -----------------------------------------------------------------------------------------------------
const acked = new Map();          // key -> crc of the ack
const inflight = new Set();       // keys put but not acknowledged when the connection broke
let lost = 0, damaged = 0, bootOk = 0, done = 0, inflightPresent = 0;
const conn = () => ({ transport: a.transport, wsPort: endpoint.wsPort, tcpPort: endpoint.tcpPort });

if (simBin) await startSim();
let s;
try { s = await Session.open(endpoint.host, conn(), 10); }
catch (e) { console.log("cannot reach the device: " + e.message); console.log(kv({ cuts: 0, lost_acked: 0, damaged: 0, boot_store_ok: 0, acked: 0, inflight_present: 0 })); process.exit(1); }

for (let cut = 1; cut <= cuts; cut++) {
  let k = 0, cutDone = false, resetP = null, afterCut = 0;
  const target = bmin + Math.floor(Math.random() * (bmax - bmin + 1));
  const fire = () => {
    cutDone = true;
    if (simBin) sim.kill("SIGKILL");
    else resetP = boardReset();
  };
  for (;;) {
    const key = "c20t_pc" + String(cut).padStart(2, "0") + "_" + String(++k).padStart(4, "0");
    const rec = symmetricRecord(key, 2 + (k % 200));
    let ack = null;
    try { ack = await s.put(b64(rec)); } catch { ack = null; }
    if (ack && ack.ok === true) acked.set(key, ack.crc);
    else { inflight.add(key); if (cutDone || !ack) break; console.log("cut " + cut + ": a put before the cut was refused: " + JSON.stringify(ack)); ++damaged; break; }
    if (k === target) fire();
    if (cutDone && ++afterCut > 400) { console.log("cut " + cut + ": the connection survived 400 puts after the reset"); ++damaged; break; }
    if (s.c.closed) break;
  }
  s.end();
  ++done;

  // the boot
  if (simBin) { await new Promise((r) => (sim.exitCode !== null ? r() : sim.on("exit", r))); await startSim(); }
  else await sleep(1500);
  try { s = await Session.open(endpoint.host, conn(), Math.ceil(bootWait / 500), 500); }
  catch (e) { console.log("cut " + cut + ": the device did not come back: " + e.message); ++damaged; break; }
  if (simBin) { if (/\[store\] open=Ok/.test(simLog)) ++bootOk; else console.log("cut " + cut + ": " + simLog.trim().split("\n").pop()); }
  else {
    const bootLog = resetP ? await resetP : "";          // the serial port is read for --boot-log-secs after the reset
    if (/\[store\] ok/.test(bootLog)) ++bootOk; else console.log("cut " + cut + ": no `[store] ok` line in the boot log");
  }

  let list;
  try { list = await s.listAll(); } catch (e) { console.log("cut " + cut + ": " + e.message); ++damaged; continue; }
  const have = new Map(list.rows.map((r) => [r.key, r.crc]));
  for (const [key, crc] of acked) {
    if (!have.has(key)) { ++lost; console.log("cut " + cut + ": acknowledged " + key + " is gone"); }
    else if (have.get(key) !== crc) { ++lost; console.log("cut " + cut + ": " + key + " has another CRC"); }
  }
  const probe = await s.put(b64(symmetricRecord("c20t_pcprobe", 9)));
  if (!probe || probe.ok !== true) { ++damaged; console.log("cut " + cut + ": the library refuses a write: " + JSON.stringify(probe)); }
  await s.del("c20t_pcprobe");
}
// the records of the in-flight puts: whole or absent, never half (a half record cannot be listed; the list answered)
try {
  const list = await s.listAll();
  for (const k of inflight) if (list.rows.some((r) => r.key === k)) ++inflightPresent;
} catch { ++damaged; }
s.end();
if (simBin) { sim.kill("SIGTERM"); try { fs.unlinkSync(storeFile); } catch { /* none */ } }
console.log(kv({ cuts: done, lost_acked: lost, damaged, boot_store_ok: bootOk, acked: acked.size, inflight_present: inflightPresent }));
process.exit(done === cuts && lost === 0 && damaged === 0 && bootOk === cuts ? 0 : 1);
