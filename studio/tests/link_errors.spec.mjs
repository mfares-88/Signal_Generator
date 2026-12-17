// Link specs: every error code a page action can cause is shown in dev-error (plan 20, section 6.8).
// BAD_KEY, BAD_RECORD, TOO_LARGE, UNKNOWN_VERB and BAD_FRAME cannot be caused: the editor module refuses such a
// document before anything is sent (the first test pins that), and the page sends only listed verbs.
import { test, expect } from "./sim_device.mjs";
import { connectTo, dev, row, shot, editTeeth, setKey } from "./helpers.mjs";

async function ready(page, sim) {
  await page.goto("/");
  await expect(page.getByTestId("status")).toHaveText("Ok");
  await connectTo(page, sim.url);
}
const error = (page) => dev(page, "error");
async function expectCode(page, code, text) {
  await expect(error(page)).toHaveAttribute("data-code", code);
  await expect(error(page)).toContainText(code);
  if (text) await expect(error(page)).toContainText(text);
}

test("a key the device would refuse never leaves the editor: the module says BadKey and the saved key is unchanged", async ({ page, sim }) => {
  await ready(page, sim);
  await setKey(page, "a b");
  await expect(page.getByTestId("status")).toHaveText("BadKey");
  await dev(page, "save").click();
  await expect(dev(page, "note")).toContainText("saved key=untitled");
  await expect(error(page)).toHaveText("");
});

test("NOT_FOUND: opening a row that is gone from the device", async ({ page, sim }, testInfo) => {
  await sim.load("pack_3.sgpk");
  await ready(page, sim);
  await dev(page, "list").locator("li").first().click();
  await sim.reset();
  await dev(page, "open").click();
  await expectCode(page, "NOT_FOUND", "profile.get");
  await shot(page, testInfo, "link_error.png");
});

test("NOT_FOUND: deleting a row twice", async ({ page, sim }) => {
  await sim.load("pack_3.sgpk");
  await ready(page, sim);
  await dev(page, "list").locator("li").first().click();
  await sim.reset();
  await dev(page, "delete").click();
  await expectCode(page, "NOT_FOUND", "profile.delete");
});

test("NO_PROFILE: phase.set before anything is applied", async ({ page, sim }) => {
  await ready(page, sim);
  await dev(page, "phase-0").fill("10");
  await dev(page, "phase-0").press("Enter");
  await expectCode(page, "NO_PROFILE", "phase.set");
});

test("BAD_ARGS: phase.set for a channel the applied profile does not use", async ({ page, sim }) => {
  await ready(page, sim);
  await dev(page, "apply").click();
  await expect(dev(page, "status")).toHaveAttribute("data-applied", "true");
  await dev(page, "phase-1").fill("10");
  await dev(page, "phase-1").press("Enter");
  await expectCode(page, "BAD_ARGS", "phase.set");
});

test.describe("a store of three records", () => {
  test.use({ simOpts: { args: ["--records", "3"] } });
  test("STORE_FULL: the fourth record is refused, the first three stay", async ({ page, sim }) => {
    await ready(page, sim);
    for (const k of ["r1", "r2", "r3"]) {
      await setKey(page, k);
      await dev(page, "save").click();
      await expect(dev(page, "note")).toContainText(`saved key=${k}`);
    }
    await setKey(page, "r4");
    await dev(page, "save").click();
    await expectCode(page, "STORE_FULL", "profile.put");
    await expect(dev(page, "count")).toHaveText("3 of 3");
    await expect(row(page, "r4")).toHaveCount(0);
    // replacing an existing key is still possible
    await setKey(page, "r2");
    await editTeeth(page, 24);
    await dev(page, "save").click();
    await expect(dev(page, "note")).toContainText("saved key=r2");
  });
});

test("STORE_IO: a failed sync is reported, the next save works", async ({ page, sim }) => {
  await ready(page, sim);
  await sim.failSync(1);
  await dev(page, "save").click();
  await expectCode(page, "STORE_IO", "profile.put");
  await expect(dev(page, "count")).toHaveText("0 of 0");
  await dev(page, "save").click();
  await expect(dev(page, "note")).toContainText("saved key=untitled");
  await expect(error(page)).toHaveText("");
});

test("STORE_DAMAGED: a damaged pack refuses a write and says so", async ({ page, sim }) => {
  await sim.load("pack_3.sgpk");
  await ready(page, sim);
  await sim.damage();
  await dev(page, "save").click();
  await expectCode(page, "STORE_DAMAGED", "profile.put");
});

test.describe("a device that compiles at most 64 edges", () => {
  test.use({ simOpts: { args: ["--events-max", "64"] } });
  test("TOO_MANY_EVENTS: apply and the edge overlay say so", async ({ page, sim }) => {
    await ready(page, sim);
    await dev(page, "apply").click();
    await expectCode(page, "TOO_MANY_EVENTS", "profile.apply");
    await dev(page, "edges").click();
    await expectCode(page, "TOO_MANY_EVENTS", "profile.compile");
    await editTeeth(page, 8);                              // a small profile fits
    await dev(page, "apply").click();
    await expect(dev(page, "status")).toHaveAttribute("data-applied", "true");
    await expect(error(page)).toHaveText("");
  });
});

test("an error is cleared by the next action and does not stop the page", async ({ page, sim }) => {
  await ready(page, sim);
  await dev(page, "phase-0").fill("10");
  await dev(page, "phase-0").press("Enter");
  await expectCode(page, "NO_PROFILE");
  await dev(page, "apply").click();
  await expect(error(page)).toHaveText("");
  await expect(dev(page, "status")).toHaveAttribute("data-applied", "true");
});

test("a refused edit leaves the document intact and the link keeps working", async ({ page, sim }) => {
  await ready(page, sim);
  await editTeeth(page, 100000);                    // BadTeeth: the document keeps its old value
  await expect(page.getByTestId("status")).toHaveText("BadTeeth");
  await expect(page.getByTestId("ch0-teeth")).toHaveValue("60");
  await dev(page, "apply").click();
  await expect(dev(page, "status")).toHaveAttribute("data-applied", "true");
});
