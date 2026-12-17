const { test } = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs/promises");
const os = require("node:os");
const path = require("node:path");
const { createHash } = require("node:crypto");
const { newer, parseManifest, download, replaceApp } = require("./updates.cjs");
const hash = createHash("sha256").update("archive").digest("hex");
const lines = [
  "t-launcher-1.10.2-windows-x64.zip",
  "t-launcher-1.10.2-macos-arm64.zip",
  "t-launcher_1.10.2_amd64.deb",
]
  .map((file) => hash + "  " + file)
  .join("\r\n");
async function temporary(t) {
  const dir = await fs.mkdtemp(path.join(os.tmpdir(), "launcher-update-test-"));
  t.after(() => fs.rm(dir, { recursive: true, force: true }));
  return dir;
}
test("platform selection and version comparison", () => {
  for (const [platform, arch] of [
    ["darwin", "arm64"],
    ["win32", "x64"],
    ["linux", "x64"],
  ]) {
    const item = parseManifest(lines, platform, arch);
    assert.equal(item.version, "1.10.2");
    assert.equal(item.hash, hash);
  }
  assert.throws(() => parseManifest(lines, "linux", "arm64"));
  assert.throws(() =>
    parseManifest(
      hash + "  ../t-launcher-1.10.2-windows-x64.zip",
      "win32",
      "x64",
    ),
  );
  assert(newer("1.10.2", "1.9.9"));
  assert(!newer("1.10.2", "1.10.2"));
  assert(!newer("1.10.2", "2.0.0"));
});
test("verify the package before installation", async (t) => {
  const info = parseManifest(lines);
  const dir = await temporary(t);
  const file = await download(
    info,
    dir,
    () => {},
    async () => new Response("archive"),
  );
  assert.equal(await fs.readFile(file, "utf8"), "archive");
  await fs.unlink(file);
  await assert.rejects(
    download(
      info,
      dir,
      () => {},
      async () => new Response("wrong"),
    ),
    /SHA-256/,
  );
});
test("restore the installed app on failed replacement", async (t) => {
  const root = await temporary(t);
  const current = path.join(root, "current"),
    next = path.join(root, "next"),
    backup = path.join(root, "backup");
  await fs.mkdir(current);
  await fs.writeFile(path.join(current, "old"), "old");
  await assert.rejects(replaceApp(current, next, backup));
  assert.equal(await fs.readFile(path.join(current, "old"), "utf8"), "old");
  await fs.mkdir(next);
  await replaceApp(current, next, backup);
  assert.equal(await fs.readFile(path.join(backup, "old"), "utf8"), "old");
  assert.deepEqual(await fs.readdir(current), []);
});
