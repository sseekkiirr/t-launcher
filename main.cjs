const {
  app,
  BrowserWindow,
  ipcMain,
  safeStorage,
  dialog,
} = require("electron");
const fs = require("fs"),
  path = require("path"),
  os = require("os"),
  pty = require("node-pty");
const { spawn } = require("child_process"),
  { randomUUID } = require("crypto");
const helper = path.join(
  __dirname,
  "node_modules/node-pty/prebuilds",
  process.platform + "-" + process.arch,
  "spawn-helper",
);
if (fs.existsSync(helper) && !(fs.statSync(helper).mode & 0o100))
  fs.chmodSync(helper, 0o755);
const home = os.homedir(),
  sshDir = path.join(home, ".ssh");
const fileCode = fs.readFileSync(path.join(__dirname, "files.py"), "utf8");
const quote = (s) => "'" + s.replaceAll("'", "'\\''") + "'";
const sessions = new Map();
let win, state, file;
const project = (id) => {
  const p = state.projects.find((p) => p.id === id);
  if (!p) throw Error("Проект закрыт");
  return p;
};
function view() {
  return {
    ...state,
    projects: state.projects.map(({ secret, ...p }) => ({
      ...p,
      hasSecret: !!secret,
    })),
  };
}
function save(next) {
  fs.writeFileSync(file + ".tmp", JSON.stringify(next), { mode: 0o600 });
  fs.renameSync(file + ".tmp", file);
  state = next;
  return view();
}
function metadata() {
  let keys = [],
    hosts = [];
  if (fs.existsSync(sshDir)) {
    for (const name of fs.readdirSync(sshDir)) {
      const f = path.join(sshDir, name);
      if (name === "config") {
        const config = fs.readFileSync(f, "utf8");
        for (const m of config.matchAll(/^\s*IdentityFile\s+([^#\n]+)/gim))
          keys.push(
            m[1]
              .trim()
              .replace(/^"|"$/g, "")
              .replace(/^~\//, home + "/"),
          );
        for (const m of config.matchAll(/^\s*Host\s+([^#\n]+)/gim))
          hosts.push(
            ...m[1]
              .trim()
              .split(/\s+/)
              .filter((h) => /^[\w.-]+$/.test(h)),
          );
      }
      if (name.endsWith(".pub") && fs.existsSync(f.slice(0, -4)))
        keys.push(f.slice(0, -4));
      else if (/^id_[\w-]+$/.test(name)) keys.push(f);
    }
  }
  return { keys: [...new Set(keys)], hosts, home };
}
function sshArgs(p) {
  if (
    !/^(?!-)[\w.@:-]+$/.test(p.host) ||
    (p.port && (!/^\d+$/.test(p.port) || +p.port > 65535 || +p.port < 1))
  )
    throw Error("Проверьте SSH-адрес и порт");
  return [
    ...(p.port ? ["-p", p.port] : []),
    ...(p.key ? ["-i", p.key] : []),
    "--",
    p.host,
  ];
}
const localPath = (p) =>
  path.resolve((p.folder || home).replace(/^~(?=\/|$)/, home));
const cd = (p) =>
  p.folder
    ? "cd -- " +
      (p.folder === "~"
        ? "~"
        : p.folder.startsWith("~/")
          ? "~/" + quote(p.folder.slice(2))
          : quote(p.folder)) +
      " && "
    : "";
function run(p, cmd, args, input, auth) {
  return new Promise((resolve, reject) => {
    const child = p.host
      ? spawn("ssh", [
          "-T",
          "-o",
          "BatchMode=yes",
          "-o",
          "ConnectTimeout=10",
          ...sshArgs(p),
          auth ? cd(p) + cmd : cmd + " " + args.map(quote).join(" "),
        ])
      : spawn(cmd, args, { cwd: auth ? localPath(p) : home });
    let out = "",
      err = "",
      sent = false;
    child.on("error", reject);
    child.stdin.on("error", () => {});
    if (!auth) child.stdin.end(input);
    for (const stream of [child.stdout, child.stderr])
      stream.setEncoding("utf8");
    child.stdout.on("data", (s) => {
      out += s;
    });
    child.stderr.on("data", (s) => {
      err += s;
      if (auth && !sent && err.includes(auth)) {
        sent = true;
        try {
          child.stdin.end(
            safeStorage.decryptString(Buffer.from(p.secret, "base64")) + "\n",
          );
        } catch (e) {
          child.kill();
          reject(e);
        }
        err = err.replace(auth, "");
      }
    });
    child.on("close", (code) =>
      code ? reject(Error(err || out || "Код " + code)) : resolve(out + err),
    );
  });
}
function close(id) {
  const t = sessions.get(id);
  sessions.delete(id);
  t?.proc.kill();
}
const TransferQueue = require("./queue.cjs");
let queue;
let queueDir,
  closing = false;
const queuePath = (job) => path.join(queueDir, job + ".json");
function saveJob(record) {
  const filename = queuePath(record.job);
  fs.writeFileSync(filename + ".tmp", JSON.stringify(record), { mode: 0o600 });
  fs.renameSync(filename + ".tmp", filename);
}
function restoreJobs() {
  queue = new TransferQueue(
    path.join(app.getPath("userData"), "queue.json"),
    (data) => {
      if (!win.isDestroyed()) win.webContents.send("queue-state", data);
    },
  );
  queueDir = path.join(app.getPath("userData"), "transfers");
  fs.mkdirSync(queueDir, { recursive: true, mode: 0o700 });
  for (const filename of fs.readdirSync(queueDir)) {
    if (!/^[a-f0-9-]{36}\.json$/.test(filename)) continue;
    try {
      const record = JSON.parse(
        fs.readFileSync(path.join(queueDir, filename), "utf8"),
      );
      if (record.job + ".json" !== filename || record.version !== 1)
        throw Error("Некорректная запись");
      const { endpoint, fromLocal, source, folder, name, toLocal } = record;
      transfer(
        endpoint,
        fromLocal,
        source,
        folder,
        name,
        toLocal,
        record,
      ).catch((e) => {
        if (!win.isDestroyed())
          dialog.showErrorBox("Ошибка передачи", e.message);
      });
    } catch (e) {
      dialog.showErrorBox(
        "Не удалось прочитать очередь",
        filename + " · " + e.message,
      );
    }
  }
}
async function transfer(
  p,
  fromLocal,
  source,
  folder,
  name,
  toLocal,
  restored,
  directory = false,
) {
  if (closing) return;

  const code = fs.readFileSync(path.join(__dirname, "transfer.py"), "utf8");
  function start(local, args) {
    const params = ["-c", code, JSON.stringify(args)];
    return local || !p.host
      ? spawn("python3", params)
      : spawn("ssh", [
          "-T",
          "-o",
          "BatchMode=yes",
          "-o",
          "ConnectTimeout=10",
          "-o",
          "ServerAliveInterval=10",
          "-o",
          "ServerAliveCountMax=2",
          ...sshArgs(p),
          "python3 " + params.map(quote).join(" "),
        ]);
  }
  const same = fromLocal === toLocal;
  const job = restored?.job ?? randomUUID();
  const choices = new Map(restored?.choices);
  const endpoint = {
    id: p.id,
    name: p.name,
    host: p.host,
    port: p.port,
    key: p.key,
  };
  const record = {
    version: 1,
    job,
    endpoint,
    fromLocal,
    source,
    folder,
    name,
    toLocal,
    directory: restored?.directory ?? directory,
    children: restored?.children,
    progress: restored?.progress || {},
  };
  let lastWrite = 0;
  function persist() {
    record.choices = [...choices];
    record.childrenHeld = childrenHeld;
    record.manual = manual;
    record.started = started;
    saveJob(record);
    lastWrite = Date.now();
  }
  let finish;
  const settled = new Promise((resolve) => {
    finish = resolve;
  });
  let snapshot = {
    job,
    directory: record.directory,
    children: record.children,
    ...record.progress,
  };

  let cancelled = false,
    committing = false,
    paused = false,
    stop,
    wake;
  const notify = (phase, extra = {}) => {
    snapshot = { ...snapshot, phase, ...extra };
    if (phase === "copying" && extra.done !== undefined) {
      record.progress = extra;
      if (Date.now() - lastWrite >= 1000) persist();
    }
    if (!win.isDestroyed()) {
      const { children, ...brief } = snapshot;
      win.webContents.send(
        "transfer-progress",
        phase === "copying" && !extra.children ? brief : snapshot,
      );
    }
  };
  const route = same
    ? p.host || "Mac"
    : fromLocal
      ? "Mac → " + p.host
      : p.host + " → Mac";

  const details = {
    name,
    route,
    project: p.name,
    source,
    destination: path.join(folder, name),
  };
  let manual = !!restored?.manual,
    started = restored ? restored.started !== false : false;
  let held = !!restored,
    restoredWait = !!restored && !manual;
  function queued() {
    notify("queued", { ...details, reason: "", restored: false });
  }
  function endpointValid() {
    const current = state.projects.find((row) => row.id === p.id);
    return (
      current &&
      ["host", "port", "key"].every((k) => (p[k] || "") === (current[k] || ""))
    );
  }
  function halt() {
    if (committing || cancelled || paused) return;
    paused = true;
    notify("pausing");
    stop?.();
  }
  let scanning,
    childrenHeld = !!restored?.childrenHeld;
  const included = new Set();
  function pending() {
    return record.children?.filter((c) => c.state === "pending") || [];
  }
  function hasPaused() {
    return record.children?.some((c) => c.state === "paused");
  }
  function publish() {
    persist();
    notify(snapshot.phase, { children: record.children });
  }
  async function scan() {
    if (!record.directory || record.children) return;
    if (!endpointValid()) throw Error("Параметры подключения изменились");
    if (!scanning)
      scanning = run(
        fromLocal ? {} : p,
        "python3",
        ["-c", code, JSON.stringify(["inventory", source])],
        "",
      )
        .then((output) => {
          if (cancelled || closing || !queue.jobs.has(job)) return;
          record.children = JSON.parse(output).map(([path, size]) => ({
            path,
            size,
            state: "pending",
          }));
          publish();
        })
        .finally(() => {
          scanning = null;
        });
    await scanning;
  }
  function editChild(action, file, target) {
    if (closing || committing || cancelled) return;
    const files = record.children || [];
    const index = files.findIndex((c) => c.path === file);
    const child = files[index];
    if (!child || !["pending", "paused"].includes(child.state)) return;
    if (action === "move") {
      const to = files.findIndex((c) => c.path === target);
      if (to < 0 || to === index) return;
      files.splice(index, 1);
      files.splice(to, 0, child);
    } else if (action === "pause") child.state = "paused";
    else if (action === "cancel") child.state = "cancelled";
    else if (action === "resume") child.state = "pending";
    else return;
    publish();
    if (!pending().length && !hasPaused()) return control.cancel();
    if (childrenHeld && pending().length) {
      childrenHeld = false;
      if (!manual && !restoredWait) control.resume();
    } else if (!wake) halt();
  }
  const control = {
    scan,
    editChild,
    snapshot: () => snapshot,
    ready: () => !!wake && !held && !cancelled,
    start() {
      if (!endpointValid()) {
        held = true;
        notify("interrupted", {
          reason:
            "Параметры проекта изменились. Восстановите исходное подключение.",
        });
        return false;
      }
      const resolve = wake;
      wake = null;
      resolve();
      return true;
    },
    yieldSlot: halt,
    restore() {
      if (!restoredWait || cancelled) return;
      restoredWait = false;
      held = false;
      queued();
    },
    suspend() {
      if (!committing && !cancelled) {
        paused = true;
        stop?.();
        wake?.();
      }
      return settled;
    },
    cancel() {
      if (cancelled || committing) return;
      cancelled = true;
      notify("cancelling");
      stop?.();
      wake?.();
    },
    pause() {
      if (committing || cancelled || manual) return;
      manual = true;
      held = true;
      restoredWait = false;
      persist();
      if (wake) notify("paused", { restored: false });
      else halt();
      queue.schedule();
    },
    resume() {
      if (closing || cancelled || !wake) return;
      if (childrenHeld) {
        for (const child of record.children)
          if (child.state === "paused") child.state = "pending";
        childrenHeld = false;
      }
      manual = false;
      held = false;
      restoredWait = false;
      persist();
      queued();
      queue.schedule();
    },
  };
  async function attempt() {
    included.clear();
    const batch = pending();
    const token = randomUUID();
    const reader = same ? null : start(fromLocal, ["send", source]);
    const writer = start(toLocal, [
      record.directory ? "batch" : "receive",
      folder,
      name,
      token,
      same ? source : null,
      true,
      job,
    ]);

    stop = () => {
      reader?.stdout.unpipe(writer.stdin);
      reader?.kill();
      writer.stdin.end();
    };
    const lines = require("node:readline").createInterface({
      input: writer.stdout,
    });
    lines.on("line", async (line) => {
      try {
        if (cancelled || paused) return;
        const [event, dst, incoming, existing, stamp] = JSON.parse(line);
        if (event === "included") {
          for (const file of dst) included.add(file);
          return;
        }
        if (event === "progress") {
          notify("copying", { file: dst, done: incoming, total: existing });
          return;
        }
        if (event === "ready") {
          committing = true;
          notify("committing");
          writer.stdin.end(JSON.stringify([token, "commit"]) + "\n");
          return;
        }
        if (
          reader &&
          event === "select" &&
          typeof dst === "string" &&
          /^[01]{1,8192}$/.test(dst)
        ) {
          reader.stdin.write(line + "\n");
          return;
        }
        if (
          reader &&
          ["offsets", "sequence"].includes(event) &&
          Array.isArray(dst)
        ) {
          reader.stdin.write(line + "\n");
          return;
        }
        if (reader && event === "start") {
          reader.stdin.end('["start"]\n');
          return;
        }
        if (event !== "conflict") throw Error("Unexpected transfer response");
        const regular = incoming === "файл" && existing === "файл";
        const key = JSON.stringify([dst, incoming, existing, stamp]);
        const answer =
          choices.get(key) ||
          (await dialog.showMessageBox(win, {
            type: "question",
            message: regular ? "Файл уже существует" : "Совпадение имён",
            detail: [
              toLocal || !p.host ? "Этот Mac" : p.host,
              dst,
              regular
                ? "Заменить файл в папке назначения?"
                : "Источник — " +
                  incoming +
                  ". В папке назначения — " +
                  existing +
                  "." +
                  (existing === "папка"
                    ? " При замене папка будет удалена со всем содержимым."
                    : ""),
            ].join("\n"),
            buttons: ["Пропустить", "Заменить", "Отменить копирование"],
            defaultId: 0,
            cancelId: 0,
            ...(regular
              ? {
                  checkboxLabel: "Применить ко всем оставшимся файлам",
                  checkboxChecked: false,
                }
              : {}),
          }));
        const { response, checkboxChecked } = answer;
        if (response === 2 || cancelled) return control.cancel();
        choices.set(key, answer);
        persist();
        writer.stdin.write(
          JSON.stringify([
            token,
            response === 1 ? "replace" : "skip",
            !!checkboxChecked,
          ]) + "\n",
        );
      } catch {
        writer.stdin.end();
      }
    });
    const wait = (child) =>
      new Promise((resolve, reject) => {
        let err = "";
        child.on("error", reject);
        child.stderr.on("data", (s) => (err += s));
        child.on("close", (code) =>
          code !== 0 ? reject(Error(err || "Передача прервана")) : resolve(),
        );
      });
    reader?.stdin.on("error", () => writer.stdin.end());
    writer.stdin.on("error", () => reader?.kill());
    if (record.directory) {
      writer.stdin.write(JSON.stringify([batch.length, hasPaused()]) + "\n");
      for (const child of batch)
        writer.stdin.write(JSON.stringify([child.path]) + "\n");
    }
    reader?.stdout.pipe(writer.stdin, { end: false });
    // On sender failure let the receiver see EOF and clean up its staging directory.
    return Promise.allSettled([
      reader &&
        wait(reader).catch((e) => {
          writer.stdin.end();
          throw e;
        }),
      wait(writer).catch((e) => {
        reader?.kill();
        throw e;
      }),
    ]).then(([sent, received]) => {
      if (cancelled || paused) return;
      if (sent.status === "rejected" && !reader?.signalCode) throw sent.reason;
      if (received.status === "rejected") throw received.reason;
      if (sent.status === "rejected") throw sent.reason;
      if (!committing) throw Error("Передача не завершена");
    });
  }
  async function discard() {
    const proc = start(toLocal, ["discard", folder, job]);
    proc.stdin.end();
    proc.stdout.resume();
    proc.stderr.resume();
    return new Promise((resolve) => {
      proc.once("error", () => resolve(false));
      proc.once("close", (code) => resolve(code === 0));
    });
  }
  try {
    if (!restored) persist();
    queue.add(job, control);
    let reason = restored ? "Восстановлено после перезапуска" : "";
    while (!cancelled && !closing) {
      paused = false;

      await new Promise((resolve) => {
        wake = resolve;
        if (held)
          notify(
            manual || restoredWait || childrenHeld ? "paused" : "interrupted",
            {
              ...details,
              reason,
              restored: restoredWait,
            },
          );
        else queued();
        queue.release(job);
      });
      wake = null;
      if (cancelled || closing) break;
      if (paused) continue;
      started = true;
      persist();
      notify("planning", { ...details, reason: "", restored: false });
      reason = "";
      try {
        await scan();
        if (cancelled || closing || paused) continue;
        if (hasPaused() && !pending().length) {
          childrenHeld = held = true;
          reason = "Все оставшиеся файлы на паузе";
          continue;
        }
        await attempt();
        if (committing) {
          for (const child of pending())
            child.state = included.has(child.path) ? "done" : "skipped";
          if (hasPaused()) {
            committing = false;
            childrenHeld = held = true;
            reason = "Остались файлы на паузе";
            record.progress = {};
            snapshot = { ...snapshot, file: name, done: 0, total: undefined };
            stop = null;
            persist();
            continue;
          }
          fs.rmSync(queuePath(job), { force: true });
          notify("complete");
          return;
        }
      } catch (e) {
        if (committing) throw e;
        held = true;
        reason = e.message.trim().split("\n").at(-1);
      }
      stop = null;
      persist();
    }
    if (!cancelled) {
      persist();
      return;
    }
    fs.rmSync(queuePath(job), { force: true });
    const removed = !started || (await discard());
    notify("cancelled");
    if (!removed)
      throw Error(
        "Не удалось удалить временные данные. Проверьте " +
          folder +
          "/.t-launcher-" +
          job,
      );
    return { cancelled: true };
  } catch (e) {
    if (!cancelled && committing) {
      fs.rmSync(queuePath(job), { force: true });
      await discard();
    }
    notify("failed");
    throw e;
  } finally {
    if (!closing || cancelled || committing) queue.release(job, true);
    finish();
  }
}
const api = {
  queueState: () => queue.state(),
  configureQueue: (...args) => queue.configure(...args),
  listTransfers: () => [...queue.jobs.values()].map((c) => c.snapshot()),
  cancelTransfer: (job) => queue.jobs.get(job)?.cancel(),
  pauseTransfer: (job) => queue.jobs.get(job)?.pause(),
  resumeTransfer: (job) => queue.jobs.get(job)?.resume(),
  folderFiles: (id) => queue.jobs.get(id)?.scan(),
  editChild: (id, ...args) => queue.jobs.get(id)?.editChild(...args),
  transfer: (id, fromLocal, source, folder, name, toLocal, directory = false) =>
    transfer(
      project(id),
      fromLocal,
      source,
      folder,
      name,
      toLocal,
      null,
      directory,
    ),
  init: () => ({ ...view(), ...metadata() }),
  pick: async () =>
    (await dialog.showOpenDialog(win, { properties: ["openDirectory"] }))
      .filePaths[0],
  update: (data, password, clear) => {
    const projects = data.projects.map(({ secret, hasSecret, ...p }) => {
      const old = state.projects.find((o) => o.id === p.id);
      if (p.host) sshArgs(p);
      const changed =
        old &&
        (old.host !== p.host || old.port !== p.port || old.key !== p.key);
      if (!changed) secret = old?.secret;
      else secret = undefined;
      if (clear === p.id) secret = undefined;
      if (password?.id === p.id && password.value) {
        if (
          !safeStorage.isEncryptionAvailable() ||
          (process.platform === "linux" &&
            safeStorage.getSelectedStorageBackend() === "basic_text")
        )
          throw Error("Защищённое хранилище недоступно");
        secret = safeStorage.encryptString(password.value).toString("base64");
      }
      return { ...p, secret, auto: !!secret && p.auto };
    });
    return save({ projects, cards: data.cards });
  },
  files: async (id, action, folder, src = "", name = "", replace = false) => {
    const p = id ? project(id) : {};
    const result = await run(
      p,
      "python3",
      ["-c", fileCode],
      JSON.stringify([action, folder, src, name, replace]),
    );
    return JSON.parse(result);
  },
  open: (id, pid, cols, rows, location) => {
    const p = location?.local ? {} : { ...project(pid) };
    if (location) p.folder = location.folder;
    const proc = pty.spawn(
      p.host ? "ssh" : process.env.SHELL || "/bin/zsh",
      p.host
        ? [
            "-tt",
            ...sshArgs(p),
            ...(p.folder ? [cd(p) + 'exec "$SHELL" -l'] : []),
          ]
        : ["-l"],
      {
        cwd: p.host ? home : localPath(p),
        cols,
        rows,
        name: "xterm-256color",
        env: { ...process.env, TERM: "xterm-256color" },
      },
    );
    sessions.set(id, { proc, pid });
    proc.onData((s) => {
      if (sessions.has(id)) win.webContents.send("output", id, s);
    });
    proc.onExit(() => {
      if (sessions.delete(id))
        win.webContents.send("output", id, "\r\n[Сеанс завершён]", true);
    });
  },
  input: (id, s) => sessions.get(id)?.proc.write(s),
  resize: (id, c, r) => sessions.get(id)?.proc.resize(c, r),
  close,
  sudo: async (pid, cid) => {
    const p = project(pid),
      card = state.cards.find((c) => c.id === cid && (!c.pid || c.pid === pid));
    if (!card || !p.auto || !p.secret || !/^sudo\s+/.test(card.code))
      throw Error("Проверьте настройки sudo");
    const marker = randomUUID();
    const cmd =
      "sudo -k -S -p " +
      marker +
      " " +
      card.code.trim().replace(/^sudo\s+/, "");
    const { response } = await dialog.showMessageBox(win, {
      type: "warning",
      buttons: ["Отмена", "Выполнить"],
      defaultId: 0,
      cancelId: 0,
      message: "Использовать пароль sudo?",
      detail: [p.host || "Этот Mac", p.folder || "~", card.code].join("\n"),
    });
    if (response !== 1) return "Отменено";
    return run(p, p.host ? cmd : "/bin/sh", ["-c", cmd], null, marker);
  },
};
// Only one process may own the queue and commit files for this profile.
if (!app.requestSingleInstanceLock()) {
  app.quit();
  return;
}
app.on("second-instance", () => {
  if (!win || win.isDestroyed()) return;
  if (win.isMinimized()) win.restore();
  win.focus();
});
app.whenReady().then(() => {
  file = path.join(app.getPath("userData"), "projects.json");
  state = fs.existsSync(file)
    ? JSON.parse(fs.readFileSync(file, "utf8"))
    : {
        projects: [{ id: "mac", name: "Мой Mac", folder: home, host: "" }],
        cards: [
          ["Текущая папка", "Показать полный путь", "pwd", "Folder", "mac"],
          [
            "Содержимое папки",
            "Включая скрытые файлы",
            "ls -lah",
            "Files",
            "mac",
          ],
          [
            "Свободное место",
            "Проверить место на диске",
            "df -h .",
            "HardDrive",
            "",
          ],
          ["Система", "Узнать версию ядра", "uname -a", "Monitor", ""],
        ].map(([name, desc, code, icon, pid]) => ({
          id: randomUUID(),
          name,
          desc,
          code,
          icon,
          pid,
        })),
      };
  win = new BrowserWindow({
    width: 1390,
    height: 900,
    minWidth: 960,
    minHeight: 640,
    backgroundColor: "#11131a",
    webPreferences: {
      preload: path.join(__dirname, "preload.cjs"),
      sandbox: true,
    },
  });
  win.webContents.setWindowOpenHandler(() => ({ action: "deny" }));
  win.webContents.on("will-navigate", (e) => e.preventDefault());
  ipcMain.handle("call", (e, key, ...args) => {
    if (e.senderFrame !== win.webContents.mainFrame || !Object.hasOwn(api, key))
      throw Error("Недоступно");
    return api[key](...args);
  });
  let readyToClose = false;
  win.on("close", async (event) => {
    if (readyToClose || !queue.jobs.size) return;
    event.preventDefault();
    if (closing) return;
    closing = true;
    queue.closing = true;
    await Promise.all([...queue.jobs.values()].map((c) => c.suspend()));
    readyToClose = true;
    if (!win.isDestroyed()) win.close();
  });
  win.on("closed", () => {
    for (const id of sessions.keys()) close(id);
    app.quit();
  });
  restoreJobs();
  queue.restore();
  win.loadFile("dist/index.html");
});
