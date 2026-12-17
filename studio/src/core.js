// WASM loader and thin call layer. The module owns every rule; this file only moves bytes
// and reads names. Contract: contracts/editor/README.md, contracts/editor/wasm_abi.json.

const REQUIRED = [
  "sg_abi_version", "sg_channels", "sg_io_ptr", "sg_io_cap", "sg_status_name",
  "sg_new", "sg_load_json",
];

export async function loadModule(url) {
  const resp = await fetch(url);
  if (!resp.ok) throw new Error(`cannot fetch ${url}: ${resp.status}`);
  const bytes = await resp.arrayBuffer();
  // The contract says the module imports nothing.
  const { instance } = await WebAssembly.instantiate(bytes, {});
  const x = instance.exports;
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
}
