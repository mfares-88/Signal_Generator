// Link specs: disconnect, timeout, lost link, restart (plan 20, section 6.8). The page opens the WebSocket;
// the test only sits between the page and the simulator with Playwright's routeWebSocket to hold replies.
import { test, expect } from "./sim_device.mjs";
import { connectTo, dev, shot, editTeeth, setKey, row, summaryOf } from "./helpers.mjs";

async function ready(page, sim) {
  await page.goto("/");
  await expect(page.getByTestId("status")).toHaveText("Ok");
  await connectTo(page, sim.url);
  await expect(dev(page, "status")).toHaveText("nothing applied");   // the first list and status requests are done
}

// Forwards everything; `gate.hold` swallows the device's acks (not tel or link), `gate.page` is the page side.
async function gated(page) {
  const gate = { hold: false, held: [], page: null, server: null };
  await page.routeWebSocket(/\/ws$/, (ws) => {
    const server = ws.connectToServer();
    gate.page = ws;
    gate.server = server;
    ws.onMessage((m) => server.send(m));
    server.onMessage((m) => {
      if (gate.hold && /"t":"ack"|"t":"prof"/.test(String(m))) { gate.held.push(m); return; }
      ws.send(m);
    });
  });
  return gate;
}

test("the simulator drops the link while idle: state lost, controls off, the document and its history stay", async ({ page, sim }, testInfo) => {
  await ready(page, sim);
  await editTeeth(page, 24);
  await expect(page.getByTestId("btn-undo")).toBeEnabled();
  await sim.drop();
  await expect(dev(page, "state")).toHaveAttribute("data-state", "lost");
  await expect(dev(page, "error")).toContainText("connection lost");
  for (const id of ["save", "refresh", "apply", "compare", "edges", "backup", "restore", "phase-0", "live"]) {
    await expect(dev(page, id), id).toBeDisabled();
  }
  await expect(dev(page, "connect")).toBeEnabled();
  await expect(page.getByTestId("ch0-teeth")).toHaveValue("24");
  await expect(page.getByTestId("btn-undo")).toBeEnabled();
  await page.getByTestId("btn-undo").click();
  await expect(page.getByTestId("ch0-teeth")).toHaveValue("60");
  await editTeeth(page, 30);                                     // the editor still edits
  await expect(page.getByTestId("ch0-teeth")).toHaveValue("30");
  await shot(page, testInfo, "link_lost.png");
});

test("the link is lost in the middle of a request: the error names the request", async ({ page, sim }) => {
  const gate = await gated(page);
  await ready(page, sim);
  gate.hold = true;
  await dev(page, "save").click();
  await expect.poll(() => gate.held.length).toBeGreaterThan(0);   // the device answered; the page did not see it
  await sim.drop();
  await expect(dev(page, "state")).toHaveAttribute("data-state", "lost");
  await expect(dev(page, "error")).toContainText("profile.put");
  await expect(dev(page, "error")).toHaveAttribute("data-code", "LOST");
  await expect(dev(page, "note")).toHaveText("");
});

test("a request with no reply fails after 3 s with TIMEOUT and the link stays up", async ({ page, sim }) => {
  const gate = await gated(page);
  await ready(page, sim);
  gate.hold = true;
  const t0 = Date.now();
  await dev(page, "save").click();
  await expect(dev(page, "error")).toHaveAttribute("data-code", "TIMEOUT", { timeout: 6000 });
  const dt = Date.now() - t0;
  expect(dt).toBeGreaterThanOrEqual(2900);
  expect(dt).toBeLessThan(5000);
  await expect(dev(page, "error")).toContainText("profile.put");
  await expect(dev(page, "state")).toHaveAttribute("data-state", "ready");
  // nothing is retried: the page sent the put once
  gate.hold = false;
  await page.waitForTimeout(500);
  await expect(dev(page, "note")).toHaveText("");
});

test("a late reply to a request that timed out is ignored", async ({ page, sim }) => {
  const gate = await gated(page);
  await ready(page, sim);
  gate.hold = true;
  await dev(page, "save").click();
  await expect(dev(page, "error")).toHaveAttribute("data-code", "TIMEOUT", { timeout: 6000 });
  for (const m of gate.held) gate.page.send(m);                    // the stale replies arrive now
  await page.waitForTimeout(300);
  await expect(dev(page, "error")).toHaveAttribute("data-code", "TIMEOUT");
  await expect(dev(page, "note")).toHaveText("");
});

test("an ack without id and a BAD_* code fails the pending request with that code", async ({ page, sim }) => {
  const gate = await gated(page);
  await ready(page, sim);
  gate.hold = true;
  await dev(page, "save").click();
  await expect.poll(() => gate.held.length).toBeGreaterThan(0);
  gate.page.send(JSON.stringify({ t: "ack", ok: false, err: "bad frame", code: "BAD_FRAME" }));
  await expect(dev(page, "error")).toHaveAttribute("data-code", "BAD_FRAME");
  await expect(dev(page, "error")).toContainText("profile.put");
  await expect(dev(page, "state")).toHaveAttribute("data-state", "ready");
});

test("an ack without id and without a BAD_* code is ignored", async ({ page, sim }) => {
  const gate = await gated(page);
  await ready(page, sim);
  gate.page.send(JSON.stringify({ t: "ack", ok: false, err: "unsupported" }));
  await page.waitForTimeout(300);
  await dev(page, "save").click();
  await expect(dev(page, "note")).toContainText("saved key=untitled");
});

test("frames the page does not know are ignored", async ({ page, sim }) => {
  const gate = await gated(page);
  const errors = [];
  page.on("pageerror", (e) => errors.push(String(e)));
  await ready(page, sim);
  gate.page.send("not json at all");
  gate.page.send(JSON.stringify({ t: "future.frame", x: [1, 2, 3] }));
  gate.page.send(JSON.stringify([1, 2]));
  gate.page.send(JSON.stringify({ t: "tel", rpm: 1 }));
  await dev(page, "save").click();
  await expect(dev(page, "note")).toContainText("saved key=untitled");
  expect(errors).toEqual([]);
});

test("after a lost link nothing is written by itself: live apply goes off, reconnect is manual", async ({ page, sim }) => {
  await ready(page, sim);
  await dev(page, "live").check();
  await sim.drop();
  await expect(dev(page, "state")).toHaveAttribute("data-state", "lost");
  await expect(dev(page, "live")).not.toBeChecked();
  await editTeeth(page, 24);                                       // an edit while lost sends nothing
  await page.waitForTimeout(800);
  await expect(dev(page, "state")).toHaveAttribute("data-state", "lost");   // and nothing reconnected
  await dev(page, "connect").click();
  await expect(dev(page, "state")).toHaveAttribute("data-state", "ready");
  await page.waitForTimeout(800);
  await expect(dev(page, "status")).toHaveText("nothing applied");  // the edit was not applied by the reconnect
  await expect(dev(page, "live")).not.toBeChecked();
});

test("the store survives a restart of the simulator", async ({ page, sim }) => {
  await ready(page, sim);
  await editTeeth(page, 26);
  await setKey(page, "durable");
  await dev(page, "save").click();
  await expect(dev(page, "note")).toContainText("saved key=durable");
  const sim2 = await sim.restart();
  sim.track(sim2);
  await expect(dev(page, "state")).toHaveAttribute("data-state", "lost");
  await connectTo(page, sim2.url);
  await expect(row(page, "durable")).toHaveCount(1);
  await row(page, "durable").click();
  await dev(page, "open").click();
  await expect(page.getByTestId("ch0-teeth")).toHaveValue("26");
  // what plays is not stored: a restart plays nothing
  await expect(dev(page, "status")).toHaveText("nothing applied");
});

test("the page is not affected when it is the editor alone: no device, edits and undo work", async ({ page }) => {
  await page.goto("/");
  await expect(page.getByTestId("status")).toHaveText("Ok");
  await editTeeth(page, 24);
  await expect((await summaryOf(page)).events).toBeGreaterThan(0);
  await page.getByTestId("btn-undo").click();
  await expect(page.getByTestId("ch0-teeth")).toHaveValue("60");
  await expect(dev(page, "state")).toHaveAttribute("data-state", "idle");
});
