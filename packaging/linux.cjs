const fs = require("node:fs");
const path = require("node:path");
const { execFileSync } = require("node:child_process");
const { version } = require("../package.json");
if (process.platform !== "linux" || process.arch !== "x64")
  throw Error("Build on Linux x86-64");
process.chdir(path.resolve(__dirname, ".."));
fs.mkdirSync("release", { recursive: true });
const stage = fs.mkdtempSync(path.resolve("release/.deb-"));
const root = path.join(stage, "opt/t-launcher");
function write(file, text) {
  const dest = path.join(stage, file);
  fs.mkdirSync(path.dirname(dest), { recursive: true });
  fs.writeFileSync(dest, text);
}
try {
  fs.chmodSync(stage, 0o755);
  fs.cpSync("node_modules/electron/dist", root, { recursive: true });
  // dpkg-deb --root-owner-group supplies root ownership at installation.
  const helper = path.join(root, "chrome-sandbox");
  if (!fs.lstatSync(helper).isFile()) throw Error("Invalid sandbox helper");
  fs.chmodSync(helper, 0o4755);
  fs.renameSync(path.join(root, "electron"), path.join(root, "t-launcher"));
  fs.unlinkSync(path.join(root, "resources/default_app.asar"));
  require("./runtime.cjs")(path.join(root, "resources"));
  fs.mkdirSync(path.join(stage, "usr/bin"), { recursive: true });
  fs.symlinkSync(
    "/opt/t-launcher/t-launcher",
    path.join(stage, "usr/bin/t-launcher"),
  );
  write(
    "usr/share/pixmaps/t-launcher.png",
    fs.readFileSync("packaging/rocket.png"),
  );
  write(
    "usr/share/applications/t-launcher.desktop",
    `[Desktop Entry]
Type=Application
Name=t-launcher
Exec=/opt/t-launcher/t-launcher
Icon=t-launcher
Terminal=false
Categories=System;TerminalEmulator;
`,
  );
  write(
    "DEBIAN/control",
    `Package: t-launcher
Version: ${version}
Section: utils
Priority: optional
Architecture: amd64
Maintainer: t-launcher <sseekkiirr@users.noreply.github.com>
Homepage: https://github.com/sseekkiirr/t-launcher
Depends: libc6 (>= 2.35), libgtk-3-0, libnss3, libasound2, libgbm1, libxss1, libx11-xcb1, libxtst6, libxkbcommon0, libdrm2, libnotify4, libatk-bridge2.0-0, openssh-client
Description: Project-based terminal, command library and SFTP file manager
`,
  );
  execFileSync(
    "dpkg-deb",
    [
      "--root-owner-group",
      "-Zxz",
      "-z3",
      "--build",
      stage,
      `release/t-launcher_${version}_amd64.deb`,
    ],
    { stdio: "inherit" },
  );
} finally {
  fs.rmSync(stage, { recursive: true, force: true });
}
