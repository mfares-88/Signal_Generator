import { defineConfig } from "@playwright/test";

const port = Number(process.env.STUDIO_PORT || 8018);
const chromium = { browserName: "chromium" };

// Projects (plan 20, sections 6.8, 6.9 and 20.4):
//   editor      the editor suite, no device
//   link        the device link against sim_device (started by tests/sim_device.mjs)
//   link-board  the same page against a real board; runs only with STUDIO_DEVICE_URL=ws://<ip>:3334/ws and is
//               skipped, never passed, without it
export default defineConfig({
  testDir: "./tests",
  fullyParallel: false,
  workers: 1,
  retries: 0,
  forbidOnly: true,
  reporter: [["line"]],
  use: {
    baseURL: `http://127.0.0.1:${port}`,
    viewport: { width: 1280, height: 800 },
    headless: true,
  },
  projects: [
    { name: "editor", testMatch: "*.spec.mjs", testIgnore: ["link_*.spec.mjs", "board_*.spec.mjs"], use: chromium },
    { name: "link", testMatch: "link_*.spec.mjs", use: chromium },
    { name: "link-board", testMatch: "board_*.spec.mjs", use: chromium },
  ],
  webServer: {
    command: "node tools/serve.mjs",
    url: `http://127.0.0.1:${port}/`,
    reuseExistingServer: false,
    env: { STUDIO_PORT: String(port) },
  },
});
