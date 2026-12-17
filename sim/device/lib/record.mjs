// sim/device/lib/record.mjs - profile records v1 for the bench tools (contracts/profile_record/README.md).
// Only what the tools need: a symmetric crank (small) and a windows channel (large). No profile logic beyond the layout.
import zlib from "node:zlib";

function finish(parts) {
  const body = Buffer.concat(parts);
  const crc = Buffer.alloc(4);
  crc.writeUInt32LE(zlib.crc32(body) >>> 0, 0);
  return Buffer.concat([body, crc]);
}

function header(key, flags = 1) {
  const k = Buffer.from(key, "ascii");
  if (k.length < 1 || k.length > 63) throw new Error("key length");
  return Buffer.concat([Buffer.from([0x50, 0x01, flags, k.length, 0, 0]), k]);
}

// CKP symmetric: `teeth` teeth, duty 1/2.
export function symmetricRecord(key, teeth) {
  const blk = Buffer.alloc(7);
  blk[0] = 0;                       // symmetric, sensor 0, tooth centre, initial low
  blk.writeUInt16LE(0, 1);          // phase
  blk.writeUInt16LE(teeth, 3);
  blk[5] = 1; blk[6] = 2;
  return finish([header(key), blk]);
}

// CKP windows: `edges` is an ascending list of angles (binary angle of the channel domain).
export function windowsRecord(key, edges) {
  const blk = Buffer.alloc(5 + 2 * edges.length);
  blk[0] = 2;                       // windows
  blk.writeUInt16LE(0, 1);
  blk.writeUInt16LE(edges.length, 3);
  edges.forEach((e, i) => blk.writeUInt16LE(e, 5 + 2 * i));
  return finish([header(key), blk]);
}

export const b64 = (buf) => buf.toString("base64");

// The size of one store entry for the byte limit of the pack (README of the store): 16 + key + record, padded to 4.
export function entryBytes(keyLen, recLen) { return 16 + ((keyLen + recLen + 3) & ~3); }
