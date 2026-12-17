// PLACEHOLDER MODULE, NOT THE EDITING CORE.
// Until G3 builds studio/wasm/siggen_core.wasm, the load test serves this hand-assembled
// stand-in. It has no profile logic: it exports only the seven functions the loader needs,
// answers the stateless constants, names two statuses, and refuses a length above 32768.
// Once the real module exists the test uses it and this file is not used.

const u = (n) => { const o = []; do { let b = n & 0x7f; n >>>= 7; if (n) b |= 0x80; o.push(b); } while (n); return o; };
const s = (n) => { const o = []; for (;;) { const b = n & 0x7f; n >>= 7; if ((n === 0 && !(b & 0x40)) || (n === -1 && (b & 0x40))) { o.push(b); return o; } o.push(b | 0x80); } };
const str = (t) => [...u(t.length), ...Buffer.from(t, "latin1")];
const vec = (items) => [...u(items.length), ...items.flat()];
const sec = (id, body) => [id, ...u(body.length), ...body];
const konst = (v) => [0x41, ...s(v), 0x0b];

export function placeholderModule() {
  const types = vec([[0x60, 0, 1, 0x7f], [0x60, 1, 0x7f, 1, 0x7f]]);
  // functions: abi, channels, io_ptr, io_cap, status_name, new, load_json
  const funcs = vec([[0], [0], [0], [0], [1], [0], [1]].map((t) => t));
  const memory = vec([[0x00, 2]]);
  const names = ["sg_abi_version", "sg_channels", "sg_io_ptr", "sg_io_cap", "sg_status_name", "sg_new", "sg_load_json"];
  const exports = vec([
    [...str("memory"), 0x02, 0],
    ...names.map((n, i) => [...str(n), 0x00, i]),
  ]);
  const body = (code) => [...u(code.length + 1), 0, ...code];
  const code = vec([
    body(konst(1)),
    body(konst(3)),
    body(konst(4096)),
    body(konst(65536)),
    // select(JsonTooLong@80, Ok@64, arg): arg != 0 picks the first
    body([0x41, ...s(80), 0x41, ...s(64), 0x20, 0, 0x1b, 0x0b]),
    body(konst(0)),
    // len > 32768 ? 1 : 0
    body([0x20, 0, 0x41, ...s(32768), 0x4b, 0x0b]),
  ]);
  const data = vec([
    [0x00, 0x41, ...s(64), 0x0b, ...str("Ok\0")],
    [0x00, 0x41, ...s(80), 0x0b, ...str("JsonTooLong\0")],
  ]);
  return Uint8Array.from([
    0x00, 0x61, 0x73, 0x6d, 1, 0, 0, 0,
    ...sec(1, types), ...sec(3, funcs), ...sec(5, memory), ...sec(7, exports), ...sec(10, code), ...sec(11, data),
  ]);
}
