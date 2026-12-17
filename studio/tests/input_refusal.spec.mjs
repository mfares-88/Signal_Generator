import { test, expect } from "@playwright/test";
import fs from "node:fs";
import path from "node:path";
import { goldenDir } from "./fixtures.mjs";
import { openBytes, saveBytes } from "./helpers.mjs";

// Typed text that is not a well-formed number for the field must be refused before any sg_op.
const base = fs.readFileSync(path.join(goldenDir, "three_channels.json"));
const WHOLE = ["", "   ", "abc", "12abc", "-3", "3.5", "0x10", "Infinity", "NaN", "99999999999"];
const DEG = ["", "   ", "abc", "12abc", "-30", "0x10", "Infinity", "NaN", "1e99"];

const fields = [
  { id: "ch0-teeth", bad: WHOLE },
  { id: "ch0-duty-num", bad: WHOLE },
  { id: "ch0-duty-den", bad: WHOLE },
  { id: "ch0-phase", bad: DEG },
];

async function installSpy(page) {
  await page.evaluate(() => {
    window.__ops = [];
    const core = window.studioCore;
    const orig = core.op.bind(core);
    core.op = (...a) => { window.__ops.push(a); return orig(...a); };
    const origText = core.opText.bind(core);
    core.opText = (...a) => { window.__ops.push(a); return origText(...a); };
  });
}

test.beforeEach(async ({ page }) => {
  await page.goto("/");
  await expect(page.getByTestId("status")).toHaveText("Ok");
  await openBytes(page, "base.json", base);
  await expect(page.getByTestId("status")).toHaveText("Ok");
  await installSpy(page);
});

async function expectRefused(page, before) {
  await expect(page.getByTestId("status")).toHaveText(/^Refused: /);
  await expect(page.getByTestId("status")).toHaveClass(/warn/);
  expect(await page.evaluate(() => window.__ops.length)).toBe(0);
  await expect(page.getByTestId("btn-undo")).toBeDisabled();
  expect((await saveBytes(page)).bytes.equals(before)).toBe(true);
}

for (const f of fields) {
  test(`P11 refuse ${f.id}: bad text sends no operation, status says so, profile and history unchanged`, async ({ page }) => {
    const shown = await page.getByTestId(f.id).inputValue();
    for (const text of f.bad) {
      await page.getByTestId(f.id).fill(text);
      await page.getByTestId(f.id).press("Enter");
      await expectRefused(page, base);
      await expect(page.getByTestId(f.id), `after ${JSON.stringify(text)}`).toHaveValue(shown);
    }
  });
}

test("P11 refuse paint range: an empty or bad end sends no operation", async ({ page }) => {
  for (const [from, to] of [["", "90"], ["10", ""], ["abc", "90"], ["10", "12abc"], ["-5", "90"]]) {
    await page.getByTestId("ch0-paint-from").fill(from);
    await page.getByTestId("ch0-paint-to").fill(to);
    await page.getByTestId("ch0-paint-high").click();
    await expectRefused(page, base);
  }
});

test("P11 refuse run count: bad text sends no operation", async ({ page }) => {
  const rb = fs.readFileSync(path.join(goldenDir, "sixty_minus_two_halfmoon.json"));
  await openBytes(page, "runs.json", rb);
  await expect(page.getByTestId("status")).toHaveText("Ok");
  await installSpy(page);
  const id = "ch0-run-0-count";
  await expect(page.getByTestId(id)).toBeVisible();
  await page.getByTestId(id).fill("12abc");
  await page.getByTestId(id).press("Enter");
  await expectRefused(page, rb);
});

test("P11 a well-formed number still works (whitespace, comma decimal)", async ({ page }) => {
  await page.getByTestId("ch0-phase").fill(" 12,5 ");
  await page.getByTestId("ch0-phase").press("Enter");
  await expect(page.getByTestId("status")).toHaveText("Ok");
  expect(await page.evaluate(() => window.__ops.length)).toBe(1);
  await expect(page.getByTestId("ch0-phase")).toHaveValue(/^12\.5/);
});
