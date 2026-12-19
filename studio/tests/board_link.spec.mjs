// Board specs (project link-board): the Studio page against a real board, plan 20 sections 6.8, 20.4 and 20.6.
// Run: STUDIO_DEVICE_URL=ws://<ip>:3334/ws npx playwright test --project=link-board
// Without that variable every test is skipped; a skip is never reported as a pass. The page is the only client.
import { test, expect } from "@playwright/test";
import { BOARD_URL, BOARD_SKIP_REASON, connectTo, dev, editTeeth, summaryOf, docRecordHex } from "./helpers.mjs";

test.skip(!BOARD_URL, BOARD_SKIP_REASON);

const NINE = ["hello", "profile.put", "profile.get", "profile.list", "profile.delete", "profile.apply", "profile.status", "profile.compile", "phase.set"];
const BOARDS = ["jc4827w543", "waveshare_p4_10in", "host_sim"];

test.beforeEach(async ({ page }) => {
  await page.goto("/");
  await expect(page.getByTestId("status")).toHaveText("Ok");
  await connectTo(page, BOARD_URL);
  await expect(dev(page, "error")).toHaveText("");
});

const features = async (page) => (await dev(page, "caps").getAttribute("data-verbs")) || "";

test("board: hello gives protocol-2 capabilities with every verb", async ({ page }) => {
  const caps = dev(page, "caps");
  await expect(caps).toHaveAttribute("data-proto", "2");
  const board = await caps.getAttribute("data-board");
  expect(BOARDS, `board ${board}`).toContain(board);
  expect(["headless", "compact", "expanded"]).toContain(await caps.getAttribute("data-ui-class"));
  const verbs = (await features(page)).split(" ");
  for (const v of NINE) expect(verbs, v).toContain(v);
  console.log(`board spec: ${await caps.textContent()}`);
});

test("board: the status read at connect is shown without an error", async ({ page }) => {
  await expect(dev(page, "status")).toHaveText(/nothing applied|key=/);
  await expect(dev(page, "error")).toHaveText("");
});

test("board: the library list and its count agree", async ({ page }) => {
  await dev(page, "refresh").click();
  const count = dev(page, "count");
  const shown = Number(await count.getAttribute("data-shown"));
  const total = Number(await count.getAttribute("data-total"));
  expect(shown).toBeLessThanOrEqual(total);
  expect(shown).toBeLessThanOrEqual(32);                       // list_page
  await expect(dev(page, "list").locator("li")).toHaveCount(shown);
});

test("board: profile.compile returns the edge list the module computes", async ({ page }) => {
  await dev(page, "edges").click();
  const ov = dev(page, "overlay");
  const sum = await summaryOf(page);
  await expect(ov).toHaveAttribute("data-events", String(sum.events), { timeout: 10000 });
  await expect(ov).toHaveAttribute("data-ecrc", sum.crc);
  await expect(ov.locator("svg")).toHaveCount(3);
});

test("board: apply (scratch) and COMPARE agree, or the board says UNSUPPORTED", async ({ page }) => {
  const play = await dev(page, "apply").isEnabled();
  if (!play) {
    // C-FW2: the board does not play profiles yet; the controls are off and nothing pretends otherwise.
    await expect(dev(page, "apply")).toBeDisabled();
    await expect(dev(page, "live")).toBeDisabled();
    return;
  }
  await dev(page, "apply").click();
  const st = dev(page, "status");
  await expect(st).toHaveAttribute("data-applied", "true", { timeout: 10000 });
  const sum = await summaryOf(page);
  await expect(st).toHaveAttribute("data-ecrc", sum.crc);
  await dev(page, "compare").click();
  await expect(dev(page, "compare-out")).toHaveAttribute("data-result", "match", { timeout: 10000 });
  await editTeeth(page, 24);
  await dev(page, "compare").click();
  await expect(dev(page, "compare-out")).toHaveAttribute("data-result", "mismatch");
});

test("board: phase.set is absolute and read back", async ({ page }) => {
  if (await dev(page, "apply").isDisabled()) {
    await expect(dev(page, "phase-0")).toBeDisabled();
    return;
  }
  await dev(page, "apply").click();
  await expect(dev(page, "status")).toHaveAttribute("data-applied", "true", { timeout: 10000 });
  for (let i = 0; i < 2; i++) {
    await dev(page, "phase-0").fill("90");
    await dev(page, "phase-0").press("Enter");
    await expect(dev(page, "status")).toHaveAttribute("data-p0", "16384", { timeout: 10000 });
  }
  await dev(page, "phase-0").fill("0");
  await dev(page, "phase-0").press("Enter");
  await expect(dev(page, "status")).toHaveAttribute("data-p0", "0", { timeout: 10000 });
});

test("board: DISCONNECT then CONNECT again by hand, the document is untouched", async ({ page }) => {
  await editTeeth(page, 26);
  const before = await docRecordHex(page);
  await dev(page, "disconnect").click();
  await expect(dev(page, "state")).toHaveAttribute("data-state", "idle");
  await expect(dev(page, "save")).toBeDisabled();
  await connectTo(page, BOARD_URL);
  expect(await docRecordHex(page)).toBe(before);
});
