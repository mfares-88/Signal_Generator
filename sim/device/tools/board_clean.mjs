#!/usr/bin/env node
// sim/device/tools/board_clean.mjs - remove the bench test records and force a compaction (rows B-FW.7, B-FW.14, K16).
//   node sim/device/tools/board_clean.mjs --host <ip> [--no-compact] [--erase-pack] [--transport ws|tcp] [--ws-port N] [--tcp-port N]
// Deletes every key with the prefix c20t_ or c20f_ (and, with --erase-pack, every key: the library emptied through the
// link; the pack file itself has no wire verb). Compaction has no wire verb either: the store compacts once when a
// put would pass its byte limit, so the tool replaces one large test record until the generation falls. Last line:
//   deleted=<n> compact_ms=<ms or not_observed> compact_puts=<n> left_c20t=<n> left_c20f=<n> records=<n of any prefix left>
// Exit 1 when a test key is left or a delete fails.
import { parseToolArgs, need, Session, hasPrefix, kv } from "../lib/board.mjs";
import { windowsRecord, b64 } from "../lib/record.mjs";

const a = parseToolArgs(process.argv.slice(2));
need(a.host, "usage: board_clean.mjs --host <ip> [--no-compact] [--erase-pack]");
const erase = a.erasePack === "true";
let s;
try { s = await Session.open(a.host, a); }
catch (e) { console.log("cannot reach the device: " + e.message); process.exit(1); }

let deleted = 0, bad = 0;
const before = await s.listAll();
for (const r of before.rows) {
  if (!erase && !hasPrefix(r.key)) continue;
  const ack = await s.del(r.key);
  if (ack && ack.ok === true) ++deleted;
  else if (!(ack && ack.code === "NOT_FOUND")) { ++bad; console.log("delete " + r.key + " failed: " + JSON.stringify(ack)); }
}

let compact = "not_observed", puts = 0, compactMs = "not_observed";
if (a.noCompact !== "true") {
  const lim = s.caps.limits;
  const big = windowsRecord("c20t_zcompact", Array.from({ length: 500 }, (_, i) => 100 + i * 100));
  const max = Math.ceil(lim.store_bytes / 1000) + 40;
  let lastGen = -1;
  for (; puts < max; ) {
    const t0 = process.hrtime.bigint();
    const ack = await s.put(b64(big));
    ++puts;
    const dt = Number(process.hrtime.bigint() - t0) / 1e6;
    if (!ack || ack.ok !== true) { console.log("compaction put failed: " + JSON.stringify(ack)); ++bad; break; }
    if (lastGen >= 0 && ack.gen < lastGen) { compact = "observed"; compactMs = dt.toFixed(1); break; }
    lastGen = ack.gen;
  }
  const d = await s.del("c20t_zcompact");
  if (!d || (d.ok !== true && d.code !== "NOT_FOUND")) ++bad;
}

const after = await s.listAll();
const left = (p) => after.rows.filter((r) => r.key.startsWith(p)).length;
s.end();
const out = { deleted, compact_ms: compactMs, compact_puts: puts, left_c20t: left("c20t_"), left_c20f: left("c20f_"), records: after.total };
console.log(kv(out));
process.exit(bad === 0 && out.left_c20t === 0 && out.left_c20f === 0 ? 0 : 1);
