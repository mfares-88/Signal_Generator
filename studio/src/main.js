import { loadModule } from "./core.js";

const statusEl = document.querySelector('[data-testid="status"]');

async function start() {
  const core = await loadModule("./wasm/siggen_core.wasm");
  window.studioCore = core;
  statusEl.textContent = core.statusName(core.newSession());
}

start().catch((e) => {
  statusEl.textContent = `load failed: ${e.message}`;
  statusEl.classList.add("warn");
});
