// Starts sim_device for the link specs (plan 20, sections 6.7 and 6.8). This helper talks to the simulator
// only through its standard input (the control channel) and reads its standard output; it opens no
// socket. The page under test is the only client of the simulator's listeners (row B.5).
import fs from "node:fs";
import path from "node:path";
import { spawn } from "node:child_process";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
export const repoRoot = path.resolve(here, "../..");
export const simBin = process.env.SIM_DEVICE_BIN || path.join(repoRoot, "sim/device/build/sim_device");
export const packDir = path.join(repoRoot, "contracts/fixtures/profile_store");
export const pack = (name) => path.join(packDir, name);

// Every simulator the specs start writes its verb counts to <artifact dir>/coverage (loop B step 11).
// The artifact dir is the parent of Playwright's output directory (`--output <dir>/playwright`);
// STUDIO_COVERAGE_DIR overrides it.
export function coverageDir(testInfo) {
  return process.env.STUDIO_COVERAGE_DIR || path.join(path.dirname(testInfo.project.outputDir), "coverage");
}

export class Sim {
  constructor(proc, args) {
    this.proc = proc;
    this.args = args;
    this.out = "";
    this.waiters = [];
    this.exited = false;
    proc.stdout.on("data", (d) => { this.out += d; this.wake(); });
    proc.stderr.on("data", (d) => { this.err = (this.err || "") + d; });
    proc.on("exit", () => { this.exited = true; this.wake(); });
  }

  wake() { const w = this.waiters; this.waiters = []; for (const f of w) f(); }

  // Waits until the output holds a line matching `re`; consumes through that line.
  async line(re, ms = 5000) {
    const end = Date.now() + ms;
    for (;;) {
      const lines = this.out.split("\n");
      for (let i = 0; i < lines.length - 1; i++) {
        const m = re.exec(lines[i]);
        if (m) { this.out = lines.slice(i + 1).join("\n"); return m; }
      }
      if (this.exited) throw new Error(`sim_device exited: ${this.err || this.out}`);
      const left = end - Date.now();
      if (left <= 0) throw new Error(`sim_device: no line matching ${re} in ${ms} ms (got: ${this.out})`);
      await new Promise((res) => { const t = setTimeout(res, left); this.waiters.push(() => { clearTimeout(t); res(); }); });
    }
  }

  get port() { return this.ws; }
  get url() { return `ws://127.0.0.1:${this.ws}/ws`; }

  // One control command; resolves with the text after `CTL ok`, rejects on `CTL error`.
  async ctl(cmd) {
    this.proc.stdin.write(cmd + "\n");
    const m = await this.line(/^CTL (ok|error)\s?(.*)$/);
    if (m[1] !== "ok") throw new Error(`control "${cmd}": ${m[2]}`);
    return m[2];
  }
  load(packName) { return this.ctl(`load ${pack(packName)}`); }
  reset() { return this.ctl("reset"); }
  drop() { return this.ctl("drop"); }
  damage() { return this.ctl("damage"); }
  failSync(n) { return this.ctl(`fail-sync ${n}`); }

  // SIGTERM, wait for the exit (the coverage file is written then).
  async stop() {
    if (this.exited) return;
    this.proc.kill("SIGTERM");
    const end = Date.now() + 5000;
    while (!this.exited && Date.now() < end) await new Promise((r) => setTimeout(r, 20));
    if (!this.exited) this.proc.kill("SIGKILL");
  }

  // Stop and start again on the same store file; the new ports are in the new Sim.
  async restart() {
    await this.stop();
    return startSim(this.testInfo, this.opts);
  }
}

// opts: { args: [extra flags], name: store file name }
export async function startSim(testInfo, opts = {}) {
  if (!fs.existsSync(simBin)) throw new Error(`sim_device is not built: ${simBin} (sim/device/build.sh)`);
  const store = opts.store || testInfo.outputPath(`${opts.name || "sim"}.sgpk`);
  fs.mkdirSync(path.dirname(store), { recursive: true });
  const cov = coverageDir(testInfo);
  fs.mkdirSync(cov, { recursive: true });
  const args = ["--ws", "0", "--tcp", "0", "--control", "--store", store, "--coverage", cov, ...(opts.args || [])];
  const proc = spawn(simBin, args, { stdio: ["pipe", "pipe", "pipe"] });
  const sim = new Sim(proc, args);
  sim.testInfo = testInfo;
  sim.opts = { ...opts, store };
  const m = await sim.line(/^SIMDEV ws=(\d+) tcp=(\d+) pid=(\d+)$/);
  sim.ws = Number(m[1]);
  sim.tcp = Number(m[2]);
  sim.pid = Number(m[3]);
  return sim;
}

// The Playwright test with a simulator per test. `test.use({ simOpts: { args: ["--proto1"] } })` selects its flags.
import { test as base } from "@playwright/test";
export { expect } from "@playwright/test";
export const test = base.extend({
  simOpts: [{}, { option: true }],
  sim: async ({ simOpts }, use, testInfo) => {
    const sim = await startSim(testInfo, simOpts);
    const all = [sim];
    sim.track = (s) => all.push(s);
    await use(sim);
    for (const s of all) await s.stop();
  },
});
