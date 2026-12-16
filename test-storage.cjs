const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const assert = require("node:assert/strict");
const { randomUUID } = require("node:crypto");
const { local, withStorage, files, copy, tree } = require("./storage.cjs");
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "t-launcher-test-"));
fs.copyFileSync("test-sftp.cjs", tmp + "/ssh");
fs.chmodSync(tmp + "/ssh", 0o700);
process.env.PATH = tmp + ":" + process.env.PATH;
const name = "папка 'test'";
fs.mkdirSync(tmp + "/" + name + "/empty", { recursive: true });
fs.writeFileSync(tmp + "/" + name + "/.hidden", Buffer.alloc(100001, 123));
fs.writeFileSync(tmp + "/" + name + "/two", "new");
const settings = {
  signal: new AbortController().signal,
  ask: () => true,
  include: () => {},
  progress: () => {},
  commit: () => {},
};
const params = (file, name) => ({
  source: tmp + "/" + file,
  folder: tmp,
  name,
  job: randomUUID(),
});
withStorage(["--", "mock.invalid"], async (io) => {
  const dir = await files(io, "list", tmp);
  assert.ok(dir.items.some((item) => item.name === name && item.dir));
  for (const [src, dst, file, target] of [
    [local, io, name, "upload"],
    [io, io, "upload", "server-copy"],
    [io, local, "server-copy", "download"],
    [local, local, "download", "local"],
  ]) {
    const record = params(file, target);
    await copy({ src, dst, record, ...settings });
    assert.deepEqual(
      fs.readFileSync(tmp + "/" + name + "/.hidden"),
      fs.readFileSync(tmp + "/" + target + "/.hidden"),
    );
    assert.ok(fs.existsSync(tmp + "/" + target + "/empty"));
    fs.writeFileSync(tmp + "/" + target + "/extra", "preserved");
    fs.writeFileSync(tmp + "/" + target + "/two", "old");
    await copy({
      src,
      dst,
      record: params(file, target),
      ...settings,
      ask: () => false,
    });
    assert.equal(fs.readFileSync(tmp + "/" + target + "/two", "utf8"), "old");
    await copy({ src, dst, record: params(file, target), ...settings });
    assert.equal(fs.readFileSync(tmp + "/" + target + "/two", "utf8"), "new");
    assert.equal(
      fs.readFileSync(tmp + "/" + target + "/extra", "utf8"),
      "preserved",
    );
  }
  await files(io, "delete", tmp, "server-copy");
  assert.ok(!fs.existsSync(tmp + "/server-copy"));
  await assert.rejects(files(io, "delete", tmp, "../bad"));
  await assert.rejects(
    copy({ src: io, dst: io, record: params("upload", "upload"), ...settings }),
  );
  fs.symlinkSync(tmp, tmp + "/download/link");
  await assert.rejects(tree(io, tmp + "/download"));
  console.log(
    "Local and SFTP folder, conflict, overlap, symlink and deletion tests passed",
  );
}).finally(() => fs.rmSync(tmp, { recursive: true, force: true }));
