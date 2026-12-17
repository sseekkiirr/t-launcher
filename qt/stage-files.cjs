// Stage only the file service and its runtime dependencies.
const fs = require("node:fs"),
  path = require("node:path");
const dest = process.argv[2];
function copy(file) {
  const target = path.join(dest, file);
  fs.mkdirSync(path.dirname(target), { recursive: true });
  fs.cpSync(file, target, { recursive: true });
}
for (const file of [
  "file-service.cjs",
  "queue.cjs",
  "storage.cjs",
  "ssh.cjs",
  "ssh-errors.cjs",
  "qt/file-worker.cjs",
])
  copy(file);
const seen = new Set();
function add(name) {
  if (seen.has(name)) return;
  seen.add(name);
  const folder = path.join("node_modules", name);
  copy(folder);
  for (const child of Object.keys(
    JSON.parse(fs.readFileSync(path.join(folder, "package.json")))
      .dependencies || {},
  ))
    add(child);
}
add("ssh2-streams");
