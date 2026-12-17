const fs = require("node:fs");
const path = require("node:path");
const { execFileSync } = require("node:child_process");
const pkg = require("../package.json");
if (process.platform !== "darwin") throw Error("Build on macOS");
process.chdir(path.resolve(__dirname, ".."));
const out = path.resolve("release");
fs.mkdirSync(out, { recursive: true });
const stage = fs.mkdtempSync(path.join(out, ".build-"));
const bundle = path.join(stage, "t-launcher.app");
const dest = path.join(out, "t-launcher.app");
const contents = path.join(bundle, "Contents");
const res = path.join(contents, "Resources");
const app = path.join(res, "app");
const copy = (from, to) =>
  fs.cpSync(from, to, { recursive: true, verbatimSymlinks: true });
const exec = (cmd, ...args) => execFileSync(cmd, args, { stdio: "inherit" });
try {
  exec("ditto", "node_modules/electron/dist/Electron.app", bundle);
  const info = path.join(contents, "Info.plist");
  const values = {
    CFBundleName: pkg.name,
    CFBundleDisplayName: pkg.name,
    CFBundleIdentifier: "local.t-launcher.desktop",
    CFBundleShortVersionString: pkg.version,
    CFBundleVersion: pkg.version,
    CFBundleExecutable: pkg.name,
    CFBundleIconFile: "launcher.icns",
  };
  for (const [k, v] of Object.entries(values))
    exec("plutil", "-replace", k, "-string", v, info);
  exec("plutil", "-remove", "ElectronAsarIntegrity", info);
  fs.renameSync(
    path.join(contents, "MacOS", "Electron"),
    path.join(contents, "MacOS", pkg.name),
  );
  fs.unlinkSync(path.join(res, "default_app.asar"));
  const icons = path.join(stage, "launcher.iconset");
  fs.mkdirSync(icons);
  exec(
    "swift",
    "-module-cache-path",
    path.resolve("node_modules/.cache/swift"),
    "packaging/icon.swift",
    icons,
    path.join(out, "t-launcher.png"),
  );
  copy(
    path.join(icons, "icon_256x256.png"),
    path.join(out, "t-launcher-mac.png"),
  );
  // ICNS stores each PNG in a typed chunk with a big-endian length.
  function chunk(type, data) {
    const head = Buffer.alloc(8);
    head.write(type);
    head.writeUInt32BE(8 + data.length, 4);
    return Buffer.concat([head, data]);
  }
  const sizes = {
    icp4: 16,
    icp5: 32,
    icp6: 64,
    ic07: 128,
    ic08: 256,
    ic09: 512,
    ic10: 1024,
    ic11: 32,
    ic12: 64,
    ic13: 256,
    ic14: 512,
  };
  const images = Object.entries(sizes).map(([id, px]) => {
    const retina = id.startsWith("ic1") || px === 64;
    const n = retina ? px / 2 : px;
    return chunk(
      id,
      fs.readFileSync(
        path.join(
          icons,
          "icon_" + n + "x" + n + (retina ? "@2x" : "") + ".png",
        ),
      ),
    );
  });
  fs.writeFileSync(
    path.join(res, "launcher.icns"),
    chunk("icns", Buffer.concat(images)),
  );
  fs.mkdirSync(app);
  fs.writeFileSync(
    path.join(app, "package.json"),
    JSON.stringify({ name: pkg.name, main: pkg.main, version: pkg.version }),
  );
  for (const file of [
    "main.cjs",
    "preload.cjs",
    "queue.cjs",
    "storage.cjs",
    "ssh-errors.cjs",
    "dist",
  ])
    copy(file, path.join(app, file));
  const pty = "node_modules/node-pty";
  const native = "prebuilds/darwin-" + process.arch;
  for (const file of ["lib", "package.json", "LICENSE", native])
    copy(path.join(pty, file), path.join(app, pty, file));
  fs.chmodSync(path.join(app, pty, native, "spawn-helper"), 0o755);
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
  exec("codesign", "--force", "--deep", "--sign", "-", bundle);
  exec("codesign", "--verify", "--deep", "--strict", bundle);
  const previous = path.join(stage, "previous.app");
  if (fs.existsSync(dest)) {
    if (!fs.existsSync(path.join(dest, "Contents/Resources/app/storage.cjs")))
      throw Error("Unknown existing app in release");
    fs.renameSync(dest, previous);
  }
  try {
    fs.renameSync(bundle, dest);
  } catch (e) {
    if (fs.existsSync(previous)) fs.renameSync(previous, dest);
    throw e;
  }
  console.log(dest);
} finally {
  fs.rmSync(stage, { recursive: true, force: true });
}
