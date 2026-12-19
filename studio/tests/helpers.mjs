// Shared page helpers. Nothing here asks the module under test for an expected value.
import fs from "node:fs";
import path from "node:path";

export async function openBytes(page, name, bytes) {
  await page.getByTestId("file-input").setInputFiles({ name, mimeType: "application/json", buffer: Buffer.from(bytes) });
}

export async function saveBytes(page) {
  const [dl] = await Promise.all([page.waitForEvent("download"), page.getByTestId("btn-save").click()]);
  return { name: dl.suggestedFilename(), bytes: fs.readFileSync(await dl.path()) };
}

// Every sg_op the page sends is recorded, so a helper can prove one control action is one operation.
async function opCalls(page) {
  return page.evaluate(() => {
    const core = window.studioCore;
    if (!window.__opCalls) {
      window.__opCalls = [];
      const orig = core.op.bind(core);
      core.op = (...a) => { window.__opCalls.push(a); return orig(...a); };
      const origText = core.opText.bind(core);
      core.opText = (...a) => { window.__opCalls.push(a); return origText(...a); };
    }
    return window.__opCalls.length;
  });
}

// One control action is exactly one sg_op, as the page sends it. An action whose value equals the
// control's current value gets no change event from the browser; when the row needs that action
// (`force`), the change event is dispatched so the page still sends its operation. Without `force`
// an equal-valued control is the unchanged half of a two-argument row (the page carries the other
// half from the profile) and is not acted on.
async function act(page, kind, id, value, force) {
  const el = page.getByTestId(id);
  const same = kind === "check" ? (await el.isChecked()) === value : (await el.inputValue()) === String(value);
  if (same && !force) return;
  const before = await opCalls(page);
  if (same) {
    await el.dispatchEvent("change");
  } else if (kind === "select") {
    await el.selectOption(String(value));
  } else if (kind === "check") {
    await el.setChecked(value);
  } else {
    await el.fill(String(value));
    await el.press("Enter");
  }
  const sent = (await opCalls(page)) - before;
  if (sent !== 1) throw new Error(`${id}: one control action sent ${sent} sg_op calls, expected exactly 1`);
}
const setSelect = (page, id, v, force = true) => act(page, "select", id, v, force);
const setText = (page, id, v, force = true) => act(page, "text", id, v, force);
const setCheck = (page, id, v) => act(page, "check", id, v, true);

// Two-argument row: act on each control whose value differs; if neither differs, act on the first.
async function pair(page, kind, [idA, a], [idB, b]) {
  const cur = async (id) => (await page.getByTestId(id).inputValue());
  const diffA = (await cur(idA)) !== String(a);
  const diffB = (await cur(idB)) !== String(b);
  await act(page, kind, idA, a, !diffA && !diffB);
  await act(page, kind, idB, b, false);
}

// Run row: a select and a text control.
async function pair2(page, idT, t, idC, n) {
  const diffT = (await page.getByTestId(idT).inputValue()) !== String(t);
  const diffC = (await page.getByTestId(idC).inputValue()) !== String(n);
  await act(page, "select", idT, t, !diffT && !diffC);
  await act(page, "text", idC, n, false);
}

async function clickOne(page, id) {
  const before = await opCalls(page);
  await page.getByTestId(id).click();
  if ((await opCalls(page)) - before !== 1) throw new Error(`${id}: click did not send exactly one sg_op`);
}

// Drive one fixture operation row through the real controls. `row` has code, ch, index, a, b, c,
// text_hex and typed (decimal degrees typed for each degree argument).
export async function driveOp(page, row) {
  await driveControls(page, row);
}

async function driveControls(page, row) {
  const c = row.ch;
  const typed = row.typed || [];
  switch (row.code) {
    case 0: await setCheck(page, `ch${c}-enabled`, row.a === 1); break;
    case 1: await setSelect(page, `ch${c}-mode`, row.a); break;
    case 2: await setText(page, `ch${c}-teeth`, String(row.a)); break;
    case 3:
      await pair(page, "text", [`ch${c}-duty-num`, row.a], [`ch${c}-duty-den`, row.b]);
      break;
    case 4: await setText(page, `ch${c}-phase`, typed[0]); break;
    case 5: await setCheck(page, `ch${c}-invert`, row.a === 1); break;
    case 7:
      await pair(page, "select", [`ch${c}-sensor`, row.a], [`ch${c}-polarity`, row.b]);
      break;
    case 8: await clickOne(page, `ch${c}-run-add`); break;
    case 9:
      await pair2(page, `ch${c}-run-${row.index}-type`, row.a, `ch${c}-run-${row.index}-count`, row.b);
      break;
    case 10: await clickOne(page, `ch${c}-run-${row.index}-del`); break;
    case 12:
      await page.getByTestId(`ch${c}-paint-from`).fill(typed[0]);
      await page.getByTestId(`ch${c}-paint-to`).fill(typed[1]);
      const before = await opCalls(page);
      await page.getByTestId(row.c === 1 ? `ch${c}-paint-high` : `ch${c}-paint-low`).click();
      if ((await opCalls(page)) - before !== 1) throw new Error("paint click did not send exactly one sg_op");
      break;
    case 16:
    case 17: {
      const id = row.code === 16 ? "key" : "name";
      await act(page, "text", id, Buffer.from(row.text_hex, "hex").toString("utf8"), true);
      break;
    }
    default: throw new Error(`no control for operation code ${row.code}`);
  }
}

// ---- device link helpers (plan 20, section 6.8): the page is the only client of the simulator ----

// Types the simulator's address and presses CONNECT; waits for `state` (default ready).
export async function connectTo(page, url, state = "ready") {
  await page.getByTestId("dev-url").fill(url);
  await page.getByTestId("dev-connect").click();
  await page.getByTestId("dev-state").and(page.locator(`[data-state="${state}"]`)).waitFor({ timeout: state === "proto1" ? 8000 : 5000 });
}

// The record of the document as the module makes it (hex), the same bytes that SAVE TO DEVICE sends.
export async function docRecordHex(page) {
  return page.evaluate(() => {
    const c = window.studioCore;
    const st = c.x.sg_save_record() >>> 0;
    if (st !== 0) return `error:${c.statusName(st)}`;
    return Array.from(c.io().slice(0, c.x.sg_out_len() >>> 0), (b) => b.toString(16).padStart(2, "0")).join("");
  });
}

// An edit through the real control: channel 0 teeth.
export async function editTeeth(page, value) {
  const f = page.getByTestId("ch0-teeth");
  await f.fill(String(value));
  await f.press("Enter");
}

export async function setKey(page, key) {
  const f = page.getByTestId("key");
  await f.fill(key);
  await f.press("Enter");
}

// The summary line's numbers as the page shows them.
export async function summaryOf(page) {
  const t = await page.getByTestId("summary").textContent();
  const g = (k) => new RegExp(`${k}=(\\S+)`).exec(t)?.[1];
  return { text: t, cycle: g("cycle"), events: Number(g("events")), crc: g("crc") };
}

// A named screenshot in the Playwright output directory (the names are listed in tools/link_shots.txt).
export async function shot(page, testInfo, name) {
  await page.screenshot({ path: path.join(testInfo.project.outputDir, name), fullPage: true });
}

export const row = (page, key) => page.locator(`[data-testid="dev-row"][data-key="${key}"]`);
export const dev = (page, id) => page.getByTestId(`dev-${id}`);

// ---- real-board helpers (project link-board, plan 20 section 20.4) ----
// The board specs run only when STUDIO_DEVICE_URL=ws://<ip>:3334/ws is set; otherwise every test is skipped
// (never passed). A bench spec creates and deletes only keys that start with c20t_ (K16).
export const BOARD_URL = process.env.STUDIO_DEVICE_URL || "";
export const BOARD_SKIP_REASON = "STUDIO_DEVICE_URL is not set: board specs need a real board (ws://<ip>:3334/ws)";
export const benchKey = (tag) => `c20t_${tag}_${Date.now().toString(36)}`.slice(0, 63);

// Every key currently shown, after pressing MORE until the list is complete.
export async function allKeys(page) {
  await dev(page, "refresh").click();
  for (let i = 0; i < 40; i++) {
    if (await dev(page, "more").isDisabled()) break;
    await dev(page, "more").click();
    await page.waitForTimeout(50);
  }
  return page.getByTestId("dev-list").locator("li").evaluateAll((l) => l.map((e) => e.dataset.key));
}

// Deletes the bench keys of this run (only c20t_ keys), through the page.
export async function deleteBenchKeys(page, keys) {
  for (const key of keys) {
    if (!key.startsWith("c20t_")) throw new Error(`refusing to delete a key that is not a bench key: ${key}`);
    const r = row(page, key);
    if ((await r.count()) === 0) continue;
    await r.click();
    await dev(page, "delete").click();
    await page.waitForTimeout(100);
  }
}
