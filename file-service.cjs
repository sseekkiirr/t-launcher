const fs = require("node:fs");
const path = require("node:path");
const { randomUUID } = require("node:crypto");
const storage = require("./storage.cjs");
const { sshArgs } = require("./ssh.cjs");

module.exports = function fileService({
  profile,
  projects,
  localMachine,
  emit,
  error,
  askConflict,
}) {
  function project(id) {
    const p = projects().find((row) => row.id === id);
    if (!p) throw Error("Проект закрыт");
    return p;
  }
  const TransferQueue = require("./queue.cjs");
  let queue;
  let queueDir,
    closing = false;
  const queuePath = (job) => path.join(queueDir, job + ".json");
  function saveJob(record) {
    const filename = queuePath(record.job);
    fs.writeFileSync(filename + ".tmp", JSON.stringify(record), {
      mode: 0o600,
    });
    fs.renameSync(filename + ".tmp", filename);
  }
  function restoreJobs() {
    queue = new TransferQueue(path.join(profile, "queue.json"), (data) => {
      emit("queue-state", data);
    });
    queueDir = path.join(profile, "transfers");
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
          error("Ошибка передачи", e.message);
        });
      } catch (e) {
        error("Не удалось прочитать очередь", filename + " · " + e.message);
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

    const remote = p.host ? sshArgs(p) : null;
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
      offsets: restored?.offsets || {},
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
      projectId: p.id,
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
      {
        const { children, ...brief } = snapshot;
        emit(
          "transfer-progress",
          phase === "copying" && !extra.children ? brief : snapshot,
        );
      }
    };
    const route = same
      ? p.host || localMachine
      : fromLocal
        ? localMachine + " → " + p.host
        : p.host + " → " + localMachine;

    const details = {
      name,
      route,
      project: p.name,
      source,
      destination: (toLocal ? path : path.posix).join(folder, name),
    };
    let manual = !!restored?.manual,
      started = restored ? restored.started !== false : false;
    let held = !!restored,
      restoredWait = !!restored && !manual;
    function queued() {
      notify("queued", { ...details, reason: "", restored: false });
    }
    function endpointValid() {
      const current = projects().find((row) => row.id === p.id);
      return (
        current &&
        ["host", "port", "key"].every(
          (k) => (p[k] || "") === (current[k] || ""),
        )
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
        scanning = storage
          .withStorage(fromLocal ? null : remote, (io) =>
            storage.tree(io, source),
          )
          .then((tree) => {
            if (cancelled || closing || !queue.jobs.has(job)) return;
            record.children = [...tree.files].map(([path, info]) => ({
              path,
              size: info.size,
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
      const abort = new AbortController();
      stop = () => abort.abort();
      let policy;
      async function ask(dst, incoming, { kind: existing, stamp }) {
        if (policy !== undefined && incoming === "файл" && existing === "файл")
          return policy;
        const regular = incoming === "файл" && existing === "файл";
        const key = JSON.stringify([dst, incoming, existing, stamp]);
        const answer =
          choices.get(key) ||
          (await askConflict({
            type: "question",
            message: regular ? "Файл уже существует" : "Совпадение имён",
            detail: [
              toLocal || !p.host ? "Этот " + localMachine : p.host,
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
        abort.signal.throwIfAborted();
        const { response, checkboxChecked } = answer;
        if (response === 2 || cancelled) return control.cancel();
        choices.set(key, answer);
        persist();
        if (regular && checkboxChecked) policy = response === 1;
        return response === 1;
      }
      try {
        await storage.withStorage(
          fromLocal && toLocal ? null : remote,
          (io) =>
            storage.copy({
              src: fromLocal ? storage.local : io,
              dst: toLocal ? storage.local : io,
              record,
              signal: abort.signal,
              ask,
              include: (rel) => included.add(rel),
              progress: (data) => notify("copying", data),
              commit: () => {
                committing = true;
                notify("committing");
              },
            }),
          abort.signal,
        );
      } catch (e) {
        if (!paused && !cancelled) throw e;
      }
    }
    async function discard() {
      try {
        await storage.withStorage(toLocal ? null : remote, (io) =>
          storage.discard(io, folder, job),
        );
        return true;
      } catch {
        return false;
      }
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
  return {
    start() {
      restoreJobs();
      queue.restore();
    },
    async stop() {
      closing = true;
      if (!queue) return;
      queue.closing = true;
      await Promise.all([...queue.jobs.values()].map((c) => c.suspend()));
    },
    api: {
      queueState: () => queue.state(),
      configureQueue: (...args) => queue.configure(...args),
      listTransfers: () => [...queue.jobs.values()].map((c) => c.snapshot()),
      cancelTransfer: (job) => queue.jobs.get(job)?.cancel(),
      pauseTransfer: (job) => queue.jobs.get(job)?.pause(),
      resumeTransfer: (job) => queue.jobs.get(job)?.resume(),
      folderFiles: (id) => queue.jobs.get(id)?.scan(),
      editChild: (id, ...args) => queue.jobs.get(id)?.editChild(...args),
      transfer: (
        id,
        fromLocal,
        source,
        folder,
        name,
        toLocal,
        directory = false,
      ) =>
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
      files: async (id, action, folder, src = "", name = "") => {
        const p = id ? project(id) : {};
        return storage.withStorage(p.host ? sshArgs(p) : null, (io) =>
          storage.files(io, action, folder, name),
        );
      },
    },
  };
};
