import { test, expect } from "@playwright/test";
import fs from "node:fs";
import path from "node:path";
import { goldenDir, profileFixture, opsFixture, rows, fromHex } from "./fixtures.mjs";

const golden = rows(profileFixture, "golden");
const rejects = rows(profileFixture, "reject");

async function openBytes(page, name, bytes) {
  await page.getByTestId("file-input").setInputFiles({ name, mimeType: "application/json", buffer: Buffer.from(bytes) });
}

async function saveBytes(page) {
  const [dl] = await Promise.all([page.waitForEvent("download"), page.getByTestId("btn-save").click()]);
  return { name: dl.suggestedFilename(), bytes: fs.readFileSync(await dl.path()) };
}

// Distinct x positions (in module units) where a preview lane changes level.
async function previewTransitions(page) {
  return page.getByTestId("preview").evaluate((el) => {
    const xs = new Set();
    for (const line of el.querySelectorAll("polyline")) {
      const pts = line.getAttribute("points").split(" ").map((p) => p.split(",").map(Number));
      for (let i = 1; i < pts.length; i++) {
        if (pts[i][0] === pts[i - 1][0] && pts[i][1] !== pts[i - 1][1]) xs.add(pts[i][0]);
      }
    }
    return [...xs].sort((a, b) => a - b);
  });
}

test.beforeEach(async ({ page }) => {
  await page.goto("/");
  await expect(page.getByTestId("status")).toHaveText("Ok");
});

for (const row of golden) {
  test(`P2 golden ${row.name}: open, summary, preview, save equals the file`, async ({ page }) => {
    const file = path.join(goldenDir, `${row.name}.json`);
    const original = fs.readFileSync(file);
    expect(original.equals(fromHex(row.json_hex))).toBe(true);   // the fixture's own two forms agree
    await openBytes(page, `${row.name}.json`, original);
    await expect(page.getByTestId("status")).toHaveText("Ok");
    // The fixture rows carry the page's exact text, built from events, crc, min gap, vr and fine.
    await expect(page.getByTestId("summary")).toHaveText(row.summary);
    expect(row.summary).toContain(`events=${row.events} `);
    expect(row.summary).toContain(`vr=${row.vr_name} `);
    expect(row.summary.endsWith(`fine=${row.fine}`)).toBe(true);
    // Preview: three lanes; with two or more events every event is one level change on some lane.
    await expect(page.getByTestId("preview").locator("polyline")).toHaveCount(3);
    await expect(page.getByTestId("preview")).toHaveAttribute("data-events", String(row.events));
    if (row.events >= 2) {
      const xs = await previewTransitions(page);
      expect(xs.length).toBe(row.events);
    }
    const saved = await saveBytes(page);
    expect(saved.bytes.equals(original)).toBe(true);
    const key = JSON.parse(original.toString("utf8")).key;
    expect(saved.name).toBe(`${key}.profile.json`);
  });
}

// five reject rows spread over the file, one test each
const picks = [0, 1, 2, 3, 4].map((k) => rejects[Math.floor((k * (rejects.length - 1)) / 4)]);
for (const row of picks) {
  test(`P3 reject ${row.name}: status ${row.status_name}, the next save is unchanged`, async ({ page }) => {
    const base = fs.readFileSync(path.join(goldenDir, "three_channels.json"));
    await openBytes(page, "base.json", base);
    await expect(page.getByTestId("status")).toHaveText("Ok");
    const before = await saveBytes(page);
    expect(before.bytes.equals(base)).toBe(true);
    const summaryBefore = await page.getByTestId("summary").textContent();

    await openBytes(page, "bad.json", fromHex(row.json_hex));
    await expect(page.getByTestId("status")).toHaveText(row.status_name);
    await expect(page.getByTestId("summary")).toHaveText(summaryBefore);
    const after = await saveBytes(page);
    expect(after.bytes.equals(before.bytes)).toBe(true);
  });
}

test("P9 a 100 KB file: JsonTooLong, the next save is unchanged, undo and redo still work", async ({ page }) => {
  const op = rows(opsFixture, "ops").find((r) => r.page && r.status === 0 && r.name === "en_cam1");
  expect(op).toBeTruthy();
  const inJson = fromHex(op.in_json_hex);
  const outJson = fromHex(op.out_json_hex);
  expect(inJson.equals(outJson)).toBe(false);

  await openBytes(page, "in.json", inJson);
  await expect(page.getByTestId("status")).toHaveText("Ok");
  await page.getByTestId(`ch${op.ch}-enabled`).check();
  await expect(page.getByTestId("status")).toHaveText(op.status_name);
  await expect(page.getByTestId("btn-undo")).toBeEnabled();
  const previous = await saveBytes(page);
  expect(previous.bytes.equals(outJson)).toBe(true);

  await openBytes(page, "huge.json", Buffer.alloc(100 * 1024, 0x20));
  await expect(page.getByTestId("status")).toHaveText("JsonTooLong");
  const after = await saveBytes(page);
  expect(after.bytes.equals(previous.bytes)).toBe(true);

  await page.getByTestId("btn-undo").click();
  expect((await saveBytes(page)).bytes.equals(inJson)).toBe(true);
  await page.getByTestId("btn-redo").click();
  expect((await saveBytes(page)).bytes.equals(outJson)).toBe(true);
  // the keyboard forms
  await page.keyboard.press("Control+z");
  expect((await saveBytes(page)).bytes.equals(inJson)).toBe(true);
  await page.keyboard.press("Control+y");
  expect((await saveBytes(page)).bytes.equals(outJson)).toBe(true);
});
