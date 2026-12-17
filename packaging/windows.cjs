const fs = require("node:fs");
const path = require("node:path");
const { execFileSync } = require("node:child_process");
const {
  NtExecutable,
  NtExecutableResource,
  Data,
  Resource,
} = require("resedit");
const { version } = require("../package.json");

if (process.platform !== "win32" || process.arch !== "x64")
  throw Error("Build on Windows x64");
process.chdir(path.resolve(__dirname, ".."));
fs.mkdirSync("release", { recursive: true });
const stage = fs.mkdtempSync(path.resolve("release/.win-"));
const root = path.join(stage, "t-launcher");
try {
  fs.cpSync("node_modules/electron/dist", root, { recursive: true });
  fs.unlinkSync(path.join(root, "resources/default_app.asar"));
  require("./runtime.cjs")(path.join(root, "resources"));
  const electron = path.join(root, "electron.exe");
  // The customized binary is unsigned. Do not retain Electron's signature.
  const exe = NtExecutable.from(fs.readFileSync(electron), {
    ignoreCert: true,
  });
  const res = NtExecutableResource.from(exe);
  const icon = Data.RawIconItem.from(
    fs.readFileSync("packaging/rocket-win.png"),
    256,
    256,
    32,
  );
  const groups = Resource.IconGroupEntry.fromEntries(res.entries);
  if (!groups.length) throw Error("Electron icon missing");
  for (const { id, lang } of groups) {
    Resource.IconGroupEntry.replaceIconsForResource(res.entries, id, lang, [
      icon,
    ]);
  }
  for (const info of Resource.VersionInfo.fromEntries(res.entries)) {
    info.setFileVersion(version);
    info.setProductVersion(version);
    for (const lang of info.getAllLanguagesForStringValues()) {
      info.setStringValues(lang, {
        FileDescription: "t-launcher",
        ProductName: "t-launcher",
        OriginalFilename: "t-launcher.exe",
        InternalName: "t-launcher",
        CompanyName: "t-launcher",
      });
    }
    info.outputToResourceEntries(res.entries);
  }
  res.outputResource(exe);
  fs.writeFileSync(
    path.join(root, "t-launcher.exe"),
    Buffer.from(exe.generate()),
  );
  fs.unlinkSync(electron);
  const archive = path.resolve(
    "release",
    `t-launcher-${version}-windows-x64.zip`,
  );
  execFileSync("tar.exe", ["-a", "-cf", archive, "-C", stage, "t-launcher"], {
    stdio: "inherit",
  });
  console.log(archive);
} finally {
  fs.rmSync(stage, { recursive: true, force: true, maxRetries: 5 });
}
