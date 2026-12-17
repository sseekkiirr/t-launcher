// Only used by the isolated runner test. Pin the single peer and its host key.
const path = require("node:path");
const assert = require("node:assert/strict");
assert.equal(process.env.GITHUB_ACTIONS, "true");
const root = process.argv[2];
const ssh = require("../build/services/ssh.cjs");
const args = ssh.sshArgs;
ssh.sshArgs = (p) => {
  assert.equal(p.host, "runner@127.0.0.1");
  assert.equal(p.port, process.argv[3]);
  return ["-F", path.join(root, "config"), ...args(p)];
};
require("../build/services/qt/file-worker.cjs");
