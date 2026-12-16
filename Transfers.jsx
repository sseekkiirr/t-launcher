import React, { useEffect, useState } from "react";
import { createRoot } from "react-dom/client";
import {
  X,
  ArrowLeftRight,
  Check,
  CircleAlert,
  ChevronRight,
  ChevronUp,
  ChevronDown,
  GripVertical,
  Pause,
  Play,
  ListOrdered,
} from "lucide-react";

const labels = {
  queued: "В очереди",
  paused: "Пауза",
  pausing: "Приостановка…",
  interrupted: "Передача прервана",
  planning: "Проверка файлов…",
  copying: "Копирование",
  committing: "Сохранение…",
  cancelling: "Отмена…",
  cancelled: "Отменено",
  complete: "Готово",
  failed: "Ошибка",
};
const finished = (phase) => ["complete", "cancelled", "failed"].includes(phase);
const jobs = new Map();
const root = createRoot(document.querySelector("#transfers"));

function bytes(value) {
  const units = ["Б", "КБ", "МБ", "ГБ", "ТБ"];
  let i = 0;
  while (value >= 1024 && i < units.length - 1) {
    value /= 1024;
    i++;
  }
  return (
    value.toLocaleString("ru-RU", { maximumFractionDigits: i ? 1 : 0 }) +
    " " +
    units[i]
  );
}
function duration(seconds) {
  const s = Math.ceil(seconds);
  if (s < 60) return s + " с";
  if (s < 3600) return Math.floor(s / 60) + " мин " + (s % 60) + " с";
  return Math.floor(s / 3600) + " ч " + Math.floor((s % 3600) / 60) + " мин";
}
let queue = { paused: false, order: [], running: [], limit: 2 };
const configure = (...args) => window.bridge.call("configureQueue", ...args);
let dragging;
const childLabels = {
  pending: "В очереди",
  paused: "На паузе",
  done: "Готово",
  skipped: "Пропущен",
  cancelled: "Отменён",
};
function FolderRows({ item }) {
  const [drag, setDrag] = useState(null);
  const { job, children, phase } = item;
  const edit = (action, path, target) =>
    window.bridge.call("editChild", job, action, path, target);
  if (!children)
    return <div className="childRow">Получение списка файлов…</div>;
  if (!children.length) return <div className="childRow">Пустая папка</div>;
  const movable = children.filter((c) =>
    ["pending", "paused"].includes(c.state),
  );
  const ranks = new Map(movable.map((c, i) => [c.path, i]));
  return (
    <div className="folderRows">
      {children.map(({ path, size, state }, i) => {
        const pos = ranks.get(path);
        const disabled =
          pos === undefined ||
          finished(phase) ||
          phase === "committing" ||
          phase === "cancelling";
        const current =
          phase === "copying" &&
          item.file === item.name + "/" + path &&
          state === "pending";
        return (
          <div
            className={"childRow " + (current ? "current " : "") + state}
            key={path}
            onDragOver={(e) => {
              if (!disabled && drag !== null) {
                e.preventDefault();
                e.currentTarget.classList.add("dropTarget");
              }
            }}
            onDragLeave={(e) => e.currentTarget.classList.remove("dropTarget")}
            onDrop={(e) => {
              e.preventDefault();
              e.currentTarget.classList.remove("dropTarget");
              if (!disabled && drag !== null) edit("move", drag, path);
              setDrag(null);
            }}
          >
            <span
              className="grip"
              draggable={!disabled}
              onDragStart={(e) => {
                setDrag(path);
                e.dataTransfer.setData("text/plain", path);
                e.dataTransfer.effectAllowed = "move";
              }}
              onDragEnd={() => setDrag(null)}
            >
              {!disabled && <GripVertical />}
              {i + 1}
            </span>
            {[-1, 1].map((step) => (
              <button
                key={step}
                title={step < 0 ? "Файл выше" : "Файл ниже"}
                disabled={disabled || !movable[pos + step]}
                onClick={() => edit("move", path, movable[pos + step].path)}
              >
                {step < 0 ? <ChevronUp /> : <ChevronDown />}
              </button>
            ))}
            <span className="childPath" title={path}>
              {path}
            </span>
            <span>{bytes(size)}</span>
            <span className="childState">
              {current ? "Передаётся" : childLabels[state]}
            </span>
            <button
              disabled={disabled}
              title={
                state === "paused" ? "Продолжить файл" : "Приостановить файл"
              }
              onClick={() =>
                edit(state === "paused" ? "resume" : "pause", path)
              }
            >
              {state === "paused" ? <Play /> : <Pause />}
            </button>
            <button
              disabled={disabled}
              className="danger"
              title="Отменить передачу файла"
              onClick={() => edit("cancel", path)}
            >
              <X />
            </button>
          </div>
        );
      })}
    </div>
  );
}
function Row({ item, index }) {
  const [expanded, expand] = useState(false);
  async function toggle() {
    expand(!expanded);
    if (!expanded && !item.children) {
      try {
        await window.bridge.call("folderFiles", item.job);
      } catch (e) {
        expand(false);
        alert(e.message);
      }
    }
  }
  const {
    job,
    phase,
    project,
    route,
    name,
    file,
    done = 0,
    total = 0,
    samples,
  } = item;
  const [, tick] = useState(0);
  useEffect(() => {
    if (phase !== "copying") return;
    const timer = setInterval(() => tick((x) => x + 1), 500);
    return () => clearInterval(timer);
  }, [phase]);
  const now = performance.now();
  const first = samples.find((s) => now - s.time <= 4000);
  const speed =
    first && now - first.time >= 250
      ? ((done - first.done) * 1000) / (now - first.time)
      : 0;
  const percent =
    phase === "complete"
      ? 100
      : total
        ? Math.min(100, Math.floor((100 * done) / total))
        : 0;
  const Icon =
    phase === "complete"
      ? Check
      : phase === "failed"
        ? CircleAlert
        : ArrowLeftRight;
  const active = phase === "copying";
  const waiting = ["paused", "interrupted"].includes(phase);
  const closed = finished(phase);
  return (
    <>
      <div
        data-job={job}
        className={"transfer " + phase}
        onDragOver={(e) => {
          if (!closed && dragging && dragging !== job) {
            e.preventDefault();
            e.currentTarget.classList.add("dropTarget");
          }
        }}
        onDragLeave={(e) => {
          if (!e.currentTarget.contains(e.relatedTarget))
            e.currentTarget.classList.remove("dropTarget");
        }}
        onDrop={(e) => {
          e.currentTarget.classList.remove("dropTarget");
          if (!closed && dragging) {
            e.preventDefault();
            configure("move", dragging, job);
          }
        }}
      >
        {closed ? (
          <Icon />
        ) : (
          <div className="order">
            <span
              className="grip"
              title="Перетащить в очереди"
              draggable
              onDragStart={(e) => {
                dragging = job;
                e.dataTransfer.setData("text/plain", job);
                e.dataTransfer.effectAllowed = "move";
              }}
              onDragEnd={() => {
                dragging = null;
                document
                  .querySelectorAll(".dropTarget")
                  .forEach((el) => el.classList.remove("dropTarget"));
              }}
            >
              <GripVertical />
              {index + 1}
            </span>
            <div>
              {[-1, 1].map((step) => (
                <button
                  key={step}
                  title={step < 0 ? "Выше" : "Ниже"}
                  disabled={!queue.order[index + step]}
                  onClick={() =>
                    configure("move", job, queue.order[index + step])
                  }
                >
                  {step < 0 ? <ChevronUp /> : <ChevronDown />}
                </button>
              ))}
            </div>
          </div>
        )}
        {item.directory && (
          <button
            className="folderToggle"
            aria-expanded={expanded}
            title={expanded ? "Свернуть папку" : "Развернуть папку"}
            onClick={toggle}
          >
            {expanded ? <ChevronDown /> : <ChevronRight />}
            {item.children?.length ?? "…"}
          </button>
        )}
        <div className="transferInfo">
          <div className="row">
            <strong title={[item.source, item.destination].join(" → ")}>
              {file || name}
            </strong>
            <span className="grow" />
            <span>
              {project} · {route}
            </span>
            <b>
              {active
                ? percent + "%"
                : labels[phase] + (waiting ? " · " + percent + "%" : "")}
            </b>
          </div>
          <progress
            aria-label="Общий прогресс"
            max="100"
            value={phase === "planning" ? undefined : percent}
          />
          <div className="row stats">
            <span>
              {item.total != null ? bytes(done) + " из " + bytes(total) : name}
            </span>
            {item.reason && waiting && (
              <span title={item.reason}>{item.reason}</span>
            )}
            {active && (
              <>
                <span className="grow" />
                <span>{speed > 0 ? bytes(speed) + "/с" : "Скорость —"}</span>
                <span>
                  {speed > 0
                    ? "Осталось ≈ " +
                      duration(Math.max(0, total - done) / speed)
                    : "Осталось —"}
                </span>
              </>
            )}
          </div>
        </div>
        {(active || phase === "queued" || phase === "planning") && (
          <button
            className="pause"
            onClick={() => window.bridge.call("pauseTransfer", job)}
          >
            Пауза
          </button>
        )}
        {waiting && (
          <button
            className="resume primary"
            onClick={() => window.bridge.call("resumeTransfer", job)}
          >
            {queue.paused ? "В очередь" : "Продолжить"}
          </button>
        )}
        {closed ? (
          <button title="Скрыть" onClick={() => dismiss(job)}>
            <X />
          </button>
        ) : (
          <button
            className="danger"
            disabled={["pausing", "cancelling", "committing"].includes(phase)}
            onClick={() => window.bridge.call("cancelTransfer", job)}
          >
            Отменить
          </button>
        )}
      </div>
      {expanded && <FolderRows item={item} />}
    </>
  );
}
function render() {
  const index = new Map(queue.order.map((id, i) => [id, i]));
  const list = [...jobs.values()].sort(
    (a, b) => (index.get(a.job) ?? Infinity) - (index.get(b.job) ?? Infinity),
  );
  const restored = list.some((item) => item.restored && !finished(item.phase));
  const count = queue.order.length;
  root.render(
    <>
      <div className="queueBar row">
        <ListOrdered />
        <strong>Очередь передач</strong>
        <small>
          {queue.running.length} из {count} активно
        </small>
        <span className="grow" />
        <label className="row">
          Одновременно
          <select
            aria-label="Одновременные передачи"
            value={queue.limit}
            onChange={(e) => configure("limit", Number(e.target.value))}
          >
            {Array.from({ length: 8 }, (_, i) => (
              <option key={i}>{i + 1}</option>
            ))}
          </select>
        </label>
        {restored && !queue.paused && (
          <button className="on" onClick={() => configure("run")}>
            <Play />
            Восстановить очередь
          </button>
        )}
        <button
          className={queue.paused ? "primary queueToggle" : "queueToggle"}
          onClick={() => configure(queue.paused ? "run" : "pause")}
        >
          {queue.paused ? (
            <>
              <Play />
              Запустить очередь
            </>
          ) : (
            <>
              <Pause />
              Пауза очереди
            </>
          )}
        </button>
      </div>
      {list.map((item) => (
        <Row key={item.job} item={item} index={index.get(item.job) ?? 0} />
      ))}
    </>,
  );
}
function setQueue(value) {
  queue = value;
  render();
}
window.bridge.queue(setQueue);
window.bridge.call("queueState").then(setQueue);
function dismiss(id) {
  jobs.delete(id);
  render();
}
function updateJob(update) {
  const prev = jobs.get(update.job);
  const item = { samples: [], ...prev, ...update };
  if (update.phase !== "copying") item.samples = [];
  if (update.phase === "copying") {
    const time = performance.now();
    item.samples = item.samples.filter((s) => time - s.time < 4000);
    item.samples.push({ time, done: item.done });
  }
  jobs.set(item.job, item);
  render();
  if (finished(item.phase))
    setTimeout(() => dismiss(item.job), item.phase === "failed" ? 12000 : 5000);
}
window.bridge.progress(updateJob);
window.bridge.call("listTransfers").then((rows) => {
  for (const row of rows) if (!jobs.has(row.job)) updateJob(row);
});
