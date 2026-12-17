const fs = require("node:fs");
const fsp = fs.promises;
const path = require("node:path");
const { createHash } = require("node:crypto");
const { pipeline } = require("node:stream/promises");
const { execFile, spawn } = require("node:child_process");
const run = require("node:util").promisify(execFile);
const releases = "https://github.com/sseekkiirr/t-launcher/releases";

function newer(next, current) {
  const a = next.split(".").map(Number),
    b = current.split(".").map(Number);
  for (let i = 0; i < 3; i++) if (a[i] !== b[i]) return a[i] > b[i];
  return false;
}

function parseManifest(text, platform = process.platform, arch = process.arch) {
  const patterns = {
    "darwin-arm64": /^t-launcher-(\d+\.\d+\.\d+)-macos-arm64\.zip$/,
    "linux-x64": /^t-launcher_(\d+\.\d+\.\d+)_amd64\.deb$/,
    "win32-x64": /^t-launcher-(\d+\.\d+\.\d+)-windows-x64\.zip$/,
  };
  const pattern = patterns[platform + "-" + arch];
  if (!pattern)
    throw Error("Для этой платформы нет автоматических обновлений.");
  for (const line of text.split(/\r?\n/)) {
    const parts = /^([a-f0-9]{64})  (\S+)$/.exec(line);
    if (!parts) continue;
    const [, hash, file] = parts;
    const match = pattern.exec(file);
    if (match) return { version: match[1], file, hash };
  }
  throw Error(
    "В последнем релизе нет подходящего пакета с контрольной суммой.",
  );
}

async function request(url, timeout) {
  const signal = AbortSignal.timeout(timeout);
  for (let n = 0; n < 6; n++) {
    const dest = new URL(url);
    if (
      dest.protocol !== "https:" ||
      ![
        "github.com",
        "release-assets.githubusercontent.com",
        "objects.githubusercontent.com",
      ].includes(dest.hostname)
    )
      throw Error("Неизвестный адрес загрузки.");
    const response = await fetch(dest, {
      signal,
      redirect: "manual",
      cache: "no-store",
    });
    if (response.ok) return response;
    await response.body?.cancel();
    if (
      ![301, 302, 303, 307, 308].includes(response.status) ||
      !response.headers.has("location")
    )
      throw Error("GitHub вернул HTTP " + response.status);
    url = new URL(response.headers.get("location"), dest);
  }
  throw Error("Слишком много перенаправлений.");
}

async function check() {
  const response = await request(
    releases + "/latest/download/SHA256SUMS",
    15000,
  );
  return parseManifest(await response.text());
}

async function download(info, dir, progress, fetchAsset = request) {
  const response = await fetchAsset(
    releases + "/download/v" + info.version + "/" + info.file,
    600000,
  );
  const target = path.join(dir, info.file);
  const hash = createHash("sha256");
  let bytes = 0,
    last = 0;
  const total = Number(response.headers.get("content-length"));
  await pipeline(
    response.body,
    async function* (chunks) {
      for await (const chunk of chunks) {
        bytes += chunk.length;
        if (bytes > 512 * 1024 * 1024)
          throw Error("Пакет превышает допустимый размер.");
        hash.update(chunk);
        if (Date.now() - last > 250) {
          progress({ bytes, total });
          last = Date.now();
        }
        yield chunk;
      }
    },
    fs.createWriteStream(target, { flags: "wx", mode: 0o600 }),
  );
  if (hash.digest("hex") !== info.hash)
    throw Error("Контрольная сумма SHA-256 не совпала. Установка отменена.");
  return target;
}
module.exports = { check, download, newer, parseManifest, releases };

// Stage next to the installation so both renames stay on one filesystem.
async function stageArchive(archive, version, installed) {
  const mac = process.platform === "darwin";
  const stage = await fsp.mkdtemp(
    path.join(path.dirname(installed), ".t-launcher-update-"),
  );
  const next = path.join(stage, mac ? "t-launcher.app" : "t-launcher");
  try {
    if (mac) {
      await run("/usr/bin/ditto", ["-x", "-k", archive, stage]);
      await run("/usr/bin/codesign", ["--verify", "--deep", "--strict", next]);
      const { stdout } = await run("/usr/bin/plutil", [
        "-extract",
        "CFBundleIdentifier",
        "raw",
        path.join(next, "Contents/Info.plist"),
      ]);
      if (stdout.trim() !== "local.t-launcher.desktop")
        throw Error("Неверный идентификатор приложения.");
    } else {
      await run(path.join(process.env.SystemRoot, "System32", "tar.exe"), [
        "-xf",
        archive,
        "-C",
        stage,
      ]);
    }
    const manifest = path.join(
      next,
      mac ? "Contents/Resources" : "resources",
      "app",
      "package.json",
    );
    const pkg = JSON.parse(await fsp.readFile(manifest, "utf8"));
    if (pkg.name !== "t-launcher" || pkg.version !== version)
      throw Error("Неверная версия в пакете.");
    await fsp.access(
      path.join(next, mac ? "Contents/MacOS/t-launcher" : "t-launcher.exe"),
      fs.constants.X_OK,
    );
    return { stage, next };
  } catch (e) {
    await fsp.rm(stage, { recursive: true, force: true });
    throw e;
  }
}

async function replaceApp(installed, next, backup) {
  await fsp.rename(installed, backup);
  try {
    await fsp.rename(next, installed);
  } catch (e) {
    await fsp.rename(backup, installed);
    throw e;
  }
}

async function startWindowsInstaller(installed, next, backup) {
  const ps = path.join(
    process.env.SystemRoot,
    "System32",
    "WindowsPowerShell",
    "v1.0",
    "powershell.exe",
  );
  const script = await fsp.readFile(
    path.join(__dirname, "update-windows.ps1"),
    "utf8",
  );
  const helper = spawn(
    ps,
    ["-NoProfile", "-NonInteractive", "-Command", script],
    {
      detached: true,
      windowsHide: true,
      stdio: "ignore",
      cwd: path.dirname(installed),
      env: {
        ...process.env,
        TL_PID: String(process.pid),
        TL_CURRENT: installed,
        TL_NEW: next,
        TL_BACKUP: backup,
      },
    },
  );
  await require("node:events").once(helper, "spawn");
  helper.unref();
}

function updater({ app, dialog, shell }, getWindow) {
  let latest,
    checking,
    installing = false;
  const version = require("./package.json").version;
  const packaged = app.isPackaged;
  return {
    about: () => ({
      version,
      packaged,
      startup: packaged && !process.env.GITHUB_ACTIONS,
      platform: process.platform,
      arch: process.arch,
    }),
    releasePage: () => shell.openExternal(releases + "/latest"),
    async checkUpdates() {
      if (installing) throw Error("Обновление уже загружается.");
      checking ??= check().finally(() => {
        checking = null;
      });
      latest = await checking;
      return {
        version: latest.version,
        available: newer(latest.version, version),
      };
    },
    async installUpdate(requested) {
      if (
        !packaged ||
        installing ||
        checking ||
        !latest ||
        requested !== latest.version ||
        !newer(requested, version)
      )
        throw Error("Сначала проверьте наличие обновлений.");
      installing = true;
      const win = getWindow();
      let temp,
        stage,
        keep = false;
      try {
        temp = await fsp.mkdtemp(
          path.join(app.getPath("temp"), "t-launcher-download-"),
        );
        const file = await download(latest, temp, (progress) => {
          if (win.isDestroyed()) throw Error("Окно закрыто.");
          win.webContents.send("update-progress", progress);
        });
        if (win.isDestroyed()) return;
        if (process.platform === "linux") {
          const folder = await fsp.mkdtemp(
            path.join(app.getPath("downloads"), "t-launcher-"),
          );
          const dest = path.join(folder, latest.file);
          await fsp.copyFile(file, dest, fs.constants.COPYFILE_EXCL);
          const failure = await shell.openPath(dest);
          if (failure) shell.showItemInFolder(dest);
          return {
            message:
              "Пакет проверен. Завершите установку в системном менеджере пакетов и перезапустите приложение. Файл: " +
              dest,
          };
        }
        const mac = process.platform === "darwin";
        const installed = mac
          ? path.resolve(process.execPath, "../../..")
          : path.dirname(process.execPath);
        if (!mac && path.basename(installed).toLowerCase() !== "t-launcher")
          throw Error(
            "Для обновления распакуйте ZIP в отдельную папку t-launcher или установите новую версию вручную.",
          );
        const staged = await stageArchive(file, requested, installed);
        stage = staged.stage;
        const backup = installed + ".backup-" + version + "-" + Date.now();
        const result = await dialog.showMessageBox(win, {
          type: "question",
          message: "Установить t-launcher " + requested + " и перезапустить?",
          detail:
            "Открытые терминальные сеансы завершатся. Предыдущая версия останется рядом с приложением.\n" +
            installed,
          buttons: ["Установить и перезапустить", "Отмена"],
          defaultId: 1,
          cancelId: 1,
        });
        if (result.response !== 0) return { message: "Установка отменена." };
        if (mac) {
          await replaceApp(installed, staged.next, backup);
          app.relaunch({
            execPath: path.join(installed, "Contents/MacOS/t-launcher"),
            args: [],
          });
        } else {
          await startWindowsInstaller(installed, staged.next, backup);
          keep = true;
        }
        win.close();
        return { message: "Перезапуск…" };
      } finally {
        installing = false;
        for (const dir of [temp, !keep && stage])
          if (dir)
            await fsp
              .rm(dir, { recursive: true, force: true, maxRetries: 3 })
              .catch(() => {});
      }
    },
  };
}
Object.assign(module.exports, { updater, stageArchive, replaceApp });
