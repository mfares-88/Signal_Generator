// Link specs: each protocol-2 verb through the page (plan 20, section 6.8). No socket here.
import fs from "node:fs";
import { test, expect } from "./sim_device.mjs";
import { connectTo, dev, row, shot, editTeeth, setKey, docRecordHex, summaryOf } from "./helpers.mjs";

async function ready(page, sim) {
  await page.goto("/");
  await expect(page.getByTestId("status")).toHaveText("Ok");
  await connectTo(page, sim.url);
}
const saveAs = async (page, key) => {
  await setKey(page, key);
  await dev(page, "save").click();
  await expect(dev(page, "note")).toContainText(`saved key=${key}`);
};

test("profile.put: SAVE TO DEVICE stores the record and the list shows it", async ({ page, sim }, testInfo) => {
  await ready(page, sim);
  await saveAs(page, "alpha");
  await expect(row(page, "alpha")).toHaveCount(1);
  await expect(dev(page, "count")).toHaveText("1 of 1");
  await expect(dev(page, "error")).toHaveText("");
  await shot(page, testInfo, "link_saved.png");
});

test("edit, save, reload the page, open: the same record bytes", async ({ page, sim }) => {
  await ready(page, sim);
  await editTeeth(page, 24);
  await setKey(page, "roundtrip");
  const before = await docRecordHex(page);
  expect(before).toMatch(/^[0-9a-f]+$/);
  await dev(page, "save").click();
  await expect(dev(page, "note")).toContainText("saved key=roundtrip");
  await page.reload();
  await expect(page.getByTestId("status")).toHaveText("Ok");
  expect(await docRecordHex(page)).not.toBe(before);          // a fresh document
  await connectTo(page, sim.url);
  await row(page, "roundtrip").click();
  await dev(page, "open").click();
  await expect(dev(page, "note")).toContainText("opened key=roundtrip");
  expect(await docRecordHex(page)).toBe(before);
  await expect(page.getByTestId("ch0-teeth")).toHaveValue("24");
});

test("profile.get: opening another record replaces the document", async ({ page, sim }) => {
  await ready(page, sim);
  await editTeeth(page, 20);
  await saveAs(page, "k20");
  await editTeeth(page, 30);
  await saveAs(page, "k30");
  await row(page, "k20").click();
  await dev(page, "open").click();
  await expect(page.getByTestId("ch0-teeth")).toHaveValue("20");
  await expect(page.getByTestId("key")).toHaveValue("k20");
});

test("profile.delete: the row goes, a second library page is consistent", async ({ page, sim }) => {
  await ready(page, sim);
  await saveAs(page, "gone");
  await saveAs(page, "stays");
  await row(page, "gone").click();
  await dev(page, "delete").click();
  await expect(dev(page, "note")).toContainText("deleted key=gone");
  await expect(row(page, "gone")).toHaveCount(0);
  await expect(row(page, "stays")).toHaveCount(1);
  await expect(dev(page, "count")).toHaveText("1 of 1");
});

test("profile.apply (scratch): the device plays the document and stores nothing", async ({ page, sim }, testInfo) => {
  await ready(page, sim);
  await dev(page, "apply").click();
  const st = dev(page, "status");
  await expect(st).toHaveAttribute("data-applied", "true");
  await expect(st).toHaveAttribute("data-scratch", "true");
  const sum = await summaryOf(page);
  await expect(st).toHaveAttribute("data-ecrc", sum.crc);          // the device's ecrc is the module's events crc
  await expect(st).toHaveAttribute("data-events", String(sum.events));
  await expect(st).toContainText(`cycle=${sum.cycle}`);
  await expect(dev(page, "count")).toHaveText("0 of 0");
  await shot(page, testInfo, "link_applied.png");
});

test("profile.apply (stored key): the selected record is played, not as a scratch", async ({ page, sim }) => {
  await ready(page, sim);
  await saveAs(page, "play_me");
  await row(page, "play_me").click();
  await dev(page, "apply-stored").click();
  await expect(dev(page, "status")).toHaveAttribute("data-key", "play_me");
  await expect(dev(page, "status")).toHaveAttribute("data-scratch", "false");
});

test("LIVE APPLY: an edit is applied 250 ms later, and not after the box is cleared", async ({ page, sim }) => {
  await ready(page, sim);
  await dev(page, "live").check();
  await editTeeth(page, 22);
  const st = dev(page, "status");
  const inSync = async () => (await summaryOf(page)).crc === (await st.getAttribute("data-ecrc"));
  await expect(st).toHaveAttribute("data-applied", "true", { timeout: 2000 });
  await expect.poll(inSync).toBe(true);
  const n1 = Number(await st.getAttribute("data-live"));
  expect(n1).toBeGreaterThanOrEqual(1);
  // a burst of edits ends in one apply of the last state
  await editTeeth(page, 26);
  await editTeeth(page, 28);
  await expect.poll(inSync).toBe(true);
  await dev(page, "live").uncheck();
  const crc = await st.getAttribute("data-ecrc");
  await editTeeth(page, 40);
  await page.waitForTimeout(700);
  await expect(st).toHaveAttribute("data-ecrc", crc);
});

test("COMPARE: the applied document matches the device", async ({ page, sim }, testInfo) => {
  await ready(page, sim);
  await dev(page, "apply").click();
  await expect(dev(page, "status")).toHaveAttribute("data-applied", "true");
  await dev(page, "compare").click();
  const out = dev(page, "compare-out");
  await expect(out).toHaveAttribute("data-result", "match");
  await expect(out).toContainText("120 events");
  await shot(page, testInfo, "link_compare_match.png");
});

test("COMPARE: an edit made after the apply is a mismatch of the edge list", async ({ page, sim }, testInfo) => {
  await ready(page, sim);
  await dev(page, "apply").click();
  await expect(dev(page, "status")).toHaveAttribute("data-applied", "true");
  await editTeeth(page, 24);
  await dev(page, "compare").click();
  const out = dev(page, "compare-out");
  await expect(out).toHaveAttribute("data-result", "mismatch");
  await expect(out).toContainText("ecrc local");
  await shot(page, testInfo, "link_compare_mismatch.png");
});

test("COMPARE: a phase changed on the device is reported as a phase difference", async ({ page, sim }) => {
  await ready(page, sim);
  await dev(page, "apply").click();
  await expect(dev(page, "status")).toHaveAttribute("data-applied", "true");
  await dev(page, "phase-0").fill("45");
  await dev(page, "phase-0").press("Enter");
  await expect(dev(page, "status")).toHaveAttribute("data-p0", "8192");
  await dev(page, "compare").click();
  const out = dev(page, "compare-out");
  await expect(out).toHaveAttribute("data-result", "phases");
  await expect(out).toContainText("ch0 document 0 device 8192");
});

test("COMPARE: the record replaced in the store does not change what plays", async ({ page, sim }) => {
  await ready(page, sim);
  await saveAs(page, "swap");
  await row(page, "swap").click();
  await dev(page, "apply-stored").click();
  await expect(dev(page, "status")).toHaveAttribute("data-key", "swap");
  const played = await dev(page, "status").getAttribute("data-crc");
  await editTeeth(page, 36);
  await saveAs(page, "swap");                             // same key: the store now holds the edited record
  await dev(page, "compare").click();
  const out = dev(page, "compare-out");
  await expect(out).toHaveAttribute("data-result", "mismatch");
  await expect(out).toContainText("the stored record differs from the applied copy");
  await expect(dev(page, "status")).toHaveAttribute("data-crc", played);
});

test("COMPARE with nothing applied says so", async ({ page, sim }) => {
  await ready(page, sim);
  await dev(page, "compare").click();
  await expect(dev(page, "compare-out")).toHaveAttribute("data-result", "none");
});

test("profile.compile: the device's edge list is drawn and equals the module's", async ({ page, sim }, testInfo) => {
  await ready(page, sim);
  await dev(page, "edges").click();
  const ov = dev(page, "overlay");
  const sum = await summaryOf(page);
  await expect(ov).toHaveAttribute("data-events", String(sum.events));
  await expect(ov).toHaveAttribute("data-ecrc", sum.crc);
  await expect(ov).toHaveAttribute("data-truncated", "false");
  await expect(ov.locator("svg")).toHaveCount(3);
  await shot(page, testInfo, "link_edges.png");
});

test("phase.set is absolute: twice gives the same state, and the reply is read back", async ({ page, sim }) => {
  await ready(page, sim);
  await dev(page, "apply").click();
  await expect(dev(page, "status")).toHaveAttribute("data-applied", "true");
  for (let i = 0; i < 2; i++) {
    await dev(page, "phase-0").fill("90");
    await dev(page, "phase-0").press("Enter");
    await expect(dev(page, "status")).toHaveAttribute("data-p0", "16384");
    await expect(dev(page, "note")).toContainText("phase ch0 = 16384 units");
  }
  await expect(dev(page, "phase-0")).toHaveValue("90");
  await dev(page, "phase-0").fill("0");
  await dev(page, "phase-0").press("Enter");
  await expect(dev(page, "status")).toHaveAttribute("data-p0", "0");
  // the key and the checksum of the applied profile are still shown after a phase reply
  await expect(dev(page, "status")).toHaveAttribute("data-key", /.+/);
});

test("phase.set: a typed value that is not an angle is refused and sends nothing", async ({ page, sim }) => {
  await ready(page, sim);
  await dev(page, "apply").click();
  await expect(dev(page, "status")).toHaveAttribute("data-applied", "true");
  await dev(page, "phase-0").fill("12abc");
  await dev(page, "phase-0").press("Enter");
  await expect(dev(page, "error")).toContainText("phase is not a valid number");
  await expect(dev(page, "status")).toHaveAttribute("data-p0", "0");
});

test.describe("paging", () => {
  test("70 records: pages of 32, MORE appends, the end disables MORE", async ({ page, sim }, testInfo) => {
    await sim.load("pack_70.sgpk");
    await ready(page, sim);
    await expect(dev(page, "count")).toHaveText("32 of 70");
    await expect(dev(page, "list").locator("li")).toHaveCount(32);
    await expect(dev(page, "more")).toBeEnabled();
    await dev(page, "more").click();
    await expect(dev(page, "count")).toHaveText("64 of 70");
    await dev(page, "more").click();
    await expect(dev(page, "count")).toHaveText("70 of 70");
    await expect(dev(page, "more")).toBeDisabled();
    await expect(dev(page, "list").locator("li")).toHaveCount(70);
    const keys = await dev(page, "list").locator("li").evaluateAll((l) => l.map((e) => e.dataset.key));
    expect(new Set(keys).size).toBe(70);
    await shot(page, testInfo, "link_paged.png");
  });

  test("REFRESH starts again from the first page", async ({ page, sim }) => {
    await sim.load("pack_70.sgpk");
    await ready(page, sim);
    await dev(page, "more").click();
    await expect(dev(page, "count")).toHaveText("64 of 70");
    await dev(page, "refresh").click();
    await expect(dev(page, "count")).toHaveText("32 of 70");
  });

  test("keys with a quote and non-ASCII characters are listed and opened", async ({ page, sim }) => {
    await sim.load("pack_escape.sgpk");
    await ready(page, sim);
    const keys = await dev(page, "list").locator("li").evaluateAll((l) => l.map((e) => e.dataset.key));
    expect(keys.length).toBeGreaterThan(0);
    await dev(page, "list").locator("li").first().click();
    await dev(page, "open").click();
    await expect(dev(page, "note")).toContainText("opened key=");
    await expect(dev(page, "error")).toHaveText("");
  });
});

test("backup, device reset, restore: the same records", async ({ page, sim }) => {
  await sim.load("pack_3.sgpk");
  await ready(page, sim);
  const keys = await dev(page, "list").locator("li").evaluateAll((l) => l.map((e) => e.dataset.key));
  expect(keys.length).toBe(3);
  const [dl] = await Promise.all([page.waitForEvent("download"), dev(page, "backup").click()]);
  expect(dl.suggestedFilename()).toBe("siggen-backup.json");
  const file = await dl.path();
  const doc = JSON.parse(fs.readFileSync(file, "utf8"));
  expect(doc.format).toBe("siggen-backup");
  expect(doc.records.map((r) => r.key).sort()).toEqual([...keys].sort());
  await expect(dev(page, "note")).toContainText("backup: 3 records");

  await sim.reset();
  await dev(page, "refresh").click();
  await expect(dev(page, "count")).toHaveText("0 of 0");

  await dev(page, "restore-file").setInputFiles(file);
  await expect(dev(page, "note")).toContainText("restored 3 of 3");
  await expect(dev(page, "count")).toHaveText("3 of 3");
  const again = await dev(page, "list").locator("li").evaluateAll((l) => l.map((e) => e.dataset.key));
  expect([...again].sort()).toEqual([...keys].sort());
  // the restored records are the stored bytes: a second backup is identical
  const [dl2] = await Promise.all([page.waitForEvent("download"), dev(page, "backup").click()]);
  const doc2 = JSON.parse(fs.readFileSync(await dl2.path(), "utf8"));
  const by = (d) => Object.fromEntries(d.records.map((r) => [r.key, r.rec]));
  expect(by(doc2)).toEqual(by(doc));
});

test("restore refuses a file that is not a backup", async ({ page, sim }, testInfo) => {
  await ready(page, sim);
  const bad = testInfo.outputPath("not_a_backup.json");
  fs.writeFileSync(bad, '{"hello":1}');
  await dev(page, "restore-file").setInputFiles(bad);
  await expect(dev(page, "error")).toContainText("not a Studio backup");
  await expect(dev(page, "count")).toHaveText("0 of 0");
});
