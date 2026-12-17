import { test, expect } from "@playwright/test";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { placeholderModule } from "./placeholder_wasm.mjs";

const here = path.dirname(fileURLToPath(import.meta.url));
const realModule = path.resolve(here, "../wasm/siggen_core.wasm");
const haveReal = fs.existsSync(realModule);

test("page loads the WASM module, status comes from the module, loader never over-copies", async ({ page }, info) => {
  info.annotations.push({
    type: "module",
    description: haveReal ? "real studio/wasm/siggen_core.wasm" : "PLACEHOLDER stand-in (real module is built at G3)",
  });
  if (!haveReal) {
    await page.route("**/wasm/siggen_core.wasm", (route) =>
      route.fulfill({ status: 200, contentType: "application/wasm", body: Buffer.from(placeholderModule()) }));
  }
  const errors = [];
  page.on("console", (m) => { if (m.type() === "error") errors.push(m.text()); });
  page.on("pageerror", (e) => errors.push(String(e)));

  await page.goto("/");
  // Expected text: the module's name for "no error", from the contract (README section 5).
  await expect(page.getByTestId("status")).toHaveText("Ok");

  const r = await page.evaluate(() => {
    const c = window.studioCore;
    const cap = c.ioCap;
    const io = c.io();
    io.fill(0xaa);
    // Longer than the I/O buffer: nothing may be copied, the module refuses on the length.
    const big = new Uint8Array(cap + 1000).fill(0x55);
    const stBig = c.statusName(c.loadBytes(big));
    const untouched = c.io().every((b) => b === 0xaa);
    // Fits the buffer but the module refuses on its own limit.
    const mid = new Uint8Array(cap - 100).fill(0x55);
    const stMid = c.statusName(c.loadBytes(mid));
    return { abi: c.abiVersion, channels: c.channels, cap, stBig, untouched, stMid };
  });
  expect(r.abi).toBe(1);
  expect(r.channels).toBe(3);
  expect(r.cap).toBe(65536);
  expect(r.stBig).toBe("JsonTooLong");
  expect(r.untouched).toBe(true);
  expect(r.stMid).toBe("JsonTooLong");
  expect(errors).toEqual([]);
});
