// Expected values for the page tests. They come from the fixture files under contracts/, which the
// reference script wrote; nothing here asks the module under test.
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
export const root = path.resolve(here, "../..");
export const goldenDir = path.join(root, "contracts/fixtures/profile_json/golden");
export const wasmPath = path.join(root, "studio/wasm/siggen_core.wasm");

const readJson = (rel) => JSON.parse(fs.readFileSync(path.join(root, rel), "utf8"));
export const profileFixture = readJson("contracts/fixtures/profile_json/profile_json.json");
export const opsFixture = readJson("contracts/fixtures/edit_ops/edit_ops.json");

export const rows = (fix, section) => fix.rows.filter((r) => r.section === section);
export const fromHex = (h) => Buffer.from(h, "hex");
