#!/usr/bin/env node
// sim/device/tools/board_fill.mjs - fill the record store with `n` small test records (plan 20 section 20.6, row B-FW.6).
//   node sim/device/tools/board_fill.mjs --host <ip> [--n 1000] [--transport ws|tcp] [--ws-port N] [--tcp-port N]
// Keys are c20f_0001 ... Last line:
//   fill_records=<n> fill_bytes=<bytes of the pack as the store counts them> put_ms_p95=<ms> put_ms_max=<ms> failures=<n>
// fill_records counts the c20f_ keys the device lists afterwards; fill_bytes is 16 + the entry sizes of every record
// it lists (the store's live_bytes). Exit 1 when a put fails or fewer than n records are listed.
import { parseToolArgs, need, Session, p95, kv } from "../lib/board.mjs";
import { symmetricRecord, b64, entryBytes } from "../lib/record.mjs";

const a = parseToolArgs(process.argv.slice(2), { n: "1000" });
need(a.host, "usage: board_fill.mjs --host <ip> [--n 1000] [--transport ws|tcp]");
const n = Number(a.n);
need(Number.isInteger(n) && n >= 1 && n <= 100000, "--n must be an integer 1..100000");

let s;
try { s = await Session.open(a.host, a); }
catch (e) { console.log("cannot reach the device: " + e.message); process.exit(1); }
const ms = [];
let failures = 0, firstErr = "";
for (let i = 1; i <= n; i++) {
  const key = "c20f_" + String(i).padStart(4, "0");
  const t0 = process.hrtime.bigint();
  const ack = await s.put(b64(symmetricRecord(key, 2 + (i % 200))));
  ms.push(Number(process.hrtime.bigint() - t0) / 1e6);
  if (!ack || ack.ok !== true) { ++failures; firstErr = ack ? ack.code || ack.err : "timeout"; break; }
}
const list = await s.listAll();
const fillRows = list.rows.filter((r) => r.key.startsWith("c20f_"));
const bytes = 16 + list.rows.reduce((t, r) => t + entryBytes(r.key.length, r.len), 0);
s.end();
const out = { fill_records: fillRows.length, fill_bytes: bytes, put_ms_p95: p95(ms).toFixed(1), put_ms_max: Math.max(...ms).toFixed(1), failures };
if (firstErr) out.error = firstErr;
console.log(kv(out));
process.exit(failures === 0 && fillRows.length >= n ? 0 : 1);
