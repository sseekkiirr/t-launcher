// Private line-delimited JSON channel, inherited from the Qt process.
const readline = require("node:readline");
const path = require("node:path");
const profile = process.argv[2];
if (!profile || !path.isAbsolute(profile)) throw Error("Missing profile");
const send = (msg) => process.stdout.write(JSON.stringify(msg) + "\n");
const emit = (event, data) => send({ event, data });
const questions = new Map();
let serial = 0,
  projects = [],
  started = false,
  closing = false;
const service = require("../file-service.cjs")({
  profile,
  projects: () => projects,
  localMachine:
    process.platform === "win32"
      ? "Windows"
      : process.platform === "darwin"
        ? "Mac"
        : "Linux",
  emit,
  error: (title, detail) => emit("error", { title, detail }),
  askConflict: (options) =>
    new Promise((resolve) => {
      if (closing) return resolve({ response: 0 });
      const key = ++serial;
      questions.set(key, resolve);
      emit("conflict", { ...options, key });
    }),
});
async function stop() {
  if (closing) return;
  closing = true;
  for (const reply of questions.values()) reply({ response: 0 });
  await service.stop();
  process.exit(0);
}
const input = readline.createInterface({
  input: process.stdin,
  crlfDelay: Infinity,
});
input.on("close", stop);
input.on("line", async (line) => {
  let id;
  try {
    const msg = JSON.parse(line);
    id = msg.id;
    const { method, args } = msg;
    if (method === "stop") return await stop();
    if (closing) return;
    if (method === "answer") {
      questions.get(args[0])?.(args[1]);
      questions.delete(args[0]);
      return;
    }
    if (method === "projects") {
      projects = args;
      if (!started) {
        service.start();
        started = true;
      }
      return;
    }
    if (!started || !Object.hasOwn(service.api, method))
      throw Error("Unknown operation");
    const result = await service.api[method](...args);
    send({ id, result });
  } catch (e) {
    send({ id, error: e.message });
  }
});
