const {
  app,
  BrowserWindow,
  Menu,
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
const { sshHint } = require("./ssh-errors.cjs");
const { quote, cd, sshArgs, sshSession } = require("./ssh.cjs");
const sessions = new Map();
let win, state, file;
const mac = process.platform === "darwin";
const windows = process.platform === "win32";
const localMachine = mac ? "Mac" : windows ? "Windows" : "Linux";
const shell = windows
  ? path.join(
      process.env.SystemRoot,
      "System32",
      "WindowsPowerShell",
      "v1.0",
      "powershell.exe",
    )
  : process.env.SHELL || (mac ? "/bin/zsh" : "/bin/bash");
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
const localPath = (p) =>
  path.resolve((p.folder || home).replace(/^~(?=\/|$)/, home));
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
let closing = false;
const filesService = require("./file-service.cjs")({
  profile: app.getPath("userData"),
  projects: () => state.projects,
  localMachine,
  emit: (...args) => {
    if (!win.isDestroyed()) win.webContents.send(...args);
  },
  error: (...args) => dialog.showErrorBox(...args),
  askConflict: (options) => dialog.showMessageBox(win, options),
});
const api = {
  ...require("./updates.cjs").updater(require("electron"), () => win),
  ...filesService.api,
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
    return save({
      projects,
      cards: data.cards,
      groups: data.groups ?? state.groups,
    });
  },
  open: (id, pid, cols, rows, location) => {
    if (closing) return;
    const p = location?.local ? {} : { ...project(pid) };
    if (location) p.folder = location.folder;
    const proc = pty.spawn(
      p.host ? "ssh" : shell,
      p.host
        ? [
            "-tt",
            "-o",
            "ConnectTimeout=15",
            "-o",
            "ServerAliveInterval=20",
            ...sshArgs(p),
            sshSession(p, id),
          ]
        : windows
          ? ["-NoLogo"]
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
    let diagnostic = "",
      connected = false;
    proc.onData((s) => {
      if (p.host && !connected) {
        diagnostic = (diagnostic + s).slice(-8192);
        if (diagnostic.includes("]777;" + id)) {
          connected = true;
          diagnostic = "";
        }
      }
      if (sessions.get(id)?.proc === proc)
        win.webContents.send("output", id, s);
    });
    proc.onExit(({ exitCode }) => {
      if (sessions.get(id)?.proc !== proc) return;
      sessions.delete(id);
      let message = "Сеанс завершён";
      if (p.host && !connected) {
        const hint =
          exitCode === 72
            ? "Вход выполнен, но рабочая папка недоступна. Проверьте путь и права доступа в настройках проекта."
            : sshHint(diagnostic) ||
              "Не удалось открыть SSH-сеанс. Проверьте сообщение OpenSSH выше.";
        message = "SSH · код " + exitCode + " · " + hint;
      } else if (p.host && exitCode === 255)
        message =
          "Соединение SSH прервано. Проверьте сеть и VPN, затем подключитесь снова.";
      let reason = "closed";
      if (p.host && exitCode === 255) {
        if (connected) reason = "lost";
        else if (
          /timed out|timeout, server|network is (unreachable|down)|no route to host|connection (reset|refused|closed)|broken pipe|could not resolve hostname/i.test(
            diagnostic,
          )
        )
          reason = "network";
      }
      win.webContents.send("output", id, "\r\n[" + message + "]", true, reason);
    });
  },
  input: (id, s) => sessions.get(id)?.proc.write(s),
  resize: (id, c, r) => sessions.get(id)?.proc.resize(c, r),
  close,
  sudo: async (pid, cid) => {
    const p = project(pid),
      card = state.cards.find((c) => c.id === cid && (!c.pid || c.pid === pid));
    if (
      (windows && !p.host) ||
      !card ||
      !p.auto ||
      !p.secret ||
      /[\r\n]/.test(card.code) ||
      !/^sudo\s+/.test(card.code)
    )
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
      detail: [
        p.host || "Этот " + localMachine,
        p.folder || "~",
        card.code,
      ].join("\n"),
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
        projects: [
          { id: "mac", name: "Мой " + localMachine, folder: home, host: "" },
        ],
        cards: [
          ["Текущая папка", "Показать полный путь", "pwd", "Folder", "mac"],
          [
            "Содержимое папки",
            "Включая скрытые файлы",
            windows ? "Get-ChildItem -Force" : "ls -lah",
            "Files",
            "mac",
          ],
          [
            "Свободное место",
            "Проверить место на диске",
            windows ? "Get-PSDrive -PSProvider FileSystem" : "df -h .",
            "HardDrive",
            windows ? "mac" : "",
          ],
          [
            "Система",
            "Узнать версию ядра",
            windows ? "[Environment]::OSVersion" : "uname -a",
            "Monitor",
            windows ? "mac" : "",
          ],
        ].map(([name, desc, code, icon, pid]) => ({
          id: randomUUID(),
          name,
          desc,
          code,
          icon,
          pid,
        })),
      };
  if (windows) app.setAppUserModelId("t-launcher.desktop");
  const icon = path.join(
    __dirname,
    app.isPackaged
      ? "rocket.png"
      : mac
        ? "packaging/rocket-mac.png"
        : "packaging/rocket.png",
  );
  if (mac) app.dock.setIcon(icon);
  win = new BrowserWindow({
    icon,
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
  // Reserve Cmd+W for the configurable tab shortcut, not the native Close Window menu item.
  if (process.platform === "darwin") {
    const show = (section) => () => win.webContents.send("app-menu", section);
    Menu.setApplicationMenu(
      Menu.buildFromTemplate([
        {
          label: app.name,
          submenu: [
            { label: "О программе t-launcher", click: show("about") },
            { label: "Проверить обновления…", click: show("check") },
            { type: "separator" },
            { label: "Настройки…", click: show("settings") },
            { type: "separator" },
            { role: "services" },
            { type: "separator" },
            { role: "hide" },
            { role: "hideOthers" },
            { role: "unhide" },
            { type: "separator" },
            { role: "quit" },
          ],
        },
        { role: "fileMenu" },
        { role: "editMenu" },
        { role: "viewMenu" },
        { role: "windowMenu" },
      ]),
    );
    win.webContents.on("before-input-event", (_, input) => {
      win.webContents.setIgnoreMenuShortcuts(
        input.type === "keyDown" && input.meta && input.code === "KeyW",
      );
    });
  }
  win.webContents.setWindowOpenHandler(() => ({ action: "deny" }));
  win.webContents.on("will-navigate", (e) => e.preventDefault());
  ipcMain.handle("call", (e, key, ...args) => {
    if (e.senderFrame !== win.webContents.mainFrame || !Object.hasOwn(api, key))
      throw Error("Недоступно");
    return api[key](...args);
  });
  let readyToClose = false;
  win.on("close", async (event) => {
    if (readyToClose) return;
    event.preventDefault();
    if (closing) return;
    closing = true;
    await filesService.stop();
    // Let node-pty deliver native exit callbacks before Electron tears down Node.
    const exits = [...sessions].map(([id, { proc }]) => {
      const exited = new Promise((resolve) => proc.onExit(resolve));
      close(id);
      return exited;
    });
    if (exits.length) {
      await Promise.race([
        Promise.all(exits),
        new Promise((resolve) => setTimeout(resolve, 1500).unref()),
      ]);
    }
    if (!win.isDestroyed()) win.webContents.session.flushStorageData();
    readyToClose = true;
    if (!win.isDestroyed()) win.close();
  });
  win.on("closed", () => {
    for (const id of sessions.keys()) close(id);
    app.quit();
  });
  filesService.start();
  win.loadFile("dist/index.html");
});
