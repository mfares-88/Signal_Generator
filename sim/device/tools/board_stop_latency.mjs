#!/usr/bin/env node
// sim/device/tools/board_stop_latency.mjs - how long `stop` waits behind profile traffic (plan 20 section 21.5 D-L26, row B-FW.15, R-3.16).
//   node sim/device/tools/board_stop_latency.mjs --host <ip> [--n 50] [--ws-port N] [--tcp-port N]
//   node sim/device/tools/board_stop_latency.mjs --sim <sim_device> [--n 50]     (the same run against the simulator: it tests this tool)
// With the output running: a WebSocket session sends `profile.compile` and a stored `profile.apply` one after the other, without
// pause; a TCP session sends `stop`, waits for its ack (the time is the sample), then `start`, `n` times. Two test records
// (c20t_sl_big, c20t_sl_small) are stored first and deleted at the end. A `BUSY` answer to the profile traffic is counted, not a failure
// (cut C-FW3 makes the firmware answer so while the output runs). Last line:
//   stop_ms_max=<ms> stop_ms_p95=<ms> n=<n> failures=<n> profile_ops=<n> busy=<n>
// Exit 1 when a stop or start is not acknowledged ok, the device cannot be reached, or the records cannot be stored.
// The bound (250 ms, report line 100 ms) is judged by the reader of the row, not here.
import path from "node:path";
import os from "node:os";
import { spawn } from "node:child_process";
import { parseToolArgs, need, Session, p95, kv } from "../lib/board.mjs";
import { symmetricRecord, windowsRecord, b64 } from "../lib/record.mjs";

const a = parseToolArgs(process.argv.slice(2), { n: "50" });
const simBin = a.sim && a.sim !== "true" ? path.resolve(a.sim) : null;
need(a.host || simBin, "usage: board_stop_latency.mjs --host <ip> [--n 50]   |   --sim <sim_device> [--n 50]");
const n = Number(a.n);
need(Number.isInteger(n) && n >= 1 && n <= 10000, "--n must be an integer 1..10000");

let sim = null, host = a.host, wsPort = a.wsPort, tcpPort = a.tcpPort;
if (simBin) {
  try {
    await new Promise((resolve, reject) => {
      sim = spawn(simBin, ["--ws", "0", "--tcp", "0"], { stdio: ["ignore", "pipe", "ignore"] });
      let buf = "";
      sim.stdout.on("data", (d) => {
        buf += d;
        const m = /SIMDEV ws=(\d+) tcp=(\d+)/.exec(buf);
        if (m) { host = "127.0.0.1"; wsPort = Number(m[1]); tcpPort = Number(m[2]); resolve(); }
      });
      sim.on("error", reject);
      setTimeout(() => reject(new Error("simulator did not start")), 8000);
    });
  } catch (e) { console.log("cannot start the simulator: " + e.message); process.exit(1); }
}
const done = (code) => { if (sim) sim.kill("SIGTERM"); process.exit(code); };

let ws, tcp;
try {
  ws = await Session.open(host, { ...a, transport: "ws", wsPort });
  tcp = await Session.open(host, { ...a, transport: "tcp", tcpPort });
} catch (e) { console.log("cannot reach the device: " + e.message); done(1); }

// the two records: a large windows record (many edges to compile) and a small symmetric one
const edges = Array.from({ length: 500 }, (_, i) => 64 * (i + 1));
const keys = [["c20t_sl_big", windowsRecord("c20t_sl_big", edges)], ["c20t_sl_small", symmetricRecord("c20t_sl_small", 36)]];
await tcp.request({ t: "stop" });                                    // writes are refused while running
for (const [k, rec] of keys) {
  const ack = await ws.put(b64(rec));
  if (!ack || ack.ok !== true) { console.log("cannot store " + k + ": " + (ack ? ack.code || ack.err : "timeout")); done(1); }
}
const started = await ws.request({ t: "profile.apply", key: keys[0][0] });
if (!started || started.ok !== true) { console.log("cannot apply " + keys[0][0] + ": " + (started ? started.code : "timeout")); done(1); }
const go = await tcp.request({ t: "start" });
if (!go || go.ok !== true) { console.log("cannot start the output"); done(1); }

let stopping = true, profileOps = 0, busy = 0;
const traffic = (async () => {
  let i = 0;
  while (stopping) {
    const key = keys[i++ % keys.length][0];
    const verb = i % 2 ? { t: "profile.compile", key } : { t: "profile.apply", key };
    const ack = await ws.request(verb, 8000);
    if (ack && ack.ok === true) ++profileOps;
    else if (ack && ack.code === "BUSY") ++busy;
    else if (!ack) break;
    // a start stopped by the loop below may have left the output off: a refused apply is not an error here
  }
})();

const ms = [];
let failures = 0, firstErr = "";
for (let i = 0; i < n; i++) {
  const t0 = process.hrtime.bigint();
  const st = await tcp.request({ t: "stop" }, 5000);
  ms.push(Number(process.hrtime.bigint() - t0) / 1e6);
  if (!st || st.ok !== true) { ++failures; firstErr = st ? st.code || st.err : "stop timeout"; }
  const re = await tcp.request({ t: "start" }, 5000);
  if (!re || re.ok !== true) { ++failures; firstErr = re ? re.code || re.err : "start timeout"; }
}
stopping = false;
await traffic;
await tcp.request({ t: "stop" });
for (const [k] of keys) await ws.del(k);
ws.end(); tcp.end();
const out = { stop_ms_max: Math.max(...ms).toFixed(1), stop_ms_p95: p95(ms).toFixed(1), n: ms.length, failures, profile_ops: profileOps, busy };
if (firstErr) out.error = firstErr;
console.log(kv(out));
done(failures === 0 ? 0 : 1);
