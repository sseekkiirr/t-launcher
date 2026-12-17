const fs = require("node:fs/promises");
const os = require("node:os");
const path = require("node:path");
const { stageArchive, replaceApp } = require("../updates.cjs");
const { version } = require("../package.json");

async function verify() {
  const mac = process.platform === "darwin";
  const target = mac ? "macos-arm64" : "windows-x64";
  const archive = path.resolve("release", "t-launcher-" + version + "-" + target + ".zip");
  const root = await fs.mkdtemp(path.join(os.tmpdir(), "launcher stage "));
  try {
    const current = path.join(root, mac ? "t-launcher.app" : "t-launcher");
    const backup = path.join(root, "backup");
    await fs.mkdir(current);
    const { next } = await stageArchive(archive, version, current);
    await replaceApp(current, next, backup);
    await fs.access(backup);
    await fs.access(path.join(current, mac ? "Contents/Resources" : "resources", "app", "updates.cjs"));
  } finally {
    await fs.rm(root, { recursive: true, force: true, maxRetries: 3 });
  }
}
verify().catch((error) => {
  console.error("::error::" + error.message);
  process.exitCode = 1;
});
