#!/usr/bin/env node
// Test substitute for ssh. It accepts only a subsystem request and never uses a network.
const fs = require("node:fs");
const { spawn } = require("node:child_process");
const { setTimeout: delay } = require("node:timers/promises");
const path = require("node:path");
const base = path.dirname(process.argv[1]);
if (
  !process.argv.includes("-s") ||
  process.argv.at(-1) !== "sftp" ||
  process.argv.at(-2) !== "mock.invalid"
)
  process.exit(1);
const server = spawn("/usr/libexec/sftp-server", [], {
  stdio: ["pipe", "pipe", "inherit"],
});
const slow = fs.existsSync(base + "/slow")
  ? Number(fs.readFileSync(base + "/slow", "utf8"))
  : 0;
const drop = fs.existsSync(base + "/drop");
let bytes = 0;
function end() {
  server.kill();
  process.exit(1);
}
process.on("SIGTERM", end);
server.stdin.on("error", end);
process.stdout.on("error", end);
async function pump(input, output, down) {
  let data = Buffer.alloc(0);
  for await (const b of input) {
    data = Buffer.concat([data, b]);
    while (data.length >= 4 && data.length >= data.readUInt32BE() + 4) {
      const n = data.readUInt32BE() + 4;
      const frame = data.subarray(0, n);
      data = data.subarray(n);
      if (frame[4] === (down ? 103 : 6)) {
        if (slow) await delay(slow);
        if (down) {
          bytes += frame.readUInt32BE(9);
          fs.writeFileSync(base + "/bytes", String(bytes));
        }
      }
      output.write(frame);
      if (down && drop && bytes >= 1048576) {
        fs.unlinkSync(base + "/drop");
        await delay(15);
        end();
      }
    }
  }
  output.end();
}
pump(process.stdin, server.stdin, false).catch(end);
pump(server.stdout, process.stdout, true).catch(end);
