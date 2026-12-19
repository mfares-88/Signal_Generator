// Board specs (project link-board): the profile library on the board's flash store (rows B-FW.5 to B-FW.8).
// Only keys that start with c20t_ are created or deleted here (K16). Skipped, never passed, without STUDIO_DEVICE_URL.
import fs from "node:fs";
import { test, expect } from "@playwright/test";
import { BOARD_URL, BOARD_SKIP_REASON, benchKey, connectTo, dev, row, editTeeth, setKey, docRecordHex, allKeys, deleteBenchKeys } from "./helpers.mjs";

test.skip(!BOARD_URL, BOARD_SKIP_REASON);

let made = [];
test.beforeEach(async ({ page }) => {
  made = [];
  await page.goto("/");
  await expect(page.getByTestId("status")).toHaveText("Ok");
  await connectTo(page, BOARD_URL);
  await expect(dev(page, "error")).toHaveText("");
});
test.afterEach(async ({ page }) => {
  // the page is the only client: clean up through it
  if ((await dev(page, "state").getAttribute("data-state")) === "ready") await deleteBenchKeys(page, made);
});

async function save(page, key) {
  await setKey(page, key);
  made.push(key);
  await dev(page, "save").click();
  await expect(dev(page, "note")).toContainText(`saved key=${key}`, { timeout: 15000 });
}

test("board store: save, list, reload the page, open: the same record bytes", async ({ page }) => {
  const key = benchKey("rt");
  await editTeeth(page, 24);
  await save(page, key);
  const bytes = await docRecordHex(page);
  await expect(row(page, key)).toHaveCount(1);
  await page.reload();
  await expect(page.getByTestId("status")).toHaveText("Ok");
  await connectTo(page, BOARD_URL);
  await allKeys(page);
  await row(page, key).click();
  await dev(page, "open").click();
  await expect(dev(page, "note")).toContainText(`opened key=${key}`, { timeout: 15000 });
  expect(await docRecordHex(page)).toBe(bytes);
});

test("board store: the same key twice replaces, the count does not grow", async ({ page }) => {
  const key = benchKey("rep");
  await save(page, key);
  const n1 = Number(await dev(page, "count").getAttribute("data-total"));
  await editTeeth(page, 30);
  await save(page, key);
  expect(Number(await dev(page, "count").getAttribute("data-total"))).toBe(n1);
  await expect(row(page, key)).toHaveCount(1);
});

test("board store: delete removes the record and the list no longer holds it", async ({ page }) => {
  const key = benchKey("del");
  await save(page, key);
  await row(page, key).click();
  await dev(page, "delete").click();
  await expect(dev(page, "note")).toContainText(`deleted key=${key}`, { timeout: 15000 });
  await expect(row(page, key)).toHaveCount(0);
  const keys = await allKeys(page);
  expect(keys).not.toContain(key);
});

test("board store: the library pages are consistent and keys are unique", async ({ page }) => {
  const keys = await allKeys(page);
  expect(new Set(keys).size).toBe(keys.length);
  const total = Number(await dev(page, "count").getAttribute("data-total"));
  expect(keys.length).toBe(total);
});

test("board store: backup of the bench records, delete, restore: the same records", async ({ page }, testInfo) => {
  const a = benchKey("bka"), b = benchKey("bkb");
  await editTeeth(page, 22);
  await save(page, a);
  await editTeeth(page, 28);
  await save(page, b);
  const [dl] = await Promise.all([page.waitForEvent("download"), dev(page, "backup").click()]);
  const doc = JSON.parse(fs.readFileSync(await dl.path(), "utf8"));
  expect(doc.format).toBe("siggen-backup");
  // restore only the bench records: the file given back holds nothing else
  const mine = doc.records.filter((r) => r.key === a || r.key === b);
  expect(mine.length).toBe(2);
  const file = testInfo.outputPath("bench_only_backup.json");
  fs.writeFileSync(file, JSON.stringify({ ...doc, records: mine }));
  await deleteBenchKeys(page, [a, b]);
  expect(await allKeys(page)).not.toContain(a);
  await dev(page, "restore-file").setInputFiles(file);
  await expect(dev(page, "note")).toContainText("restored 2 of 2", { timeout: 20000 });
  const keys = await allKeys(page);
  expect(keys).toContain(a);
  expect(keys).toContain(b);
  await dev(page, "refresh").click();
  const [dl2] = await Promise.all([page.waitForEvent("download"), dev(page, "backup").click()]);
  const doc2 = JSON.parse(fs.readFileSync(await dl2.path(), "utf8"));
  for (const k of [a, b]) expect(doc2.records.find((r) => r.key === k).rec).toBe(doc.records.find((r) => r.key === k).rec);
});

test("board store: apply of a stored key is played and reported", async ({ page }) => {
  if (await dev(page, "apply-stored").isDisabled() && (await dev(page, "apply").isDisabled())) {
    await expect(dev(page, "live")).toBeDisabled();       // C-FW2: no playback on this board
    return;
  }
  const key = benchKey("ap");
  await save(page, key);
  await row(page, key).click();
  await dev(page, "apply-stored").click();
  await expect(dev(page, "status")).toHaveAttribute("data-key", key, { timeout: 10000 });
  await expect(dev(page, "status")).toHaveAttribute("data-scratch", "false");
});
