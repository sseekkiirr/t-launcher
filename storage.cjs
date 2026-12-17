const { sshHint } = require("./ssh-errors.cjs");
const fs = require("node:fs/promises");
const nativePath = require("node:path");
const path = nativePath.posix;
const windows = process.platform === "win32";
const os = require("node:os");
const { spawn } = require("node:child_process");
// ssh2-streams captures the legacy alias once when loaded.
const util = require("node:util");
const legacyDate = util.isDate;
if (!legacyDate) util.isDate = util.types.isDate;
const { SFTPStream } = require("ssh2-streams");
if (!legacyDate) delete util.isDate;
const { createHash, randomUUID } = require("node:crypto");

function checkName(name) {
  if (
    typeof name !== "string" ||
    !name ||
    name === "." ||
    name === ".." ||
    name.includes("/") ||
    (windows &&
      (/[\\:*?"<>|]|[. ]$/.test(name) ||
        /^(con|prn|aux|nul|com[1-9]|lpt[1-9])(?:\.|$)/i.test(name))) ||
    name.includes("\0")
  )
    throw Error("Недопустимое имя файла");
  return name;
}
function describe(stat) {
  return {
    kind: stat.isDirectory()
      ? "папка"
      : stat.isFile()
        ? "файл"
        : stat.isSymbolicLink()
          ? "ссылка"
          : "спецфайл",
    size: stat.size,
    mode: stat.mode,
    stamp: JSON.stringify([
      stat.size,
      stat.mtimeMs ?? stat.mtime,
      stat.ctimeMs,
      stat.ino,
      stat.mode,
    ]),
  };
}
const local = {
  async home() {
    return os.homedir();
  },
  realpath: fs.realpath,
  lstat: fs.lstat,
  unlink: fs.unlink,
  rmdir: fs.rmdir,
  rename: fs.rename,
  chmod: fs.chmod,
  mkdir: (p) => fs.mkdir(p, { mode: 0o700 }),
  list: (p) =>
    fs
      .readdir(p, { withFileTypes: true })
      .then((items) =>
        items.map((i) => ({ name: i.name, dir: i.isDirectory() })),
      ),
  open: (p, mode) => fs.open(p, mode, 0o600),
  close: (h) => h.close(),
  async read(h, buf, off, len, pos) {
    return (await h.read(buf, off, len, pos)).bytesRead;
  },
  async write(h, buf, pos) {
    let n = 0;
    while (n < buf.length) {
      const { bytesWritten } = await h.write(buf, n, buf.length - n, pos + n);
      if (!bytesWritten) throw Error("Ошибка записи");
      n += bytesWritten;
    }
  },
};

// OpenSSH owns host verification, config, agents, jump hosts and authentication.
// Its only remote request is the SFTP subsystem, never a shell command.
async function connect(args, signal) {
  const proc = spawn("ssh", [
    "-T",
    "-s",
    "-o",
    "BatchMode=yes",
    "-o",
    "ConnectTimeout=10",
    "-o",
    "ServerAliveInterval=10",
    "-o",
    "ServerAliveCountMax=2",
    ...args,
    "sftp",
  ]);
  const stream = new SFTPStream();
  let stderr = "",
    failure;
  const pending = new Set();
  proc.stderr.on("data", (d) => (stderr = (stderr + d).slice(-4096)));
  function fail(e) {
    if (failure) return;
    const raw = stderr.trim() || e?.message || "Соединение SFTP прервано";
    failure = Error(sshHint(raw) || raw);
    for (const reject of pending) reject(failure);
    pending.clear();
    proc.kill();
  }
  function abort() {
    fail(Error("Передача приостановлена"));
  }
  function end() {
    signal?.removeEventListener("abort", abort);
    proc.stdin.end();
    proc.kill();
  }
  for (const s of [proc, proc.stdin, proc.stdout, stream]) s.on("error", fail);
  proc.on("close", () => fail());
  proc.stdout.on("end", () => fail());
  const ready = new Promise((resolve, reject) => {
    pending.add(reject);
    stream.once("ready", () => {
      pending.delete(reject);
      resolve();
    });
  });
  signal?.addEventListener("abort", abort, { once: true });
  if (signal?.aborted) abort();
  proc.stdout.pipe(stream).pipe(proc.stdin);
  try {
    await ready;
  } catch (e) {
    end();
    throw e;
  }
  function call(method, ...values) {
    if (failure) return Promise.reject(failure);
    return new Promise((resolve, reject) => {
      pending.add(reject);
      try {
        stream[method](...values, (err, value) => {
          pending.delete(reject);
          if (err) reject(err);
          else resolve(value);
        });
      } catch (e) {
        pending.delete(reject);
        reject(e);
      }
    });
  }
  return {
    end,
    home: () => call("realpath", "."),
    realpath: (p) => call("realpath", p),
    lstat: (p) => call("lstat", p),
    unlink: (p) => call("unlink", p),
    rmdir: (p) => call("rmdir", p),
    rename: (a, b) => call("rename", a, b),
    mkdir: (p) => call("mkdir", p, 0o700),
    chmod: (p, m) => call("chmod", p, m),
    async list(p) {
      const rows = await call("readdir", p);
      return rows
        .filter((r) => r.filename !== "." && r.filename !== "..")
        .map((r) => ({
          name: checkName(r.filename),
          dir: r.attrs.isDirectory(),
        }));
    },
    open: (p, mode) => call("open", p, mode, 0o600),
    close: (h) => call("close", h),
    read: (...values) => call("readData", ...values),
    write: (h, b, pos) => call("writeData", h, b, 0, b.length, pos),
  };
}
async function withStorage(args, fn, signal) {
  const remote = args ? await connect(args, signal) : null;
  try {
    return await fn(remote || local);
  } finally {
    remote?.end();
  }
}
async function stat(io, p) {
  try {
    return describe(await io.lstat(p));
  } catch (e) {
    if (e.code === 2 || e.code === "ENOENT") return null;
    throw e;
  }
}
async function remove(io, p) {
  const item = await stat(io, p);
  if (!item) return;
  if (item.kind !== "папка") return io.unlink(p);
  for (const { name } of await io.list(p))
    await remove(io, path.join(p, checkName(name)));
  await io.rmdir(p);
}
async function files(io, action, folder, name) {
  const raw = folder || "~";
  const paths = io === local ? nativePath : path;
  const absolute = paths.isAbsolute(raw)
    ? raw
    : paths.join(
        await io.home(),
        raw.replace(io === local && windows ? /^~([\\/]|$)/ : /^~(\/|$)/, ""),
      );
  const resolved = await io.realpath(absolute);
  const dir =
    io === local && windows ? resolved.replaceAll("\\", "/") : resolved;
  if (action === "delete") {
    await remove(io, path.join(dir, checkName(name)));
    return {};
  }
  if (action !== "list") throw Error("Неизвестная операция");
  const items = (await io.list(dir)).map((item) => ({
    ...item,
    path: path.join(dir, item.name),
  }));
  return { path: dir, parent: paths.dirname(dir), items };
}
async function tree(io, source, signal) {
  const dirs = [],
    files = new Map();
  async function walk(relative) {
    signal?.throwIfAborted();
    const p = path.join(source, relative);
    const obj = await stat(io, p);
    if (!obj) throw Error("Файл отсутствует: " + p);
    if (obj.kind === "папка") {
      dirs.push(relative);
      const entries = await io.list(p);
      for (const { name } of entries.sort((a, b) =>
        a.name.localeCompare(b.name),
      ))
        await walk(path.join(relative, checkName(name)));
    } else if (obj.kind === "файл") files.set(relative, obj);
    else throw Error("Ссылки и специальные файлы не поддерживаются: " + p);
  }
  await walk("");
  return { dirs, files };
}
function cachePath(folder, job) {
  if (!/^[0-9a-f-]{36}$/.test(job)) throw Error("Неверное задание");
  return path.join(folder, ".t-launcher-" + job);
}
async function discard(io, folder, job) {
  await remove(io, cachePath(folder, job));
}
const hash = (value) => createHash("sha256").update(value).digest("hex");
const BLOCK = 32768;
async function readBlock(io, h, pos, size) {
  const b = Buffer.allocUnsafe(size);
  let n = 0;
  while (n < size) {
    const bytes = await io.read(h, b, n, size - n, pos + n);
    if (!bytes) throw Error("Не удалось прочитать весь файл");
    n += bytes;
  }
  return b;
}
async function copyFile(src, dst, item, signal, report) {
  const { source, temp, info } = item;
  const input = await src.open(source, "r");
  let output;
  try {
    output = await dst.open(temp, item.offset ? "r+" : "wx");
    for (let pos = item.offset; pos < info.size;) {
      signal.throwIfAborted();
      const reads = [];
      for (let i = 0; i < 8 && pos < info.size; i++) {
        const size = Math.min(BLOCK, info.size - pos);
        reads.push(readBlock(src, input, pos, size));
        pos += size;
      }
      const blocks = await Promise.all(reads);
      signal.throwIfAborted();
      let start = item.offset;
      await Promise.all(
        blocks.map((b) => {
          const offset = start;
          start += b.length;
          return dst.write(output, b, offset);
        }),
      );
      const delta = pos - item.offset;
      item.offset = pos;
      report(delta);
    }
  } finally {
    await Promise.allSettled([
      src.close(input),
      ...(output ? [dst.close(output)] : []),
    ]);
  }
  if ((await stat(src, source))?.stamp !== info.stamp)
    throw Error("Исходный файл изменился: " + source);
  if ((await stat(dst, temp))?.size !== info.size)
    throw Error("Неверный размер копии: " + source);
  await dst.chmod(temp, info.mode & 0o100 ? 0o700 : 0o600);
}

async function copy({
  src,
  dst,
  record,
  signal,
  ask,
  progress,
  commit,
  include,
}) {
  const { source, folder, name, job, children } = record;
  const target = path.join(folder, checkName(name));
  const cache = cachePath(folder, job);
  if (
    src === dst &&
    (source === target ||
      source === "/" ||
      target.startsWith(source + "/") ||
      source.startsWith(target + "/"))
  )
    throw Error("Пути пересекаются");
  const entries = await tree(src, source, signal);
  const names = children
    ? children.filter((c) => c.state === "pending").map((c) => c.path)
    : [...entries.files.keys()];
  const plan = [],
    directories = [],
    blocked = new Set(),
    fresh = new Set();
  const skip = (p) =>
    blocked.has(path.dirname(p) === "." ? "" : path.dirname(p));
  const parent = (p) => (path.dirname(p) === "." ? "" : path.dirname(p));
  for (const rel of entries.dirs) {
    signal.throwIfAborted();
    if (rel && skip(rel)) {
      blocked.add(rel);
      continue;
    }
    const dest = path.join(target, rel);
    const old = rel && fresh.has(parent(rel)) ? null : await stat(dst, dest);
    if (old?.kind === "папка") continue;
    if (old && !(await ask(dest, "папка", old))) {
      blocked.add(rel);
      continue;
    }
    fresh.add(rel);
    directories.push({ dest, old });
  }
  const saved = (record.offsets ??= {});
  for (const rel of names) {
    signal.throwIfAborted();
    const info = entries.files.get(rel);
    if (!info) throw Error("Исходный файл отсутствует: " + rel);
    if (skip(rel)) continue;
    const dest = path.join(target, rel);
    const old = fresh.has(parent(rel)) ? null : await stat(dst, dest);
    if (old && !(await ask(dest, "файл", old))) continue;
    const key = hash(JSON.stringify([rel, info.stamp]));
    const temp = path.join(cache, key);
    plan.push({
      rel,
      source: path.join(source, rel),
      dest,
      old,
      info,
      temp,
      key,
      offset: 0,
    });
    include(rel);
  }
  signal.throwIfAborted();
  const prior = await stat(dst, cache);
  if (!prior) await dst.mkdir(cache);
  else if (prior.kind !== "папка")
    throw Error("Недопустимый каталог временных данных");
  for (const item of plan) {
    const existing = await stat(dst, item.temp);
    if (
      existing?.kind === "файл" &&
      existing.size >= saved[item.key] &&
      saved[item.key] > 0 &&
      existing.size <= item.info.size
    )
      item.offset = saved[item.key];
    else if (existing) await dst.unlink(item.temp);
  }
  const total = plan.reduce((n, x) => n + x.info.size, 0);
  let done = plan.reduce((n, x) => n + x.offset, 0),
    last = 0;
  for (const item of plan) {
    signal.throwIfAborted();
    const file = path.join(name, item.rel);
    progress({ file, done, total });
    await copyFile(src, dst, item, signal, (n) => {
      saved[item.key] = item.offset;
      done += n;
      if (Date.now() - last >= 120 || done === total) {
        last = Date.now();
        progress({ file, done, total });
      }
    });
  }
  signal.throwIfAborted();
  commit();
  for (const item of [...directories, ...plan]) {
    const { dest, old, temp } = item;
    const current = await stat(dst, dest);
    if (current?.stamp !== old?.stamp) throw Error("Объект изменился: " + dest);
    const backup = path.join(folder, ".t-launcher-backup-" + randomUUID());
    if (old) await dst.rename(dest, backup);
    try {
      if (temp) await dst.rename(temp, dest);
      else await dst.mkdir(dest);
    } catch (e) {
      if (old) await dst.rename(backup, dest);
      throw e;
    }
    if (old) await remove(dst, backup);
  }
  if (!children?.some((c) => c.state === "paused")) await remove(dst, cache);
}
module.exports = { local, withStorage, tree, files, copy, discard };
