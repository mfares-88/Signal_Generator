// The DEVICE panel (plan 20, section 6.8). No profile logic here: records come from and go to the
// WASM module (sg_save_record / sg_load_record); the device compiles (profile.compile) and plays.
import { Link, LinkError, describeError, b64encode, b64decode } from "./link.js";
import { loadModule, OP, FIELD } from "./core.js";
import { PLOT_W, xOfUnits, mdegOfTyped, degText } from "./view.js";

const $ = (id) => document.querySelector(`[data-testid="${id}"]`);
const LIVE_DELAY_MS = 250;
const COMPILE_PAGES_MAX = 64;
const BACKUP_FORMAT = "siggen-backup";

// Record bytes of the document / load a record into the document, through the module's own exports.
function saveRecord(core) {
  const st = core.x.sg_save_record() >>> 0;
  if (st !== 0) return { st, bytes: null };
  return { st, bytes: core.io().slice(0, core.x.sg_out_len() >>> 0) };
}
function loadRecord(core, bytes) {
  if (bytes.length <= core.ioCap) core.io().set(bytes, 0);
  return core.x.sg_load_record(bytes.length) >>> 0;
}

const hex8 = (n) => (n >>> 0).toString(16).padStart(8, "0");

// host: { core, wasmUrl, refresh(status), setStatus(text, warn) }
export function initDevice(host) {
  const core = host.core;
  const hasRecordApi = typeof core.x.sg_save_record === "function" && typeof core.x.sg_load_record === "function";
  const el = {};
  for (const id of ["url", "connect", "disconnect", "state", "caps", "refresh", "more", "count", "save", "open", "delete",
    "backup", "restore", "restore-file", "list", "apply", "apply-stored", "live", "compare", "edges", "status",
    "compare-out", "note", "error", "overlay", "phase-0", "phase-1", "phase-2"]) el[id] = $(`dev-${id}`);
  const laneTemplate = document.getElementById("dev-lane-template");

  let rows = [];            // the library rows loaded so far
  let total = 0;
  let next = -1;
  let selected = null;      // key of the selected row
  let liveTimer = null;
  let scratch = null;       // a second module instance, used by COMPARE only
  let busy = 0;
  let played = null;        // the last state the device reported: key, crc, ecrc, events, cycle_deg, p0-p2

  const link = new Link({
    onState(state, why) {
      el.state.textContent = state;
      el.state.dataset.state = state;
      if (state === "lost" || state === "idle") {
        // Nothing is ever written after a reconnect: live apply goes off with the link.
        el.live.checked = false;
        clearTimeout(liveTimer);
        liveTimer = null;
        if (state === "lost" && !el.error.textContent) showError(`connection lost${why ? ` (${why})` : ""}`, "LOST");
      }
      if (state !== "ready") el.caps.textContent = "";
      controls();
    },
  });

  function showError(text, code = "") {
    el.error.textContent = text;
    el.error.dataset.code = code;
  }
  function showNote(text) { el.note.textContent = text; }
  function clearMessages() { showError(""); showNote(""); }

  const verbs = () => (link.caps && Array.isArray(link.caps.verbs) ? link.caps.verbs : []);
  const has = (v) => link.state === "ready" && verbs().includes(v);
  const feature = (f) => Boolean(link.caps && link.caps.features && link.caps.features[f]);

  function controls() {
    const ready = link.state === "ready";
    const idleish = link.state === "idle" || link.state === "lost";
    el.url.disabled = !idleish;
    el.connect.disabled = !idleish;
    el.disconnect.disabled = idleish;
    const store = has("profile.list") && feature("profile_store");
    const play = has("profile.apply") && feature("profile_play");
    const sel = selected !== null;
    el.refresh.disabled = !store;
    el.more.disabled = !store || next < 0;
    el.save.disabled = !(has("profile.put") && feature("profile_store") && hasRecordApi);
    el.open.disabled = !(has("profile.get") && sel && hasRecordApi);
    el.delete.disabled = !(has("profile.delete") && sel);
    el.backup.disabled = !(store && has("profile.get"));
    el.restore.disabled = !(has("profile.put") && feature("profile_store"));
    el["apply"].disabled = !(play && hasRecordApi);
    el["apply-stored"].disabled = !(play && sel);
    el.live.disabled = !(play && hasRecordApi);
    el.compare.disabled = !(has("profile.status") && hasRecordApi);
    el.edges.disabled = !(has("profile.compile") && hasRecordApi);
    const phase = has("phase.set") && feature("phase");
    for (let c = 0; c < 3; c++) el[`phase-${c}`].disabled = !(phase && c < core.channels);
    if (!ready) el.more.disabled = true;
  }

  // One user action: messages cleared first, any failure shown in dev-error.
  async function act(fn) {
    clearMessages();
    busy++;
    try {
      await fn();
    } catch (e) {
      showError(describeError(e), e instanceof LinkError ? e.code : "");
    } finally {
      busy--;
    }
  }

  // ---- caps and status ------------------------------------------------------------------------
  function showCaps() {
    const c = link.caps;
    const lim = c.limits || {};
    el.caps.textContent = `board=${c.board} ui=${c.ui_class} fw=${c.fw} proto=${c.proto} player=${c.player} ` +
      `records=${lim.store_records} bytes=${lim.store_bytes} wifi=${feature("wifi")}`;
    el.caps.dataset.uiClass = c.ui_class;
    el.caps.dataset.board = c.board;
    el.caps.dataset.proto = String(c.proto);
    el.caps.dataset.verbs = verbs().join(" ");
  }

  function showPlayed(reply) {
    if (reply.applied === false) {
      played = null;
      el.status.textContent = "nothing applied";
      for (const k of ["scratch", "key", "crc", "ecrc", "events", "p0", "p1", "p2"]) delete el.status.dataset[k];
      el.status.dataset.applied = "false";
      return;
    }
    // phase.set replies carry no key or crc: what the panel knew before is kept.
    const a = (played = { ...(played || {}), ...reply });
    el.status.textContent = `${a.scratch ? "(scratch) " : ""}key=${a.key} crc=${a.crc >>> 0} ecrc=${hex8(a.ecrc)} ` +
      `events=${a.events} cycle=${a.cycle_deg} p0=${a.p0} p1=${a.p1} p2=${a.p2}`;
    const d = el.status.dataset;
    d.applied = "true";
    d.scratch = String(Boolean(a.scratch));
    d.key = String(a.key ?? "");
    d.crc = String(a.crc >>> 0);
    d.ecrc = hex8(a.ecrc);
    d.events = String(a.events);
    d.p0 = String(a.p0); d.p1 = String(a.p1); d.p2 = String(a.p2);
    for (let c = 0; c < 3; c++) {
      const input = el[`phase-${c}`];
      const v = a[`p${c}`];
      if (Number.isInteger(v) && c < core.channels && document.activeElement !== input) {
        input.value = degText(core.mdegFromUnits(c, v));
      }
    }
  }

  async function readStatus() {
    const a = await link.request({ t: "profile.status" });
    showPlayed(a);
    return a;
  }

  // ---- the library ----------------------------------------------------------------------------
  function drawList() {
    el.list.replaceChildren();
    for (const r of rows) {
      const li = document.createElement("li");
      li.setAttribute("data-testid", "dev-row");
      li.dataset.key = r.key;
      li.textContent = `${r.key}  ${r.name}  (${r.len} bytes)`;
      if (r.key === selected) li.classList.add("selected");
      li.addEventListener("click", () => { selected = r.key; drawList(); controls(); });
      el.list.append(li);
    }
    el.count.textContent = `${rows.length} of ${total}`;
    el.count.dataset.shown = String(rows.length);
    el.count.dataset.total = String(total);
    controls();
  }

  async function loadPage(from) {
    const { ack, rows: page } = await link.request({ t: "profile.list", from }, true);
    if (from === 0) rows = [];
    rows.push(...page);
    total = ack.total;
    next = ack.next;
    if (selected !== null && !rows.some((r) => r.key === selected) && next < 0) selected = null;
    drawList();
  }

  async function refreshList() {
    if (!has("profile.list")) return;
    await loadPage(0);
  }

  // ---- actions --------------------------------------------------------------------------------
  function docRecord(what) {
    const r = saveRecord(core);
    if (r.bytes === null) throw new LinkError("EDITOR", `the editor cannot make a record: ${core.statusName(r.st)}`, what);
    return r.bytes;
  }

  async function connect() {
    clearMessages();
    el.status.textContent = "";
    played = null;
    el["compare-out"].textContent = "";
    try {
      await link.connect(el.url.value.trim());
    } catch (e) {
      showError(describeError(e), "LOST");
      return;
    }
    if (link.state === "proto1") {
      showError("protocol-1 device: profile storage and playback are not available", "PROTO1");
      return;
    }
    showCaps();
    controls();
    await act(async () => {
      if (has("profile.list") && feature("profile_store")) await refreshList();
      if (has("profile.status")) await readStatus();
    });
  }

  async function save() {
    await act(async () => {
      const bytes = docRecord("profile.put");
      const a = await link.request({ t: "profile.put", rec: b64encode(bytes) });
      showNote(`saved key=${a.key} crc=${a.crc >>> 0} len=${a.len} gen=${a.gen}`);
      selected = a.key;
      await refreshList();
    });
  }

  async function open() {
    await act(async () => {
      const a = await link.request({ t: "profile.get", key: selected });
      const st = loadRecord(core, b64decode(a.rec));
      if (st !== 0) throw new LinkError("EDITOR", `the editor refused the record: ${core.statusName(st)}`, "profile.get");
      host.refresh(0);
      showNote(`opened key=${a.key} crc=${a.crc >>> 0}`);
    });
  }

  async function del() {
    await act(async () => {
      const key = selected;
      const a = await link.request({ t: "profile.delete", key });
      showNote(`deleted key=${a.key} gen=${a.gen}`);
      selected = null;
      await refreshList();
    });
  }

  async function applyDoc() {
    await act(async () => {
      const a = await link.request({ t: "profile.apply", rec: b64encode(docRecord("profile.apply")) });
      showPlayed({ ...a, scratch: true });
      showNote(`applied (scratch) key=${a.key}`);
    });
  }

  async function applyStored() {
    await act(async () => {
      const a = await link.request({ t: "profile.apply", key: selected });
      showPlayed({ ...a, scratch: false });
      showNote(`applied key=${a.key}`);
    });
  }

  // LIVE APPLY: the document is applied 250 ms after the last edit; never after a reconnect.
  function scheduleLive() {
    clearTimeout(liveTimer);
    liveTimer = null;
    if (!el.live.checked || !has("profile.apply")) return;
    liveTimer = setTimeout(() => {
      liveTimer = null;
      if (!el.live.checked || link.state !== "ready") return;
      const r = saveRecord(core);
      if (r.bytes === null) { showNote(`live apply skipped: ${core.statusName(r.st)}`); return; }
      link.request({ t: "profile.apply", rec: b64encode(r.bytes) }).then(
        (a) => { showError(""); showPlayed({ ...a, scratch: true }); el.status.dataset.live = String(Number(el.status.dataset.live || 0) + 1); },
        (e) => showError(describeError(e), e instanceof LinkError ? e.code : ""));
    }, LIVE_DELAY_MS);
  }

  // COMPARE (section 6.5): profile.status against a second module instance holding the document, with the
  // device's phases. `match` = events and ecrc equal and the phases equal; `phases` = only the phases
  // differ from the document; `mismatch` = the edge list differs.
  async function compare() {
    await act(async () => {
      const a = await readStatus();
      const out = el["compare-out"];
      if (a.applied === false) { out.textContent = "nothing applied on the device"; out.dataset.result = "none"; return; }
      if (scratch === null) { scratch = await loadModule(host.wasmUrl); scratch.newSession(); }
      const bytes = docRecord("profile.status");
      let st = loadRecord(scratch, bytes);
      const diffs = [];
      const phases = [];
      for (let c = 0; c < core.channels && st === 0; c++) {
        const mine = core.chGet(c, FIELD.phase);
        const theirs = a[`p${c}`];
        if (mine < 0 || !Number.isInteger(theirs)) continue;
        if (mine !== theirs) {
          phases.push(`ch${c} document ${mine} device ${theirs}`);
          st = scratch.op(OP.SetPhase, c, 0, theirs, 0, 0);
        }
      }
      if (st !== 0) throw new LinkError("EDITOR", `local compare failed: ${scratch.statusName(st)}`, "profile.status");
      const cst = scratch.compile();
      const n = scratch.summaryNumbers();
      if (cst !== 0 && cst !== undefined && n.events === 0) diffs.push(`local compile ${scratch.statusName(cst)}`);
      if ((n.crc >>> 0) !== (a.ecrc >>> 0)) diffs.push(`ecrc local ${hex8(n.crc)} device ${hex8(a.ecrc)}`);
      if (n.events !== a.events) diffs.push(`events local ${n.events} device ${a.events}`);
      const stored = rows.find((r) => r.key === a.key);
      const storedNote = stored && (stored.crc >>> 0) !== (a.crc >>> 0) ? "; the stored record differs from the applied copy" : "";
      let result = "match";
      if (diffs.length > 0) result = "mismatch";
      else if (phases.length > 0) result = "phases";
      out.dataset.result = result;
      out.dataset.diffs = diffs.length ? String(diffs.length) : "0";
      out.textContent = result === "match" ? `match (${n.events} events, ecrc ${hex8(n.crc)})${storedNote}`
        : `${result}: ${[...diffs, ...phases].join("; ")}${storedNote}`;
    });
  }

  // profile.compile of the document, pages until `next` = -1; the overlay shows the device's edge list.
  async function showEdges() {
    await act(async () => {
      const rec = b64encode(docRecord("profile.compile"));
      let events = [];
      let ecrc = null, tot = null, cycle = 0, truncated = false;
      for (let attempt = 0; attempt < 3; attempt++) {
        events = []; ecrc = null; tot = null;
        let from = 0, again = false, pages = 0;
        for (;;) {
          const a = await link.request({ t: "profile.compile", rec, from });
          if (tot === null) { tot = a.total; ecrc = a.ecrc; cycle = a.cycle_deg; }
          else if (a.total !== tot || a.ecrc !== ecrc) { again = true; break; }
          const bytes = b64decode(a.ev || "");
          const dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
          for (let i = 0; i + 4 <= bytes.length; i += 4) events.push({ angle: dv.getUint16(i, true), state: dv.getUint8(i + 2) });
          if (a.next < 0) break;
          if (++pages >= COMPILE_PAGES_MAX) { truncated = true; break; }
          from = a.next;
        }
        if (!again) break;
      }
      drawOverlay(events);
      el.overlay.dataset.events = String(events.length);
      el.overlay.dataset.total = String(tot);
      el.overlay.dataset.ecrc = hex8(ecrc);
      el.overlay.dataset.cycle = String(cycle);
      el.overlay.dataset.truncated = String(truncated);
      showNote(`device edges: ${events.length} of ${tot}, ecrc ${hex8(ecrc)}${truncated ? " (truncated)" : ""}`);
    });
  }

  function drawOverlay(events) {
    el.overlay.replaceChildren();
    const PAD = 6, H = 40;
    const y = (high) => (high ? PAD : H - PAD);
    for (let ch = 0; ch < core.channels; ch++) {
      const bit = 1 << ch;
      const levels = events.map((e) => ({ angle: e.angle, high: (e.state & bit) !== 0 }));
      let pts;
      if (levels.length === 0) pts = `0,${y(false)} ${PLOT_W},${y(false)}`;
      else {
        let cur = levels[levels.length - 1].high;
        const p = [`0,${y(cur)}`];
        for (const lv of levels) {
          if (lv.high === cur) continue;
          const x = xOfUnits(lv.angle);
          p.push(`${x},${y(cur)}`, `${x},${y(lv.high)}`);
          cur = lv.high;
        }
        p.push(`${PLOT_W},${y(cur)}`);
        pts = p.join(" ");
      }
      const svg = laneTemplate.cloneNode(true);
      svg.removeAttribute("id");
      svg.removeAttribute("hidden");
      svg.dataset.ch = String(ch);
      svg.querySelector("polyline").setAttribute("points", pts);
      el.overlay.append(svg);
    }
  }

  async function setPhase(c) {
    const input = el[`phase-${c}`];
    await act(async () => {
      const m = mdegOfTyped(input.value);
      if (m === null) throw new LinkError("EDITOR", "phase is not a valid number", "phase.set");
      const units = core.unitsFromMdeg(c, m);
      if (units > 65535) throw new LinkError("EDITOR", "phase is out of range", "phase.set");
      const a = await link.request({ t: "phase.set", ch: c, units });
      showPlayed(a);
      input.value = degText(core.mdegFromUnits(c, a[`p${c}`]));
      showNote(`phase ch${c} = ${a[`p${c}`]} units`);
    });
  }
  // ---- backup and restore ---------------------------------------------------------------------
  async function backup() {
    await act(async () => {
      const keys = [];
      for (let from = 0; ;) {
        const { ack, rows: page } = await link.request({ t: "profile.list", from }, true);
        keys.push(...page.map((r) => r.key));
        if (ack.next < 0 || page.length === 0) break;
        from = ack.next;
      }
      const records = [];
      for (const key of keys) {
        const a = await link.request({ t: "profile.get", key });
        records.push({ key: a.key, rec: a.rec });
      }
      const text = JSON.stringify({ format: BACKUP_FORMAT, version: 1, records });
      const url = URL.createObjectURL(new Blob([text], { type: "application/json" }));
      const a = document.createElement("a");
      a.href = url;
      a.download = "siggen-backup.json";
      document.body.appendChild(a);
      a.click();
      a.remove();
      setTimeout(() => URL.revokeObjectURL(url), 1000);
      showNote(`backup: ${records.length} records`);
    });
  }

  async function restore(file) {
    await act(async () => {
      let doc;
      try { doc = JSON.parse(await file.text()); } catch { throw new LinkError("EDITOR", "the file is not a backup (not JSON)", "restore"); }
      if (!doc || doc.format !== BACKUP_FORMAT || doc.version !== 1 || !Array.isArray(doc.records)) {
        throw new LinkError("EDITOR", "the file is not a Studio backup", "restore");
      }
      let n = 0;
      for (const r of doc.records) {
        if (!r || typeof r.rec !== "string") throw new LinkError("EDITOR", `entry ${n} has no record`, "restore");
        try {
          await link.request({ t: "profile.put", rec: r.rec });
        } catch (e) {
          showNote(`restored ${n} of ${doc.records.length}`);
          if (e instanceof LinkError) e.message = `${e.message} (at ${r.key})`;
          throw e;
        }
        n++;
      }
      showNote(`restored ${n} of ${doc.records.length}`);
      await refreshList();
    });
  }

  // ---- wiring ---------------------------------------------------------------------------------
  el.connect.addEventListener("click", () => { connect(); });
  el.disconnect.addEventListener("click", () => { clearMessages(); link.close(); });
  el.refresh.addEventListener("click", () => act(refreshList));
  el.more.addEventListener("click", () => act(async () => { if (next >= 0) await loadPage(next); }));
  el.save.addEventListener("click", save);
  el.open.addEventListener("click", open);
  el.delete.addEventListener("click", del);
  el.apply.addEventListener("click", applyDoc);
  el["apply-stored"].addEventListener("click", applyStored);
  el.live.addEventListener("change", () => { clearMessages(); if (el.live.checked) scheduleLive(); else { clearTimeout(liveTimer); liveTimer = null; } });
  el.compare.addEventListener("click", compare);
  el.edges.addEventListener("click", showEdges);
  el.backup.addEventListener("click", backup);
  el.restore.addEventListener("click", () => el["restore-file"].click());
  el["restore-file"].addEventListener("change", async (ev) => {
    const f = ev.target.files[0];
    ev.target.value = "";
    if (f) await restore(f);
  });
  for (let c = 0; c < 3; c++) el[`phase-${c}`].addEventListener("change", () => setPhase(c));
  controls();

  return {
    // main.js calls this after every change of the document.
    documentChanged() { scheduleLive(); },
    link,
    get busy() { return busy; },
  };
}
