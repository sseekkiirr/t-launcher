const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { spawn } = require("node:child_process");
const electron = require("electron");

async function run() {
  const profile = fs.mkdtempSync(path.join(os.tmpdir(), "t-launcher-"));
  try {
    const uiOnly = process.argv.includes("--ui");
    const scripts = uiOnly ? ["smoke.cjs"] : ["smoke.cjs", "restart-test.cjs"];
    for (const script of scripts) {
      const child = spawn(
        electron,
        [path.join(__dirname, script), ...(uiOnly ? ["--ui"] : [])],
        {
          stdio: "inherit",
          env: { ...process.env, T_LAUNCHER_TEST_PROFILE: profile },
        },
      );
      for (const signal of ["SIGINT", "SIGTERM", "SIGHUP"]) {
        process.once(signal, () => child.kill(signal));
      }
      process.exitCode = await new Promise((resolve, reject) => {
        child.once("error", reject);
        child.once("close", (code) => resolve(code ?? 1));
      });
      if (process.exitCode !== 0) break;
    }
  } finally {
    fs.rmSync(profile, { recursive: true, force: true, maxRetries: 5 });
  }
}
run().catch((error) => {
  console.error(error);
  process.exitCode = 1;
});
