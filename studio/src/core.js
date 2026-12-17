// WASM loader and thin call layer. The module owns every rule; this file only moves bytes
// and reads names. Contract: contracts/editor/README.md, contracts/editor/wasm_abi.json.

const REQUIRED = [
  "sg_abi_version", "sg_channels", "sg_io_ptr", "sg_io_cap", "sg_status_name",
  "sg_new", "sg_load_json", "sg_save_json", "sg_out_len", "sg_text_get", "sg_compile",
  "sg_vr_check", "sg_cycle_deg", "sg_min_gap", "sg_fine_mask", "sg_events_count",
  "sg_events_crc", "sg_events_ptr", "sg_undo", "sg_redo", "sg_can_undo", "sg_can_redo",
  "sg_op", "sg_drag", "sg_domain_edges", "sg_edges_ptr", "sg_edges_count", "sg_edges_initial",
  "sg_ch_get", "sg_run_type", "sg_run_count", "sg_edge", "sg_hit_edge",
  "sg_units_from_mdeg", "sg_mdeg_from_units",
];

// Operation codes and field numbers of contracts/editor/README.md; the module gives them meaning.
export const OP = {
  SetEnabled: 0, SetMode: 1, SetTeeth: 2, SetDuty: 3, SetPhase: 4, SetInvert: 5, SetSensor: 7,
  RunInsert: 8, RunSet: 9, RunDelete: 10, PaintLevel: 12, EdgeMove: 14, SetKey: 16, SetName: 17,
};
export const FIELD = {
  enabled: 0, mode: 1, sensor: 2, polarity: 3, invert: 4, initialHigh: 5, phase: 6, teeth: 7,
  dutyNum: 8, dutyDen: 9, words: 10,
};

export async function loadModule(url) {
  const resp = await fetch(url);
  if (!resp.ok) throw new Error(`cannot fetch ${url}: ${resp.status}`);
  const bytes = await resp.arrayBuffer();
  // The contract says the module imports nothing.
  const { instance } = await WebAssembly.instantiate(bytes, {});
  const x = instance.exports;
  if (typeof x._initialize === "function") x._initialize();
  const missing = REQUIRED.filter((n) => typeof x[n] !== "function");
  if (missing.length > 0 || !(x.memory instanceof WebAssembly.Memory)) {
    throw new Error(`module lacks exports: ${missing.join(" ")}`);
  }
  return new Core(x);
}

export class Core {
  constructor(exports) {
    this.x = exports;
  }

  get abiVersion() { return this.x.sg_abi_version() >>> 0; }
  get channels() { return this.x.sg_channels() >>> 0; }
  get ioCap() { return this.x.sg_io_cap() >>> 0; }

  // Fresh view each call: linear memory may be replaced by the module.
  io() {
    return new Uint8Array(this.x.memory.buffer, this.x.sg_io_ptr() >>> 0, this.ioCap);
  }

  statusName(st) {
    const p = this.x.sg_status_name(st >>> 0) >>> 0;
    const mem = new Uint8Array(this.x.memory.buffer);
    let e = p;
    while (mem[e] !== 0 && e < mem.length) e++;
    return new TextDecoder().decode(mem.subarray(p, e));
  }

  newSession() {
    return this.x.sg_new() >>> 0;
  }

  // Loader rule: compare the length with the I/O buffer first. Longer input is not copied at
  // all, and the true length is still passed so the module refuses on length.
  loadBytes(bytes) {
    const len = bytes.length;
    if (len <= this.ioCap) this.io().set(bytes, 0);
    return this.x.sg_load_json(len) >>> 0;
  }

  // Value 0 is the module's own "no error" status; its name is read from the module.
  get okName() { return this.statusName(0); }

  // Save: the module writes the canonical text into io; return a copy of those bytes.
  saveBytes() {
    const st = this.x.sg_save_json() >>> 0;
    if (st !== 0) return { st, bytes: null };
    const n = this.x.sg_out_len() >>> 0;
    return { st, bytes: this.io().slice(0, n) };
  }

  // The profile key (module text 0), as the module holds it.
  keyText() {
    const n = this.x.sg_text_get(0) >>> 0;
    return new TextDecoder().decode(this.io().subarray(0, n));
  }

  compile() { return this.x.sg_compile() >>> 0; }

  // Numbers of the last compile, all from the module.
  summaryNumbers() {
    return {
      cycle: this.x.sg_cycle_deg() >>> 0,
      events: this.x.sg_events_count() >>> 0,
      crc: this.x.sg_events_crc() >>> 0,
      mingap: this.x.sg_min_gap() >>> 0,
      vr: this.x.sg_vr_check() >>> 0,
      fine: this.x.sg_fine_mask() >>> 0,
    };
  }

  // Compiled events of the last compile: [{angle, state}] straight from the module's buffer.
  events() {
    const n = this.x.sg_events_count() >>> 0;
    const dv = new DataView(this.x.memory.buffer, this.x.sg_events_ptr() >>> 0, n * 4);
    const out = [];
    for (let i = 0; i < n; i++) out.push({ angle: dv.getUint16(i * 4, true), state: dv.getUint8(i * 4 + 2) });
    return out;
  }

  canUndo() { return (this.x.sg_can_undo() >>> 0) !== 0; }
  canRedo() { return (this.x.sg_can_redo() >>> 0) !== 0; }
  undo() { return (this.x.sg_undo() >>> 0) !== 0; }
  redo() { return (this.x.sg_redo() >>> 0) !== 0; }

  // One operation, no text.
  op(code, ch, index, a, b, c) {
    return this.x.sg_op(code, ch, index, a, b, c, 0) >>> 0;
  }

  // One operation with text (SetKey, SetName): the UTF-8 bytes go to io, the module checks them.
  opText(code, text) {
    const bytes = new TextEncoder().encode(text);
    if (bytes.length <= this.ioCap) this.io().set(bytes, 0);
    return this.x.sg_op(code, 0, 0, 0, 0, 0, bytes.length) >>> 0;
  }

  // Module text 0 key, 1 name.
  text(which) {
    const n = this.x.sg_text_get(which) >>> 0;
    return new TextDecoder().decode(this.io().subarray(0, n));
  }

  drag(tool, snap, ch, rawDown, rawUp, tol) {
    return this.x.sg_drag(tool, snap, ch, rawDown, rawUp, tol) >>> 0;
  }

  chGet(ch, field) { return this.x.sg_ch_get(ch, field) | 0; }
  runType(ch, i) { return this.x.sg_run_type(ch, i) | 0; }
  runCount(ch, i) { return this.x.sg_run_count(ch, i) | 0; }
  edge(ch, i) { return this.x.sg_edge(ch, i) | 0; }
  hitEdge(ch, raw, tol) { return this.x.sg_hit_edge(ch, raw, tol) | 0; }
  unitsFromMdeg(ch, mdeg) { return this.x.sg_units_from_mdeg(ch, mdeg) >>> 0; }
  mdegFromUnits(ch, units) { return this.x.sg_mdeg_from_units(ch, units) >>> 0; }

  // Channel domain level function as edges: {st, initial, edges[]} (edges are module units).
  domainEdges(ch) {
    const st = this.x.sg_domain_edges(ch) >>> 0;
    if (st !== 0) return { st, initial: false, edges: [] };
    const n = this.x.sg_edges_count() >>> 0;
    const dv = new DataView(this.x.memory.buffer, this.x.sg_edges_ptr() >>> 0, n * 2);
    const edges = [];
    for (let i = 0; i < n; i++) edges.push(dv.getUint16(i * 2, true));
    return { st, initial: (this.x.sg_edges_initial() >>> 0) !== 0, edges };
  }
}
