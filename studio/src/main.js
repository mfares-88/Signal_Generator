import { loadModule } from "./core.js";
import { PLOT_W, xOfUnits } from "./view.js";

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
  undoBtn.disabled = !core.canUndo();
  redoBtn.disabled = !core.canRedo();
  const shown = actionStatus !== 0 ? actionStatus : cst;
  setStatus(core.statusName(shown), shown !== 0);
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
  core = await loadModule("./wasm/siggen_core.wasm");
  window.studioCore = core;
  // Entry used by the tests until the edit controls exist: one module operation, then redraw.
  window.studioApp = { op: (...a) => { const st = core.op(...a); refresh(st); return st; } };
  const st = core.newSession();
  refresh(st);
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
