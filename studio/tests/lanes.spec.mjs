import { test, expect } from "@playwright/test";
import fs from "node:fs";
import path from "node:path";
import { opsFixture, profileFixture, goldenDir, rows, fromHex } from "./fixtures.mjs";
import { openBytes, saveBytes, driveOp } from "./helpers.mjs";

const drags = rows(opsFixture, "drags").filter((r) => r.page);
const pageOps = rows(opsFixture, "ops").filter((r) => r.page);

test.beforeEach(async ({ page }) => {
  await page.goto("/");
  await expect(page.getByTestId("status")).toHaveText("Ok");
});

// Pointer path on a lane: pixel x is raw / 64 on a 1024 px plot.
async function dragLane(page, ch, down, up) {
  const box = await page.getByTestId(`lane-${ch}`).boundingBox();
  const y = box.y + box.height / 2;
  await page.mouse.move(box.x + down / 64, y);
  await page.mouse.down();
  await page.mouse.move(box.x + (down + up) / 128, y, { steps: 3 });
  await page.mouse.move(box.x + up / 64, y, { steps: 3 });
  await page.mouse.up();
}

test("P5 inventory: the fixture has 16 page drags, 10 of them free", () => {
  expect(drags.length).toBe(16);
  expect(drags.filter((r) => r.snap === 0).length).toBe(10);
});

const toolIds = ["tool-paint-high", "tool-paint-low", "tool-move-edge"];
for (const row of drags) {
  test(`P5 drag ${row.name}: mouse path, status ${row.status_name}, save equals the expected text`, async ({ page }) => {
    await openBytes(page, "in.json", fromHex(row.in_json_hex));
    await expect(page.getByTestId("status")).toHaveText("Ok");
    await page.getByTestId(toolIds[row.tool]).check();
    await page.getByTestId("snap").selectOption(String(row.snap));
    await dragLane(page, row.ch, row.down, row.up);
    await expect(page.getByTestId("status")).toHaveText(row.status_name);
    expect((await saveBytes(page)).bytes.equals(fromHex(row.out_json_hex))).toBe(true);
    // One release is one operation: a single undo returns to the opened text.
    if (row.can_undo === 1) {
      await page.getByTestId("btn-undo").click();
      expect((await saveBytes(page)).bytes.equals(fromHex(row.in_json_hex))).toBe(true);
      await expect(page.getByTestId("btn-undo")).toBeDisabled();
    } else {
      await expect(page.getByTestId("btn-undo")).toBeDisabled();
    }
  });
}

test("P5 a drag that never releases sends nothing; the release sends exactly one operation", async ({ page }) => {
  const row = drags.find((r) => r.name === "page_paint_high_free");
  await openBytes(page, "in.json", fromHex(row.in_json_hex));
  const box = await page.getByTestId("lane-1").boundingBox();
  const y = box.y + box.height / 2;
  await page.mouse.move(box.x + row.down / 64, y);
  await page.mouse.down();
  await page.mouse.move(box.x + row.up / 64, y, { steps: 5 });
  await expect(page.getByTestId("btn-undo")).toBeDisabled();
  await page.mouse.up();
  await expect(page.getByTestId("btn-undo")).toBeEnabled();
  await page.getByTestId("btn-undo").click();
  await expect(page.getByTestId("btn-undo")).toBeDisabled();
});

test("P5 hit-test: the move tool marks an edge within the tolerance and no other place", async ({ page }) => {
  const row = drags.find((r) => r.name === "page_move_edge_free");
  await openBytes(page, "in.json", fromHex(row.in_json_hex));
  await page.getByTestId("tool-move-edge").check();
  const lane = page.getByTestId(`lane-${row.ch}`);
  const box = await lane.boundingBox();
  const y = box.y + box.height / 2;
  const hover = lane.locator(".hover");
  await page.mouse.move(box.x + row.down / 64, y);
  await expect(hover).not.toHaveAttribute("hidden", "");
  const miss = drags.find((r) => r.name === "page_move_miss");
  await page.mouse.move(box.x + miss.down / 64, y);
  await expect(hover).toHaveAttribute("hidden", "");
});

test("P7 every lane plot is 1024 px wide", async ({ page }) => {
  for (let c = 0; c < 3; c++) {
    const box = await page.getByTestId(`lane-${c}`).boundingBox();
    expect(box.width).toBe(1024);
    expect(box.height).toBeGreaterThan(10);
  }
});

test("P8 screenshots of four states", async ({ page }, testInfo) => {
  const shots = [];
  const shot = async (name) => {
    const f = testInfo.outputPath(`${name}.png`);
    await page.screenshot({ path: f, fullPage: true });
    shots.push(f);
    await testInfo.attach(name, { path: f, contentType: "image/png" });
  };
  await shot("01-default");
  const paint = drags.find((r) => r.name === "page_paint_high_free");
  await openBytes(page, "in.json", fromHex(paint.in_json_hex));
  await dragLane(page, paint.ch, paint.down, paint.up);
  await shot("02-after-paint");
  const golden = rows(profileFixture, "golden").find((r) => r.name === "three_channels");
  await openBytes(page, "g.json", fs.readFileSync(path.join(goldenDir, `${golden.name}.json`)));
  await shot("03-three-channels-vr");
  const fine = pageOps.find((r) => r.name === "min_crank_1001_1002");
  await openBytes(page, "in.json", fromHex(fine.in_json_hex));
  await driveOp(page, fine);
  await expect(page.getByTestId("status")).toHaveText("TooFine");
  await shot("04-too-fine");
  for (const f of shots) expect(fs.statSync(f).size).toBeGreaterThan(1000);
});

test("P10b a loaded profile with a VR finding: status Ok, summary names the VR result as a warning", async ({ page }) => {
  const golden = rows(profileFixture, "golden").find((r) => r.name === "three_channels");
  expect(golden.summary).not.toContain("vr=Ok");
  await openBytes(page, "g.json", fs.readFileSync(path.join(goldenDir, `${golden.name}.json`)));
  await expect(page.getByTestId("summary")).toHaveText(golden.summary);
  await expect(page.getByTestId("summary")).toHaveClass(/warn/);
  // The open itself is accepted: the status is the module's answer to the load, the VR result is
  // in the summary (a warning).
  await expect(page.getByTestId("status")).toHaveText("Ok");
});
