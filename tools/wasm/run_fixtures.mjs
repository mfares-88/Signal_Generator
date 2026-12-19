// run_fixtures.mjs - runs every section of the two fixture files through studio/wasm/siggen_core.wasm
// (plan 18, section 6.6; row formats in contracts/fixtures/*/README.md). A row fails on any
// difference. Usage: node tools/wasm/run_fixtures.mjs [module.wasm]. Exit 1 on any failure.
// Node standard library only. Expected values come from the fixtures, never from the module.
import { readFileSync } from "node:fs";
import { dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const root = resolve(dirname(fileURLToPath(import.meta.url)), "..", "..");
const wasmPath = process.argv[2] ? resolve(process.argv[2]) : resolve(root, "studio/wasm/siggen_core.wasm");
const editFx = JSON.parse(readFileSync(resolve(root, "contracts/fixtures/edit_ops/edit_ops.json"), "utf8"));
const jsonFx = JSON.parse(readFileSync(resolve(root, "contracts/fixtures/profile_json/profile_json.json"), "utf8"));
const abi = JSON.parse(readFileSync(resolve(root, "contracts/editor/wasm_abi.json"), "utf8"));

const module_ = new WebAssembly.Module(readFileSync(wasmPath));
if (WebAssembly.Module.imports(module_).length !== 0) {
  console.log("FAIL the module has imports");
  process.exit(1);
}
const x = new WebAssembly.Instance(module_, {}).exports;
if (typeof x._initialize === "function") x._initialize();

let failures = 0;
let shown = 0;
function fail(what, got, want) {
  failures++;
  if (shown++ < 40) console.log(`FAIL ${what}: got ${JSON.stringify(got)} want ${JSON.stringify(want)}`);
}
function eq(what, got, want) {
  if (got !== want) fail(what, got, want);
}

// ---- thin layer: results as declared in wasm_abi.json ---------------------------------------
const decl = new Map(abi.exports.map((e) => [e.name, e]));
function call(name, args = []) {
  const r = x[name](...args.map((v) => v >>> 0));
  return decl.get(name).result === "i32" ? r | 0 : r >>> 0;
}
const mem = () => new Uint8Array(x.memory.buffer);
const ioPtr = () => call("sg_io_ptr");
const ioCap = () => call("sg_io_cap");

function hexBytes(h) {
  if (h.length % 2 !== 0 || /[^0-9a-f]/.test(h)) throw new Error("bad hex");
  return Uint8Array.from(Buffer.from(h, "hex"));
}
const toHex = (b) => Buffer.from(b).toString("hex");
const hex8 = (v) => (v >>> 0).toString(16).padStart(8, "0");

// Loader rule: data longer than the I/O buffer is not copied; the true length is still passed.
function putIo(bytes) {
  if (bytes.length <= ioCap() && bytes.length > 0) mem().set(bytes, ioPtr());
}
function ioBytes(n) {
  return mem().slice(ioPtr(), ioPtr() + n);
}
function cstr(p) {
  const m = mem();
  let e = p;
  while (m[e] !== 0 && e < m.length) e++;
  return Buffer.from(m.subarray(p, e)).toString("latin1");
}
const nameOf = (st) => cstr(call("sg_status_name", [st]));
const loadRecord = (hex) => {
  const b = hexBytes(hex);
  putIo(b);
  return call("sg_load_record", [b.length]);
};
function savedRecord() {
  const st = call("sg_save_record");
  return st === 0 ? toHex(ioBytes(call("sg_out_len"))) : "";
}

// CRC-32/ISO-HDLC over the edge buffer, for the `domainEdges` rows.
const crcTable = new Uint32Array(256).map((_, n) => {
  let c = n;
  for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
  return c >>> 0;
});
function crc32(b) {
  let c = 0xffffffff;
  for (const v of b) c = crcTable[(c ^ v) & 255] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}

const rows = (fx, section) => fx.rows.filter((r) => r.section === section);
const counts = { ops: 0, drags: 0, sessions: 0, views: 0, surface: 0, json: 0 };
const opCall = (o, textLen) => call("sg_op", [o.code, o.ch, o.index, o.a, o.b, o.c, textLen]);

// ---- pre: before the first sg_new, in file order on this one instance ------------------------
function surfaceRow(r, kind) {
  const label = `${kind} ${r.fn}(${r.args.join(",")})`;
  counts.surface++;
  const got = call(r.fn, r.args);
  if (r.fn === "sg_status_name") {
    eq(label, cstr(got), r.text);
    return;
  }
  eq(label, got, r.result);
  if (r.fn === "sg_text_get") {
    eq(label + " text", Buffer.from(ioBytes(got)).toString("latin1"), r.text);
  }
}
for (const r of rows(editFx, "pre")) surfaceRow(r, "pre");

// ---- range: sg_new, then the call; the call changed nothing ---------------------------------
for (const r of rows(editFx, "range")) {
  eq("range sg_new", call("sg_new"), 0);
  surfaceRow(r, "range");
  eq(`range ${r.fn} revision`, call("sg_revision"), r.revision);
}

// ---- ops -------------------------------------------------------------------------------------
for (const r of rows(editFx, "ops")) {
  counts.ops++;
  const text = hexBytes(r.text_hex);
  eq(`ops ${r.name} new`, call("sg_new"), 0);
  eq(`ops ${r.name} load`, loadRecord(r.in), 0);
  putIo(text);
  const st = opCall(r, text.length);
  eq(`ops ${r.name} status`, st, r.status);
  eq(`ops ${r.name} status_name`, nameOf(st), r.status_name);
  eq(`ops ${r.name} out`, savedRecord(), r.out);
}

// ---- drags -----------------------------------------------------------------------------------
for (const r of rows(editFx, "drags")) {
  counts.drags++;
  eq(`drags ${r.name} new`, call("sg_new"), 0);
  eq(`drags ${r.name} load`, loadRecord(r.in), 0);
  const st = call("sg_drag", [r.tool, r.snap, r.ch, r.down, r.up, r.tol]);
  eq(`drags ${r.name} status`, st, r.status);
  eq(`drags ${r.name} status_name`, nameOf(st), r.status_name);
  eq(`drags ${r.name} out`, savedRecord(), r.out);
  eq(`drags ${r.name} can_undo`, call("sg_can_undo"), r.can_undo);
}

// ---- sessions --------------------------------------------------------------------------------
for (const r of rows(editFx, "sessions")) {
  counts.sessions++;
  eq(`sessions ${r.name} new`, call("sg_new"), 0);
  eq(`sessions ${r.name} load`, loadRecord(r.in), 0);
  eq(`sessions ${r.name} revision after load`, call("sg_revision"), 2);
  r.steps.forEach((s, k) => {
    const label = `sessions ${r.name} step ${k} (${s.do})`;
    let ok;
    if (s.do === "op") {
      const text = hexBytes(s.text_hex);
      putIo(text);
      const st = opCall(s, text.length);
      eq(label + " status", st, s.status);
      ok = st === 0 ? 1 : 0;
    } else if (s.do === "undo") ok = call("sg_undo");
    else if (s.do === "redo") ok = call("sg_redo");
    else { fail(label, s.do, "op|undo|redo"); return; }
    eq(label + " ok", ok, s.ok);
    eq(label + " rec", savedRecord(), s.rec);
    eq(label + " can_undo", call("sg_can_undo"), s.can_undo);
    eq(label + " can_redo", call("sg_can_redo"), s.can_redo);
    eq(label + " revision", call("sg_revision"), s.revision);
  });
}

// ---- views -----------------------------------------------------------------------------------
for (const r of rows(editFx, "views")) {
  counts.views++;
  const label = `views ${r.name}`;
  eq(label + " new", call("sg_new"), 0);
  if (r.in !== "") eq(label + " load", loadRecord(r.in), 0);
  let got;
  switch (r.fn) {
    case "domainDegrees": got = call("sg_domain_deg", [r.ch]); break;
    case "snapUnits": got = call("sg_snap", [r.ch, r.a, r.b]); break;
    case "unitsFromMilliDeg": got = call("sg_units_from_mdeg", [r.ch, r.a]); break;
    case "milliDegFromUnits": got = call("sg_mdeg_from_units", [r.ch, r.a]); break;
    case "hitEdge": got = call("sg_hit_edge", [r.ch, r.a, r.b]); break;
    case "windowsTooFine": got = r.ch < 32 ? (call("sg_fine_mask") >>> r.ch) & 1 : 0; break;
    case "vrCheck": call("sg_compile"); got = call("sg_vr_check"); break;
    case "domainEdges": {
      got = call("sg_domain_edges", [r.ch]);
      if (got === 0) {
        const n = call("sg_edges_count");
        eq(label + " count", n, r.count);
        eq(label + " initial", call("sg_edges_initial"), r.initial);
        const p = call("sg_edges_ptr");
        eq(label + " crc", hex8(crc32(mem().subarray(p, p + 2 * n))), r.crc);
      } else {
        eq(label + " count on refusal", call("sg_edges_count"), 0);
        eq(label + " initial on refusal", call("sg_edges_initial"), 0);
      }
      break;
    }
    default: fail(label, r.fn, "known function"); continue;
  }
  eq(label, got, r.result);
}

// ---- profile_json: golden, accept, reject ------------------------------------------------------
function summaryText() {
  return `cycle=${call("sg_cycle_deg")} events=${call("sg_events_count")} crc=${hex8(call("sg_events_crc"))} ` +
    `mingap=${call("sg_min_gap")} vr=${nameOf(call("sg_vr_check"))} fine=${call("sg_fine_mask")}`;
}
for (const r of rows(jsonFx, "golden")) {
  counts.json++;
  const label = `golden ${r.name}`;
  const js = hexBytes(r.json_hex);
  eq(label + " new", call("sg_new"), 0);
  eq(label + " load record", loadRecord(r.record_hex), 0);
  eq(label + " save json", call("sg_save_json"), 0);
  eq(label + " json", toHex(ioBytes(call("sg_out_len"))), r.json_hex);
  putIo(js);
  eq(label + " load json", call("sg_load_json", [js.length]), 0);
  eq(label + " record", savedRecord(), r.record_hex);
  eq(label + " compile", call("sg_compile"), 0);
  eq(label + " cycle_deg", call("sg_cycle_deg"), r.cycle_deg);
  eq(label + " events", call("sg_events_count"), r.events);
  eq(label + " events_crc", hex8(call("sg_events_crc")), r.events_crc);
  eq(label + " min_gap", call("sg_min_gap"), r.min_gap);
  eq(label + " vr", call("sg_vr_check"), r.vr);
  eq(label + " vr_name", nameOf(call("sg_vr_check")), r.vr_name);
  eq(label + " fine", call("sg_fine_mask"), r.fine);
  eq(label + " summary", summaryText(), r.summary);
}
for (const r of rows(jsonFx, "accept")) {
  counts.json++;
  const label = `accept ${r.name}`;
  const js = hexBytes(r.json_hex);
  eq(label + " new", call("sg_new"), 0);
  putIo(js);
  eq(label + " load", call("sg_load_json", [js.length]), 0);
  eq(label + " record", savedRecord(), r.record_hex);
}
for (const r of rows(jsonFx, "reject")) {
  counts.json++;
  const label = `reject ${r.name}`;
  const js = hexBytes(r.json_hex);
  eq(label + " new", call("sg_new"), 0);
  const before = savedRecord();
  putIo(js);
  const st = call("sg_load_json", [js.length]);
  eq(label + " status", st, r.status);
  eq(label + " status_name", nameOf(st), r.status_name);
  eq(label + " revision", call("sg_revision"), 1);
  eq(label + " unchanged", savedRecord(), before);
}

// Minimum row counts (plan 6.7): a fixture that lost rows cannot pass.
const minimum = { ops: 130, drags: 28, sessions: 6, views: 40, surface: 24, json: 90 };
for (const [k, m] of Object.entries(minimum)) if (counts[k] < m) fail(`row count ${k}`, counts[k], `>= ${m}`);

console.log(
  `wasm-fixtures: ops=${counts.ops} drags=${counts.drags} sessions=${counts.sessions} views=${counts.views} ` +
    `surface=${counts.surface} json=${counts.json} failures=${failures}`);
process.exit(failures === 0 ? 0 : 1);
