const assert = require("node:assert/strict");
const path = require("node:path");
const fs = require("node:fs/promises");
const { randomBytes } = require("node:crypto");
const { execFile } = require("node:child_process");
const { promisify } = require("node:util");
const { sshArgs } = require("../ssh.cjs");
const storage = require("../storage.cjs");

let phase = "SSH login";
async function test() {
  assert.equal(process.env.GITHUB_ACTIONS, "true");
  const [dir, port] = process.argv.slice(2);
  const args = [
    "-F",
    path.join(dir, "config"),
    ...sshArgs({
      host: "runner@127.0.0.1",
      port,
      key: path.join(dir, "identity"),
    }),
  ];
  const { stdout } = await promisify(execFile)("ssh", ["-tt", ...args, "pwd"], {
    timeout: 12000,
  });
  assert.match(stdout, /\/test-workspace/);
  console.log("SSH key authentication, PTY and command output passed");
  const bytes = randomBytes(8192);
  phase = "SFTP login";
  await storage.withStorage(args, async (io) => {
    const folder = "/test folder";
    phase = "SFTP mkdir";
    await io.mkdir(folder);
    const target = folder + "/check.bin";
    phase = "SFTP write";
    let handle = await io.open(target, "wx");
    try {
      await io.write(handle, bytes, 0);
    } finally {
      await io.close(handle);
    }
    phase = "SFTP rename/list";
    await io.rename(target, folder + "/data.bin");
    const listing = await storage.files(io, "list", folder);
    assert.deepEqual(
      listing.items.map((i) => i.name),
      ["data.bin"],
    );
    assert.deepEqual(
      await fs.readFile(path.join(dir, "sftp", "test folder", "data.bin")),
      bytes,
    );
    phase = "SFTP read";
    const received = Buffer.alloc(bytes.length);
    handle = await io.open(listing.items[0].path, "r");
    try {
      let offset = 0;
      while (offset < received.length) {
        const n = await io.read(
          handle,
          received,
          offset,
          received.length - offset,
          offset,
        );
        assert(n > 0);
        offset += n;
      }
    } finally {
      await io.close(handle);
    }
    assert.deepEqual(received, bytes);
    phase = "SFTP cleanup";
    await storage.files(io, "delete", "/", "test folder");
    assert.deepEqual((await storage.files(io, "list", "/")).items, []);
  });
  console.log("SFTP list, write, rename, read and cleanup passed");
}
test().catch((error) => {
  console.error(error);
  const detail = String(error.stderr || error.message)
    .slice(0, 600)
    .replace(/[\r\n]+/g, " ");
  console.error("::error title=" + phase + "::" + detail);
  process.exitCode = 1;
});
