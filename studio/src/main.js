import { loadModule, OP, FIELD } from "./core.js";
import { initDevice } from "./device.js";
import { PLOT_W, xOfUnits, rawOfClient, toleranceOf, mdegOfTyped, wholeOfTyped, degText } from "./view.js";

const $ = (id) => document.querySelector(`[data-testid="${id}"]`);
const statusEl = $("status");
const summaryEl = $("summary");
const previewEl = $("preview");
const laneTemplate = document.getElementById("lane-template");
const undoBtn = $("btn-undo");
const redoBtn = $("btn-redo");
const LANE_H = 40;
const PAD = 6;

let core = null;
let device = null;
const WASM_URL = "./wasm/siggen_core.wasm";

function setStatus(text, warn) {
  statusEl.textContent = text;
  statusEl.classList.toggle("warn", Boolean(warn));
}

function hex8(n) {
  return n.toString(16).padStart(8, "0");
}

// Lane `ch` of the compiled cycle: the level is bit `ch` of each event's state; the level before
// the first event is the level after the last one (the cycle repeats).
function laneLevels(events, ch) {
  const bit = 1 << ch;
  return events.map((e) => ({ angle: e.angle, high: (e.state & bit) !== 0 }));
}

function lanePoints(levels) {
  const y = (high) => (high ? PAD : LANE_H - PAD);
  if (levels.length === 0) return `0,${y(false)} ${PLOT_W},${y(false)}`;
  let cur = levels[levels.length - 1].high;
  const pts = [`0,${y(cur)}`];
  for (const lv of levels) {
    if (lv.high === cur) continue;
    const x = xOfUnits(lv.angle);
    pts.push(`${x},${y(cur)}`, `${x},${y(lv.high)}`);
    cur = lv.high;
  }
  pts.push(`${PLOT_W},${y(cur)}`);
  return pts.join(" ");
}

function drawPreview(events) {
  previewEl.replaceChildren();
  previewEl.dataset.events = String(events.length);
  for (let ch = 0; ch < core.channels; ch++) {
    const svg = laneTemplate.cloneNode(true);
    svg.removeAttribute("id");
    svg.removeAttribute("hidden");
    svg.dataset.ch = String(ch);
    svg.querySelector("polyline").setAttribute("points", lanePoints(laneLevels(events, ch)));
    previewEl.appendChild(svg);
  }
}

// Re-read everything shown from the module. `actionStatus` is the status of the action.
function refresh(actionStatus) {
  const cst = core.compile();
  const n = core.summaryNumbers();
  summaryEl.textContent =
    `cycle=${n.cycle} events=${n.events} crc=${hex8(n.crc)} mingap=${n.mingap} ` +
    `vr=${core.statusName(n.vr)} fine=${n.fine}`;
  summaryEl.classList.toggle("warn", n.vr !== 0 || n.fine !== 0);
  drawPreview(core.events());
  syncPanels();
  undoBtn.disabled = !core.canUndo();
  redoBtn.disabled = !core.canRedo();
  const shown = actionStatus !== 0 ? actionStatus : cst;
  setStatus(core.statusName(shown), shown !== 0);
  if (device) device.documentChanged();
}


// ---------------------------------------------------------------- edit panels and lanes
const panels = [];   // per channel: the controls and the lane

function el(tag, attrs, ...kids) {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs || {})) e.setAttribute(k, v);
  e.append(...kids);
  return e;
}
function labelled(text, control) {
  return el("label", {}, `${text} `, control);
}
function opt(value, text) {
  return el("option", { value: String(value) }, text);
}
function select(testid, options) {
  const s = el("select", { "data-testid": testid });
  for (const [v, t] of options) s.append(opt(v, t));
  return s;
}
function textField(testid, size) {
  return el("input", { "data-testid": testid, type: "text", size: String(size), autocomplete: "off", inputmode: "decimal" });
}
function button(testid, text) {
  return el("button", { "data-testid": testid, type: "button" }, text);
}
function checkbox(testid) {
  return el("input", { "data-testid": testid, type: "checkbox" });
}
// A control whose text does not parse sends nothing: the status says so, the field shows the
// profile's value again, and neither the profile nor the history changes.
function refuse(what) {
  setStatus(`Refused: ${what} is not a valid number`, true);
  syncPanels();
}

function doOp(code, ch, index, a, b, c) {
  refresh(core.op(code, ch, index, a, b, c));
}

function buildPanels() {
  const host = document.getElementById("channels");
  host.replaceChildren();
  panels.length = 0;
  for (let c = 0; c < core.channels; c++) {
    const p = { c };
    p.enabled = checkbox(`ch${c}-enabled`);
    p.mode = select(`ch${c}-mode`, [[0, "symmetric"], [1, "missing teeth"], [2, "windows"]]);
    p.teeth = textField(`ch${c}-teeth`, 6);
    p.dutyNum = textField(`ch${c}-duty-num`, 3);
    p.dutyDen = textField(`ch${c}-duty-den`, 3);
    p.phase = textField(`ch${c}-phase`, 8);
    p.invert = checkbox(`ch${c}-invert`);
    p.sensor = select(`ch${c}-sensor`, [[0, "hall"], [1, "vr"], [2, "optical"]]);
    p.polarity = select(`ch${c}-polarity`, [[0, "normal"], [1, "inverted"]]);
    p.runAdd = button(`ch${c}-run-add`, "Add run");
    p.runs = el("div", { class: "runs" });
    p.paintFrom = textField(`ch${c}-paint-from`, 8);
    p.paintTo = textField(`ch${c}-paint-to`, 8);
    p.paintHigh = button(`ch${c}-paint-high`, "Paint high");
    p.paintLow = button(`ch${c}-paint-low`, "Paint low");
    p.edges = el("output", { "data-testid": `ch${c}-edges`, class: "edges" });
    p.lane = document.getElementById("edit-lane-template").cloneNode(true);
    p.lane.removeAttribute("id");
    p.lane.removeAttribute("hidden");
    p.lane.setAttribute("data-testid", `lane-${c}`);
    const fs = el("fieldset", { class: "channel" },
      el("legend", {}, labelled(`Channel ${c}`, p.enabled)),
      labelled("mode", p.mode), labelled("teeth", p.teeth),
      labelled("duty", p.dutyNum), labelled("/", p.dutyDen),
      labelled("phase (deg)", p.phase), labelled("invert", p.invert),
      labelled("sensor", p.sensor), labelled("polarity", p.polarity),
      el("div", {}, p.runAdd, p.runs),
      el("div", {}, labelled("from (deg)", p.paintFrom), labelled("to (deg)", p.paintTo), p.paintHigh, p.paintLow),
      el("div", {}, "edges (deg): ", p.edges),
      p.lane);
    host.append(fs);
    panels.push(p);
    wirePanel(p);
    wireLane(p);
  }
}

function wirePanel(p) {
  const c = p.c;
  p.enabled.addEventListener("change", () => doOp(OP.SetEnabled, c, 0, p.enabled.checked ? 1 : 0, 0, 0));
  p.mode.addEventListener("change", () => doOp(OP.SetMode, c, 0, Number(p.mode.value), 0, 0));
  p.teeth.addEventListener("change", () => {
    const v = wholeOfTyped(p.teeth.value);
    if (v === null) refuse("teeth"); else doOp(OP.SetTeeth, c, 0, v, 0, 0);
  });
  p.dutyNum.addEventListener("change", () => {
    const v = wholeOfTyped(p.dutyNum.value);
    if (v === null) refuse("duty numerator");
    else doOp(OP.SetDuty, c, 0, v, Math.max(0, core.chGet(c, FIELD.dutyDen)), 0);
  });
  p.dutyDen.addEventListener("change", () => {
    const v = wholeOfTyped(p.dutyDen.value);
    if (v === null) refuse("duty denominator");
    else doOp(OP.SetDuty, c, 0, Math.max(0, core.chGet(c, FIELD.dutyNum)), v, 0);
  });
  p.phase.addEventListener("change", () => {
    const v = mdegOfTyped(p.phase.value);
    if (v === null) refuse("phase"); else doOp(OP.SetPhase, c, 0, core.unitsFromMdeg(c, v), 0, 0);
  });
  p.invert.addEventListener("change", () => doOp(OP.SetInvert, c, 0, p.invert.checked ? 1 : 0, 0, 0));
  p.sensor.addEventListener("change", () =>
    doOp(OP.SetSensor, c, 0, Number(p.sensor.value), Math.max(0, core.chGet(c, FIELD.polarity)), 0));
  p.polarity.addEventListener("change", () =>
    doOp(OP.SetSensor, c, 0, Math.max(0, core.chGet(c, FIELD.sensor)), Number(p.polarity.value), 0));
  p.runAdd.addEventListener("click", () => doOp(OP.RunInsert, c, Math.max(0, core.chGet(c, FIELD.words)), 0, 1, 0));
  const paint = (level) => {
    const f = mdegOfTyped(p.paintFrom.value);
    const t = mdegOfTyped(p.paintTo.value);
    if (f === null || t === null) { refuse("paint range"); return; }
    doOp(OP.PaintLevel, c, 0, core.unitsFromMdeg(c, f), core.unitsFromMdeg(c, t), level);
  };
  p.paintHigh.addEventListener("click", () => paint(1));
  p.paintLow.addEventListener("click", () => paint(0));
}

function rebuildRuns(p) {
  const c = p.c;
  p.runs.replaceChildren();
  const words = core.chGet(c, FIELD.words);
  for (let i = 0; i < words && core.runType(c, i) >= 0; i++) {
    const type = select(`ch${c}-run-${i}-type`, [[0, "teeth"], [1, "missing"], [2, "high"]]);
    const count = textField(`ch${c}-run-${i}-count`, 6);
    const del = button(`ch${c}-run-${i}-del`, "x");
    type.value = String(core.runType(c, i));
    count.value = String(core.runCount(c, i));
    type.addEventListener("change", () =>
      doOp(OP.RunSet, c, i, Number(type.value), Math.max(0, core.runCount(c, i)), 0));
    count.addEventListener("change", () => {
      const v = wholeOfTyped(count.value);
      if (v === null) refuse("run count"); else doOp(OP.RunSet, c, i, Math.max(0, core.runType(c, i)), v, 0);
    });
    del.addEventListener("click", () => doOp(OP.RunDelete, c, i, 0, 0, 0));
    p.runs.append(el("span", { class: "run" }, type, count, del));
  }
}

function setNum(input, v) {
  input.value = v < 0 ? "" : String(v);
  input.disabled = v < 0;
}

function syncPanels() {
  $("key").value = core.text(0);
  $("name").value = core.text(1);
  for (const p of panels) {
    const c = p.c;
    const on = core.chGet(c, FIELD.enabled) > 0;
    p.enabled.checked = on;
    for (const k of ["mode", "invert", "sensor", "polarity", "runAdd", "paintFrom", "paintTo", "paintHigh", "paintLow"]) {
      p[k].disabled = !on;
    }
    p.mode.value = String(core.chGet(c, FIELD.mode));
    p.invert.checked = core.chGet(c, FIELD.invert) > 0;
    p.sensor.value = String(core.chGet(c, FIELD.sensor));
    p.polarity.value = String(core.chGet(c, FIELD.polarity));
    setNum(p.teeth, core.chGet(c, FIELD.teeth));
    setNum(p.dutyNum, core.chGet(c, FIELD.dutyNum));
    setNum(p.dutyDen, core.chGet(c, FIELD.dutyDen));
    const ph = core.chGet(c, FIELD.phase);
    p.phase.value = ph < 0 ? "" : degText(core.mdegFromUnits(c, ph));
    p.phase.disabled = ph < 0;
    rebuildRuns(p);
    const words = core.chGet(c, FIELD.words);
    const list = [];
    for (let i = 0; i < words && core.edge(c, i) >= 0; i++) list.push(degText(core.mdegFromUnits(c, core.edge(c, i))));
    p.edges.textContent = list.join(", ");
    drawLane(p);
  }
}

function drawLane(p) {
  const d = core.domainEdges(p.c);
  const y = (high) => (high ? PAD : LANE_H - PAD);
  let cur = d.initial;
  const pts = [`0,${y(cur)}`];
  for (const e of d.edges) {
    const x = xOfUnits(e);
    pts.push(`${x},${y(cur)}`);
    cur = !cur;
    pts.push(`${x},${y(cur)}`);
  }
  pts.push(`${PLOT_W},${y(cur)}`);
  p.lane.querySelector("polyline").setAttribute("points", pts.join(" "));
  p.lane.dataset.edges = String(d.edges.length);
}

function currentTool() {
  const r = document.querySelector('input[name="tool"]:checked');
  return r ? Number(r.value) : 0;
}

function wireLane(p) {
  const c = p.c;
  const lane = p.lane;
  const band = lane.querySelector(".band");
  const hover = lane.querySelector(".hover");
  let down = null;
  const at = (ev) => {
    const r = lane.getBoundingClientRect();
    return { raw: rawOfClient(ev.clientX, r.left, r.width), tol: toleranceOf(r.width) };
  };
  lane.addEventListener("mousedown", (ev) => {
    if (ev.button !== 0) return;
    ev.preventDefault();
    down = at(ev).raw;
  });
  lane.addEventListener("mousemove", (ev) => {
    const { raw, tol } = at(ev);
    if (down !== null) {
      const x0 = xOfUnits(Math.min(down, raw));
      band.setAttribute("x", String(x0));
      band.setAttribute("width", String(xOfUnits(Math.max(down, raw)) - x0));
      band.removeAttribute("hidden");
      return;
    }
    const i = core.hitEdge(c, raw, tol);
    if (i >= 0) {
      const x = xOfUnits(core.edge(c, i));
      hover.setAttribute("x1", String(x));
      hover.setAttribute("x2", String(x));
      hover.removeAttribute("hidden");
    } else {
      hover.setAttribute("hidden", "");
    }
  });
  window.addEventListener("mouseup", (ev) => {
    if (down === null) return;
    const from = down;
    down = null;
    band.setAttribute("hidden", "");
    const { raw, tol } = at(ev);
    // One drag, one module operation, sent on release.
    refresh(core.drag(currentTool(), Number($("snap").value), c, from, raw, tol));
  });
}

async function openFile(file) {
  const bytes = new Uint8Array(await file.arrayBuffer());
  refresh(core.loadBytes(bytes));
}

function saveFile() {
  const r = core.saveBytes();
  if (r.bytes === null) {
    refresh(r.st);
    return;
  }
  const name = `${core.keyText()}.profile.json`;
  const url = URL.createObjectURL(new Blob([r.bytes], { type: "application/octet-stream" }));
  const a = document.createElement("a");
  a.href = url;
  a.download = name;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
  refresh(0);
}

function undo() { core.undo(); refresh(0); }
function redo() { core.redo(); refresh(0); }

async function start() {
  core = await loadModule(WASM_URL);
  window.studioCore = core;
  buildPanels();
  const st = core.newSession();
  refresh(st);
  device = initDevice({ core, wasmUrl: WASM_URL, refresh, setStatus });
  $("btn-new").addEventListener("click", () => refresh(core.newSession()));
  for (const id of ["key", "name"]) {
    $(id).addEventListener("change", (ev) => {
      refresh(core.opText(id === "key" ? OP.SetKey : OP.SetName, ev.target.value));
    });
  }
  $("btn-open").addEventListener("click", () => $("file-input").click());
  $("file-input").addEventListener("change", async (ev) => {
    const f = ev.target.files[0];
    ev.target.value = "";
    if (f) await openFile(f);
  });
  $("btn-save").addEventListener("click", saveFile);
  undoBtn.addEventListener("click", undo);
  redoBtn.addEventListener("click", redo);
  document.addEventListener("keydown", (ev) => {
    if (!ev.ctrlKey || ev.target instanceof HTMLInputElement || ev.target instanceof HTMLTextAreaElement) return;
    const k = ev.key.toLowerCase();
    if (k === "z") { ev.preventDefault(); undo(); }
    if (k === "y") { ev.preventDefault(); redo(); }
  });
}

start().catch((e) => {
  setStatus(`load failed: ${e.message}`, true);
});
