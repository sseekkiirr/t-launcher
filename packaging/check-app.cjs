// Launch the actual bundle with an isolated profile and a harmless PTY fixture.
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { spawn } = require("node:child_process");
const { setTimeout: delay } = require("node:timers/promises");
const assert = require("node:assert/strict");
async function check() {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "t-launcher-app-"));
  const shell = path.join(dir, "test-shell");
  const marker = path.join(dir, "started");
  fs.writeFileSync(shell, '#!/bin/sh\npwd > "$HOME/started"\n', {
    mode: 0o700,
  });
  const app = spawn(
    process.platform === "linux"
      ? "/opt/t-launcher/t-launcher"
      : path.resolve("release/t-launcher.app/Contents/MacOS/t-launcher"),
    ["--user-data-dir=" + dir],
    {
      env: {
        ...process.env,
        SHELL: shell,
        HOME: dir,
        PATH: "/usr/bin:/bin:/usr/sbin:/sbin",
        XDG_CONFIG_HOME: dir,
        XDG_CACHE_HOME: dir,
      },
      stdio: "inherit",
    },
  );
  const exited = new Promise((resolve) => app.once("close", resolve));
  try {
    for (
      let i = 0;
      i < 150 && !fs.existsSync(marker) && app.exitCode === null;
      i++
    )
      await delay(100);
    assert.ok(fs.existsSync(marker), "Packaged terminal failed to launch");
    assert.equal(
      fs.realpathSync(fs.readFileSync(marker, "utf8").trim()),
      fs.realpathSync(dir),
    );
    assert.ok(fs.existsSync(path.join(dir, "queue.json")));
    console.log("Packaged window and terminal started with system PATH");
  } finally {
    app.kill();
    await exited;
    fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 });
  }
}
check().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
