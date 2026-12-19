import { test, expect } from "@playwright/test";
import { opsFixture, rows, fromHex } from "./fixtures.mjs";
import { openBytes, saveBytes, driveOp } from "./helpers.mjs";

const pageOps = rows(opsFixture, "ops").filter((r) => r.page);
const sessions = rows(opsFixture, "sessions").filter((r) => r.page);

test.beforeEach(async ({ page }) => {
  await page.goto("/");
  await expect(page.getByTestId("status")).toHaveText("Ok");
});

test("P4 inventory: the fixture has page rows for the panel", () => {
  expect(pageOps.length).toBe(24);
  expect(sessions.length).toBe(2);
});

for (const row of pageOps) {
  test(`P4 op ${row.name}: controls, status ${row.status_name}, save equals the expected text`, async ({ page }) => {
    await openBytes(page, "in.json", fromHex(row.in_json_hex));
    await expect(page.getByTestId("status")).toHaveText("Ok");
    await driveOp(page, row);
    await expect(page.getByTestId("status")).toHaveText(row.status_name);
    const out = await saveBytes(page);
    expect(out.bytes.equals(fromHex(row.out_json_hex))).toBe(true);
  });
}

test("P4 new: btn-new starts the default profile and clears the history", async ({ page }) => {
  const op = pageOps.find((r) => r.name === "teeth_36");
  await openBytes(page, "in.json", fromHex(op.in_json_hex));
  await driveOp(page, op);
  await expect(page.getByTestId("btn-undo")).toBeEnabled();
  await page.getByTestId("btn-new").click();
  await expect(page.getByTestId("status")).toHaveText("Ok");
  await expect(page.getByTestId("btn-undo")).toBeDisabled();
  await expect(page.getByTestId("ch0-teeth")).toHaveValue("60");
  await expect(page.getByTestId("key")).toHaveValue("untitled");
});

for (const s of sessions) {
  test(`P6 session ${s.name}: every step through the controls, undo to the start, redo to the end`, async ({ page }) => {
    await openBytes(page, "in.json", fromHex(s.in_json_hex));
    await expect(page.getByTestId("status")).toHaveText("Ok");
    // Chromium refuses the 12th download of a page, so the saved text is compared at the end of
    // every run of equal steps (and the last step); every step checks the two history buttons.
    const last = s.steps.length - 1;
    for (let n = 0; n <= last; n++) {
      const step = s.steps[n];
      if (step.do === "op") {
        await driveOp(page, step);
      } else {
        const btn = page.getByTestId(step.do === "undo" ? "btn-undo" : "btn-redo");
        if (step.ok === 1) await btn.click();
        else await expect(btn).toBeDisabled();
      }
      await expect(page.getByTestId("btn-undo"), `step ${n + 1}`).toBeEnabled({ enabled: step.can_undo === 1 });
      await expect(page.getByTestId("btn-redo"), `step ${n + 1}`).toBeEnabled({ enabled: step.can_redo === 1 });
      if (n === last || s.steps[n + 1].do !== step.do) {
        const got = await saveBytes(page);
        expect(got.bytes.equals(fromHex(step.json_hex)), `step ${n + 1} ${step.do}`).toBe(true);
      }
    }
  });
}

for (const name of ["min_crank_1001_1002", "min_crank_1000_1002"]) {
  test(`P10 ${name}: TooFine shows in status, the profile is unchanged, no history entry`, async ({ page }) => {
    const row = pageOps.find((r) => r.name === name);
    expect(row.status_name).toBe("TooFine");
    await openBytes(page, "in.json", fromHex(row.in_json_hex));
    await expect(page.getByTestId("btn-undo")).toBeDisabled();
    await driveOp(page, row);
    await expect(page.getByTestId("status")).toHaveText("TooFine");
    await expect(page.getByTestId("status")).toHaveClass(/warn/);
    await expect(page.getByTestId("btn-undo")).toBeDisabled();
    expect((await saveBytes(page)).bytes.equals(fromHex(row.in_json_hex))).toBe(true);
  });
}
