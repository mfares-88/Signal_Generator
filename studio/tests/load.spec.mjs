import { test, expect } from "@playwright/test";
import fs from "node:fs";
import { profileFixture, rows, wasmPath } from "./fixtures.mjs";

test("P1 load: status Ok, summary of the default profile, real module, no console error", async ({ page }) => {
  // The real module must exist. A missing module is a failure, never a skip.
  expect(fs.existsSync(wasmPath), "studio/wasm/siggen_core.wasm must exist").toBe(true);
  const errors = [];
  page.on("console", (m) => { if (m.type() === "error") errors.push(m.text()); });
  page.on("pageerror", (e) => errors.push(String(e)));

  await page.goto("/");
  await expect(page.getByTestId("status")).toHaveText("Ok");
  const def = rows(profileFixture, "golden").find((r) => r.name === "default_profile");
  expect(def).toBeTruthy();
  await expect(page.getByTestId("summary")).toHaveText(def.summary);
  await expect(page.getByTestId("preview").locator("svg")).toHaveCount(3);
  expect(errors).toEqual([]);
});

test("loader never over-copies: a long input is refused on its length", async ({ page }) => {
  await page.goto("/");
  await expect(page.getByTestId("status")).toHaveText("Ok");
  const r = await page.evaluate(() => {
    const c = window.studioCore;
    const cap = c.ioCap;
    const io = c.io();
    io.fill(0xaa);
    const big = new Uint8Array(cap + 1000).fill(0x55);
    const stBig = c.statusName(c.loadBytes(big));
    const untouched = c.io().every((b) => b === 0xaa);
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
});
