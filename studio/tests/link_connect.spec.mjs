// Link specs: connect, capabilities, protocol-1 device, refused connections (plan 20, section 6.8).
// The page is the only client of the simulator; this file opens no socket.
import { test, expect } from "./sim_device.mjs";
import { connectTo, dev, shot, editTeeth } from "./helpers.mjs";

const NINE = ["hello", "profile.put", "profile.get", "profile.list", "profile.delete", "profile.apply", "profile.status", "profile.compile", "phase.set"];

test.beforeEach(async ({ page }) => {
  await page.goto("/");
  await expect(page.getByTestId("status")).toHaveText("Ok");
});

test("before CONNECT every device control is off and the state is idle", async ({ page }) => {
  await expect(dev(page, "state")).toHaveText("idle");
  await expect(dev(page, "connect")).toBeEnabled();
  await expect(dev(page, "disconnect")).toBeDisabled();
  for (const id of ["save", "open", "delete", "refresh", "apply", "live", "compare", "edges", "backup", "restore", "phase-0", "phase-1", "phase-2"]) {
    await expect(dev(page, id), id).toBeDisabled();
  }
  await expect(dev(page, "url")).toHaveValue("ws://127.0.0.1:3334/ws");
});

test("hello: capabilities are shown and every verb of protocol 2 is offered", async ({ page, sim }, testInfo) => {
  await connectTo(page, sim.url);
  const caps = dev(page, "caps");
  await expect(caps).toContainText("board=host_sim");
  await expect(caps).toContainText("fw=sim-1");
  await expect(caps).toContainText("proto=2");
  await expect(caps).toHaveAttribute("data-ui-class", "headless");
  const verbs = (await caps.getAttribute("data-verbs")).split(" ");
  for (const v of NINE) expect(verbs, v).toContain(v);
  await expect(dev(page, "status")).toHaveText("nothing applied");
  await expect(dev(page, "count")).toHaveText("0 of 0");
  await expect(dev(page, "disconnect")).toBeEnabled();
  await expect(dev(page, "connect")).toBeDisabled();
  await shot(page, testInfo, "link_connected.png");
});

for (const cls of ["headless", "compact", "expanded"]) {
  test.describe(`ui_class ${cls}`, () => {
    test.use({ simOpts: { args: ["--ui-class", cls] } });
    test(`hello reports ui_class ${cls} and the controls follow the features`, async ({ page, sim }) => {
      await connectTo(page, sim.url);
      await expect(dev(page, "caps")).toHaveAttribute("data-ui-class", cls);
      await expect(dev(page, "caps")).toContainText(`ui=${cls}`);
      for (const id of ["save", "refresh", "apply", "live", "compare", "edges", "backup", "restore", "phase-0", "phase-1", "phase-2"]) {
        await expect(dev(page, id), id).toBeEnabled();
      }
      // Nothing is selected yet, so the controls that need a row stay off.
      for (const id of ["open", "delete", "apply-stored"]) await expect(dev(page, id), id).toBeDisabled();
    });
  });
}

test.describe("protocol-1 device", () => {
  test.use({ simOpts: { args: ["--proto1"] } });
  test("no caps within 1.5 s: state proto1, profile controls off, the editor still works", async ({ page, sim }, testInfo) => {
    await connectTo(page, sim.url, "proto1");
    await expect(dev(page, "error")).toContainText("protocol-1 device");
    await expect(dev(page, "error")).toHaveAttribute("data-code", "PROTO1");
    for (const id of ["save", "refresh", "apply", "compare", "edges", "backup", "restore"]) {
      await expect(dev(page, id), id).toBeDisabled();
    }
    await expect(dev(page, "disconnect")).toBeEnabled();
    await editTeeth(page, 24);
    await expect(page.getByTestId("ch0-teeth")).toHaveValue("24");
    await shot(page, testInfo, "link_proto1.png");
  });
});

test("a closed port: state lost, the reason is shown, CONNECT is available again", async ({ page }) => {
  await connectTo(page, "ws://127.0.0.1:1/ws", "lost");
  await expect(dev(page, "error")).toContainText("cannot connect");
  await expect(dev(page, "connect")).toBeEnabled();
  await expect(dev(page, "save")).toBeDisabled();
});

test("a malformed address is refused without a page error", async ({ page }) => {
  const errors = [];
  page.on("pageerror", (e) => errors.push(String(e)));
  await connectTo(page, "ftp://127.0.0.1/ws", "lost");
  await expect(dev(page, "error")).toContainText("bad address");
  expect(errors).toEqual([]);
});

test("DISCONNECT returns to idle, controls go off, CONNECT works again", async ({ page, sim }) => {
  await connectTo(page, sim.url);
  await dev(page, "disconnect").click();
  await expect(dev(page, "state")).toHaveAttribute("data-state", "idle");
  await expect(dev(page, "save")).toBeDisabled();
  await expect(dev(page, "connect")).toBeEnabled();
  await dev(page, "connect").click();
  await expect(dev(page, "state")).toHaveAttribute("data-state", "ready");
});

test("the Origin of the page is accepted and the greeting frames do not disturb the page", async ({ page, sim }) => {
  const errors = [];
  page.on("pageerror", (e) => errors.push(String(e)));
  page.on("console", (m) => { if (m.type() === "error") errors.push(m.text()); });
  await connectTo(page, sim.url);
  await page.waitForTimeout(500);              // a few tel frames (8 Hz) arrive
  await expect(dev(page, "state")).toHaveAttribute("data-state", "ready");
  expect(errors).toEqual([]);
});
