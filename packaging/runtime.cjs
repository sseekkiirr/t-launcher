const fs = require("node:fs");
const path = require("node:path");
const pkg = require("../package.json");
const copy = (from, to) =>
  fs.cpSync(from, to, { recursive: true, verbatimSymlinks: true });
module.exports = function runtime(res) {
  const app = path.join(res, "app");
  fs.mkdirSync(app);
  fs.writeFileSync(
    path.join(app, "package.json"),
    JSON.stringify({ name: pkg.name, main: pkg.main, version: pkg.version }),
  );
  for (const file of [
    "main.cjs",
    "updates.cjs",
    "update-windows.ps1",
    "preload.cjs",
    "queue.cjs",
    "file-service.cjs",
    "storage.cjs",
    "ssh-errors.cjs",
    "ssh.cjs",
    "dist",
  ])
    copy(file, path.join(app, file));
  const pty = "node_modules/node-pty";
  const mac = process.platform === "darwin";
  const native =
    process.platform === "linux"
      ? "build/Release/pty.node"
      : path.join("prebuilds", process.platform + "-" + process.arch);
  copy(
    mac ? "packaging/rocket-mac.png" : "packaging/rocket.png",
    path.join(app, "rocket.png"),
  );
  for (const file of ["lib", "package.json", "LICENSE", native])
    copy(path.join(pty, file), path.join(app, pty, file));
  if (mac) fs.chmodSync(path.join(app, pty, native, "spawn-helper"), 0o755);
  const added = new Set();
  function dependency(name) {
    if (added.has(name)) return;
    added.add(name);
    const dir = path.join("node_modules", name);
    copy(dir, path.join(app, dir));
    for (const child of Object.keys(
      JSON.parse(fs.readFileSync(path.join(dir, "package.json")))
        .dependencies || {},
    ))
      dependency(child);
  }
  dependency("ssh2-streams");
  for (const name of [
    "react",
    "react-dom",
    "scheduler",
    "lucide-react",
    "prismjs",
    "@xterm/xterm",
    "@xterm/addon-fit",
  ]) {
    copy(
      path.join("node_modules", name, "LICENSE"),
      path.join(res, "licenses", name, "LICENSE"),
    );
  }
  for (const file of ["LICENSE", "LICENSES.chromium.html"])
    copy(
      path.join("node_modules/electron/dist", file),
      path.join(res, "licenses", "electron", file),
    );
};
