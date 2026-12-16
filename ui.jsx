import "./Transfers.jsx";
import React, { useState as use, useEffect, useRef } from "react";
import { createRoot } from "react-dom/client";
import { Terminal } from "@xterm/xterm";
import { FitAddon } from "@xterm/addon-fit";
import "@xterm/xterm/css/xterm.css";
import {
  Folder,
  Files,
  HardDrive,
  Monitor,
  GitBranch,
  Box,
  Cloud,
  Database,
  Rocket,
  Star,
  Server,
  Globe,
  Terminal as Shell,
  Plus,
  Settings,
  Play,
  Pencil,
  ClipboardPaste,
  X,
  Search,
  RefreshCw,
  ArrowUp,
  File,
  Columns2,
  Maximize2,
  Minimize2,
  ChevronDown,
  ChevronUp,
  Trash2,
  FolderOpen,
  Plug,
  Unplug,
} from "lucide-react";
import "./style.css";
const icons = {
  Folder,
  Files,
  HardDrive,
  Monitor,
  GitBranch,
  Box,
  Cloud,
  Database,
  Rocket,
  Star,
  Server,
  Globe,
  Shell,
};
const { call } = window.bridge,
  uid = () => crypto.randomUUID(),
  terms = new Map();
const error = (e) => alert(e.message.replace(/^.*?Error: /, ""));
window.onunhandledrejection = (e) => error(e.reason);
window.bridge.output((id, s, done) => {
  let t = terms.get(id);
  if (t) {
    t.write(s);
    if (done) {
      t.dead = true;
      t.ended?.();
    }
  }
});
function Console({ id, pid, visible, location, host, status }) {
  const ref = useRef();
  useEffect(() => {
    const t = new Terminal({
      fontFamily: "Menlo, monospace",
      fontSize: 13,
      lineHeight: 1.32,
      cursorBlink: true,
      theme: {
        background: "#101217",
        foreground: "#e4e6ee",
        cursor: "#ab98ff",
      },
    });
    terms.set(id, t);
    const fit = new FitAddon();
    t.loadAddon(fit);
    t.open(ref.current);
    fit.fit();
    if (host) {
      status("connecting");
      t.writeln("SSH · " + host + " · подключение…");
      t.writeln("Рабочая папка · " + (location.folder || "~"));
      t.parser.registerOscHandler(777, (value) => {
        if (value !== id) return false;
        if (!t.dead) {
          t.connected = true;
          status("connected");
        }
        return true;
      });
      t.ended = () => status(t.connected ? "closed" : "failed");
      t.focus();
    }
    call("open", id, pid, t.cols, t.rows, location).catch((e) => {
      t.ended?.();
      t.dead = true;
      t.writeln(e.message);
    });
    t.onData((s) => call("input", id, s));
    const observer = new ResizeObserver(() => {
      if (ref.current?.clientWidth) {
        fit.fit();
        call("resize", id, t.cols, t.rows);
      }
    });
    observer.observe(ref.current);
    return () => {
      observer.disconnect();
      terms.delete(id);
      call("close", id);
      t.dispose();
    };
  }, []);
  useEffect(() => {
    if (visible) terms.get(id)?.focus();
  }, [visible, id]);
  return <div className="screen" hidden={!visible} ref={ref} />;
}
let drag;
function Pane({
  p,
  start,
  deferred,
  onFolder,
  openPath,
  revision,
  refresh,
  local,
  toggle,
}) {
  const [waiting, waitForOpen] = use(deferred);
  const endpoint = local ? "" : p.id;
  const [selected, select] = use(new Set());
  const anchor = useRef(null);
  const [data, set] = use({ items: [] }),
    [addr, address] = use(start),
    [menu, popup] = use(),
    [msg, status] = use(""),
    serial = useRef(0);
  const entries = React.useMemo(
    () =>
      data.items
        .slice()
        .sort((a, b) => b.dir - a.dir || a.name.localeCompare(b.name)),
    [data],
  );
  function choose(e, item, index) {
    if (e.shiftKey && anchor.current !== null) {
      select(
        new Set(
          entries
            .slice(
              Math.min(anchor.current, index),
              Math.max(anchor.current, index) + 1,
            )
            .map((i) => i.path),
        ),
      );
      return;
    }
    anchor.current = index;
    const next = new Set(e.metaKey || e.ctrlKey ? selected : []);
    if (next.has(item.path)) next.delete(item.path);
    else next.add(item.path);
    select(next);
  }
  async function load(folder) {
    waitForOpen(false);
    const seq = ++serial.current;
    status("Загрузка…");
    try {
      const d = await call("files", endpoint, "list", folder);
      if (seq === serial.current) {
        set(d);
        select(new Set());
        anchor.current = null;
        address(d.path);
        onFolder(d.path);
        status("");
      }
    } catch (e) {
      if (seq === serial.current) status(e.message.replace(/^.*?Error: /, ""));
    }
  }
  useEffect(() => {
    if (!waiting) load(data.path || start);
  }, [revision]);
  function context(e, item) {
    e.preventDefault();
    popup({
      left: Math.min(innerWidth - 270, e.clientX),
      top: Math.min(innerHeight - 100, e.clientY),
      item,
    });
  }
  async function drop(e, target) {
    e.preventDefault();
    e.stopPropagation();
    if (!drag || drag.pid !== p.id || !target) return;
    const { items, local: fromLocal } = drag;
    const results = await Promise.allSettled(
      items.map(({ name, path, dir }) =>
        call("transfer", p.id, fromLocal, path, target, name, local, dir),
      ),
    );
    refresh();
    const failed = results.find((result) => result.status === "rejected");
    if (failed) throw failed.reason;
  }
  return (
    <div className="pane">
      <div className="row">
        {p.host && (
          <button title="Переключить расположение" onClick={toggle}>
            {local ? "Mac" : "SSH"}
          </button>
        )}
        <button disabled={!data.parent} onClick={() => load(data.parent)}>
          <ArrowUp />
        </button>
        <input
          value={addr}
          onChange={(e) => address(e.target.value)}
          onKeyDown={(e) => e.key === "Enter" && load(addr)}
          onContextMenu={(e) => context(e, { path: addr, dir: true })}
        />
        <button onClick={() => load(addr)}>
          <RefreshCw />
        </button>
      </div>
      <div
        className="listing"
        onClick={(e) => {
          if (e.target === e.currentTarget) {
            select(new Set());
            anchor.current = null;
          }
        }}
        onDragOver={(e) => e.preventDefault()}
        onDrop={(e) => drop(e, data.path)}
      >
        {waiting && (
          <button className="primary" onClick={() => load(addr)}>
            Открыть файлы по SSH · {p.host}
          </button>
        )}
        {msg && <small>{msg}</small>}
        {entries.map((i, index) => (
          <div
            className={"entry" + (selected.has(i.path) ? " selected" : "")}
            onClick={(e) => choose(e, i, index)}
            key={i.name}
            draggable
            onDragStart={(e) => {
              const items = selected.has(i.path)
                ? entries.filter((entry) => selected.has(entry.path))
                : [i];
              drag = { items, pid: p.id, local };
              e.dataTransfer.setData("text/plain", i.path);
              e.dataTransfer.effectAllowed = "copy";
            }}
            onDragEnd={() => (drag = null)}
            onDrop={i.dir ? (e) => drop(e, i.path) : undefined}
            onDoubleClick={() => i.dir && load(i.path)}
            onContextMenu={(e) => context(e, i)}
          >
            {i.dir ? <Folder /> : <File />}
            {i.name}
          </div>
        ))}
      </div>
      {menu && (
        <div
          className="back clear"
          onClick={() => popup(null)}
          onContextMenu={(e) => {
            e.preventDefault();
            popup(null);
          }}
        >
          <div className="menu" style={menu}>
            {menu.item.dir && (
              <button onClick={() => openPath(menu.item.path, local)}>
                <Shell />
                Открыть путь в терминале
              </button>
            )}
            {menu.item.name && (
              <button
                className="danger"
                onClick={async () => {
                  if (confirm("Удалить навсегда " + menu.item.path + "?")) {
                    await call(
                      "files",
                      endpoint,
                      "delete",
                      data.path,
                      "",
                      menu.item.name,
                    );
                    refresh();
                  }
                }}
              >
                <Trash2 />
                Удалить
              </button>
            )}
          </div>
        </div>
      )}
    </div>
  );
}
const layoutKey = (id) => "workspace:" + id;
function readLayout(p) {
  if (!p.rememberLayout) return {};
  try {
    return JSON.parse(localStorage.getItem(layoutKey(p.id))) || {};
  } catch {
    return {};
  }
}
const colors = {
  Фиолетовый: "#bda6ff",
  Голубой: "#88c7ff",
  Бирюзовый: "#62dbc8",
  Зелёный: "#a5dc83",
  Жёлтый: "#f5cf76",
  Оранжевый: "#ffab77",
  Розовый: "#ff99bd",
  Серый: "#b5bdcc",
};
function grouped(items, render, commands = false) {
  const sections = new Map();
  for (const item of items) {
    const key = item.group ? JSON.stringify([item.pid || "", item.group]) : "";
    if (!sections.has(key)) sections.set(key, []);
    sections.get(key).push(item);
  }
  return [...sections].map(([key, rows]) => {
    const first = rows[0];
    const children = rows.map(render);
    const content = commands ? (
      <div className="grid">{children}</div>
    ) : (
      children
    );
    if (!key) return <React.Fragment key={key}>{content}</React.Fragment>;
    return (
      <details
        key={key}
        className="collection"
        open
        style={{ "--accent": first.groupColor || colors.Фиолетовый }}
      >
        <summary title={first.group}>
          {first.group}
          {commands && !first.pid && " · Общие"} <span>{rows.length}</span>
        </summary>
        {content}
      </details>
    );
  });
}
function GroupField({ items, form, edit }) {
  const names = [...new Set(items.map((x) => x.group).filter(Boolean))];
  const name = form.group?.trim();
  return (
    <>
      <label>
        Группа
        <input
          list="groups"
          placeholder="Выберите или введите название"
          value={form.group || ""}
          onChange={(e) =>
            edit({ ...form, group: e.target.value, groupColor: undefined })
          }
        />
      </label>
      <datalist id="groups">
        {names.map((g) => (
          <option key={g} value={g} />
        ))}
      </datalist>
      {name && (
        <div className="row palette">
          Цвет группы
          {Object.entries(colors).map(([label, color]) => (
            <button
              type="button"
              key={color}
              title={label}
              aria-label={label}
              style={{ background: color }}
              aria-pressed={form.groupColor === color}
              onClick={() => edit({ ...form, groupColor: color })}
            />
          ))}
        </div>
      )}
    </>
  );
}
function Workspace({ p, cards, edit, active }) {
  const [initialLayout] = use(() => readLayout(p));
  const paths = useRef({});
  const [states, updateStates] = use({});
  function setStatus(id, phase) {
    updateStates((prev) => ({ ...prev, [id]: phase }));
  }
  function openPath(folder, local) {
    const key = uid();
    revealTerminal();
    paths.current[key] = { folder, local };
    setTabs([...tabs, key]);
    select(key);
  }
  const [locations, locate] = use(() =>
    [0, 1].map((i) => {
      const saved = initialLayout.panels?.[i];
      const local = !!p.host && (saved?.local ?? i === 1);
      return {
        local,
        folder: saved?.folder || (local ? "~" : p.folder || "~"),
        deferred:
          !!p.host &&
          !local &&
          !!(saved || initialLayout.exploring || initialLayout.mode),
      };
    }),
  );
  function updatePane(i, change) {
    locate((prev) =>
      prev.map((pane, j) => (j === i ? { ...pane, ...change } : pane)),
    );
  }
  const [tabs, setTabs] = use(() => [uid()]),
    [tab, select] = use(tabs[0]),
    [mode, panes] = use(
      initialLayout.mode === 2
        ? 2
        : initialLayout.mode === 1 || initialLayout.exploring
          ? 1
          : 0,
    ),
    [terminalMode, setTerminalMode] = use(
      ["collapsed", "expanded"].includes(initialLayout.terminalMode)
        ? initialLayout.terminalMode
        : "normal",
    ),
    [exploring, explore] = use(initialLayout.exploring === true),
    [revision, bump] = use(0),
    [q, search] = use(""),
    [filter, choose] = use("Все"),
    [height, size] = use(
      Number.isFinite(initialLayout.height)
        ? Math.max(130, initialLayout.height)
        : 260,
    );
  useEffect(() => {
    const key = layoutKey(p.id);
    if (!p.rememberLayout) {
      localStorage.removeItem(key);
      return;
    }
    localStorage.setItem(
      key,
      JSON.stringify({
        terminalMode,
        height,
        exploring,
        mode,
        panels: locations.map(({ local, folder }) => ({ local, folder })),
      }),
    );
  }, [
    p.id,
    p.rememberLayout,
    terminalMode,
    height,
    exploring,
    mode,
    locations,
  ]);
  const expanded = terminalMode === "expanded";
  const collapsed = terminalMode === "collapsed";
  function revealTerminal() {
    if (collapsed) setTerminalMode("normal");
  }
  const remote = !!p.host && !paths.current[tab]?.local;
  const phase = states[tab] || "idle";
  const busy = phase === "connecting" || phase === "connected";
  function connect() {
    if (busy) {
      if (
        phase === "connected" &&
        !confirm("Закрыть SSH-сеанс в этой вкладке?")
      )
        return;
      call("close", tab);
      const term = terms.get(tab);
      if (term) {
        term.dead = true;
        term.writeln("\r\n[Соединение закрыто]");
      }
      setStatus(tab, "closed");
      return;
    }
    const next = uid();
    revealTerminal();
    paths.current[next] = {
      local: false,
      folder: paths.current[tab]?.folder ?? p.folder ?? "~",
    };
    setTabs(tabs.map((id) => (id === tab ? next : id)));
    select(next);
    setStatus(next, "connecting");
  }
  const connectButton = (
    <button
      className={busy ? "on sshAction" : "primary sshAction"}
      onClick={connect}
    >
      {busy ? <Unplug /> : <Plug />}
      {phase === "connected"
        ? "Отключиться"
        : phase === "connecting"
          ? "Отменить"
          : phase === "failed"
            ? "Повторить"
            : "Подключиться"}
    </button>
  );
  function send(code, execute, card) {
    if (remote && phase !== "connected")
      return alert(
        "Сначала подключитесь по SSH и дождитесь входа в рабочую папку.",
      );
    const t = terms.get(tab);
    if (/[\x00-\x1f]/.test(code)) return alert("Недопустимые символы в пути");
    if (!t || t.dead) return alert("Откройте новую вкладку терминала");
    if (paths.current[tab]?.local && card.pid)
      return alert("Для команды SSH-проекта выберите вкладку SSH");
    revealTerminal();
    if (
      !paths.current[tab]?.local &&
      execute &&
      card &&
      p.auto &&
      /^sudo\s+/.test(code)
    ) {
      t.writeln("\r\n[sudo · " + (p.folder || "~") + "]");
      call("sudo", p.id, card.id)
        .then((s) => t.writeln(s.replaceAll("\n", "\r\n") || "Готово"))
        .catch((e) => t.writeln(e.message));
    } else if (execute) call("input", tab, code + "\r");
    else t.paste(code);
    t.focus();
  }
  const [selected, setGroup] = use("");
  const groups = [
    ...new Set(
      cards
        .filter((c) => !c.pid || c.pid === p.id)
        .map((c) => c.group)
        .filter(Boolean),
    ),
  ].sort();
  const group = groups.includes(selected) ? selected : "";
  const shown = cards.filter(
    (c) =>
      (!c.pid || c.pid === p.id) &&
      (filter === "Все" || Boolean(c.pid) === (filter === "Проект")) &&
      (!group || group === c.group) &&
      [c.name, c.desc, c.code, c.group]
        .join(" ")
        .toLowerCase()
        .includes(q.toLowerCase()),
  );
  return (
    <main hidden={!active}>
      <header>
        <div>
          <h2>{p.name}</h2>
          <small>
            {p.host || "Локальный"} · {p.folder || "~"}
          </small>
        </div>
        <span className="grow" />
        {remote && (
          <>
            <span role="status" className={"sshState " + phase}>
              {
                {
                  idle: "Нет подключения",
                  connecting: "Подключение…",
                  connected: "Подключено",
                  closed: "Отключено",
                  failed: "Ошибка SSH",
                }[phase]
              }
            </span>
            {connectButton}
          </>
        )}
        <button
          title="Настройки проекта"
          onClick={() => edit({ project: true, ...p })}
        >
          <Settings />
        </button>
      </header>
      <div className="workspaceBar row" hidden={expanded}>
        <div
          role="tablist"
          aria-label="Раздел проекта"
          className="workspaceTabs"
        >
          {["Команды", "Проводник"].map((label, i) => {
            const selected = exploring === !!i;
            return (
              <button
                key={label}
                role="tab"
                id={p.id + "-tab-" + i}
                aria-controls={p.id + "-panel-" + i}
                aria-selected={selected}
                tabIndex={selected ? 0 : -1}
                onClick={() => {
                  if (i && !mode) panes(1);
                  explore(!!i);
                }}
                onKeyDown={(e) => {
                  if (
                    ["ArrowLeft", "ArrowRight", "Home", "End"].includes(e.key)
                  ) {
                    e.preventDefault();
                    const next =
                      e.key === "Home" ? 0 : e.key === "End" ? 1 : 1 - i;
                    const button = e.currentTarget.parentElement.children[next];
                    button.focus();
                    button.click();
                  }
                }}
              >
                {i ? <FolderOpen /> : <Shell />}
                {label}
              </button>
            );
          })}
        </div>
        <span className="grow" />
        <div className="row commandTools" hidden={exploring}>
          <label className="search">
            <Search />
            <input
              placeholder="Поиск команд"
              value={q}
              onChange={(e) => search(e.target.value)}
            />
          </label>
          <button
            className="primary"
            onClick={() =>
              edit({
                pid: filter === "Общие" ? "" : p.id,
                icon: "Shell",
                group,
              })
            }
          >
            <Plus />
            Команда
          </button>
        </div>
        {exploring && (
          <button
            title="Две панели"
            aria-pressed={mode === 2}
            className={mode === 2 ? "on" : ""}
            onClick={() => panes(mode === 2 ? 1 : 2)}
          >
            <Columns2 />
            Две панели
          </button>
        )}
      </div>
      <section
        role="tabpanel"
        id={p.id + "-panel-0"}
        aria-labelledby={p.id + "-tab-0"}
        hidden={expanded || exploring}
      >
        <div className="filters">
          {["Все", "Проект", "Общие"].map((f) => (
            <button
              key={f}
              className={filter === f ? "on" : ""}
              onClick={() => choose(f)}
            >
              {f}
            </button>
          ))}
          {groups.length > 0 && (
            <select
              aria-label="Группа команд"
              value={group}
              onChange={(e) => setGroup(e.target.value)}
            >
              <option value="">Все группы</option>
              {groups.map((g) => (
                <option key={g}>{g}</option>
              ))}
            </select>
          )}
        </div>
        {grouped(
          shown,
          (c) => {
            const Icon = icons[c.icon];
            return (
              <article key={c.id}>
                <div className="row">
                  <b className={"badge " + c.icon}>
                    <Icon />
                  </b>
                  <strong>{c.name}</strong>
                  <span className="grow" />
                  {!c.pid && <Globe aria-label="Общая" />}
                  <button title="Редактировать" onClick={() => edit(c)}>
                    <Pencil />
                  </button>
                </div>
                {c.desc && <p>{c.desc}</p>}
                <div className="row commandLine">
                  <pre>{c.code}</pre>
                  <button
                    title="Вставить"
                    aria-label="Вставить"
                    onClick={() => send(c.code, false, c)}
                  >
                    <ClipboardPaste />
                  </button>
                  <button
                    title="Выполнить"
                    aria-label="Выполнить"
                    className="run"
                    onClick={() => send(c.code, true, c)}
                  >
                    <Play />
                  </button>
                </div>
              </article>
            );
          },
          true,
        )}
        {!shown.length && <p>Здесь пока нет команд</p>}
      </section>
      <div
        className="explorer"
        role="tabpanel"
        id={p.id + "-panel-1"}
        aria-labelledby={p.id + "-tab-1"}
        hidden={expanded || !exploring}
      >
        <div className="panels">
          {locations.slice(0, mode).map(({ local, folder, deferred }, i) => (
            <Pane
              key={i + "-" + local}
              local={local}
              deferred={deferred}
              onFolder={(path) =>
                updatePane(i, { folder: path, deferred: false })
              }
              toggle={() =>
                updatePane(i, {
                  local: !local,
                  folder: local ? p.folder || "~" : "~",
                  deferred: false,
                })
              }
              p={p}
              start={folder}
              openPath={openPath}
              revision={revision}
              refresh={() => bump((n) => n + 1)}
            />
          ))}
        </div>
      </div>
      <footer
        style={
          expanded
            ? { flex: "1 1 0", minHeight: 0, maxHeight: "none" }
            : collapsed
              ? { maxHeight: "none" }
              : { height }
        }
      >
        <div
          className="handle"
          hidden={expanded || collapsed}
          onPointerDown={(e) => e.target.setPointerCapture(e.pointerId)}
          onPointerMove={(e) => {
            if (e.buttons) size(Math.max(130, innerHeight - e.clientY));
          }}
        />
        <div className="terminalBar">
          <div className="tabs">
            {tabs.map((id, i) => (
              <button
                key={id}
                className={tab === id ? "on" : ""}
                onClick={() => {
                  revealTerminal();
                  select(id);
                }}
              >
                <Shell />
                {paths.current[id]?.local
                  ? "Mac"
                  : p.host
                    ? "SSH"
                    : "Терминал"}{" "}
                {i + 1}
                <X
                  onClick={(e) => {
                    e.stopPropagation();
                    const rest = tabs.filter((x) => x !== id);
                    if (!rest.length) rest.push(uid());
                    setTabs(rest);
                    if (tab === id) select(rest.at(-1));
                  }}
                />
              </button>
            ))}
            <button
              title="Новая вкладка"
              onClick={() => {
                revealTerminal();
                const id = uid();
                setTabs([...tabs, id]);
                select(id);
              }}
            >
              <Plus />
            </button>
          </div>
          <button
            className="terminalCollapse"
            title={
              collapsed ? "Восстановить размер терминала" : "Свернуть терминал"
            }
            aria-label="Свернуть терминал"
            aria-pressed={collapsed}
            onClick={() => setTerminalMode(collapsed ? "normal" : "collapsed")}
          >
            {collapsed ? <ChevronUp /> : <ChevronDown />}
          </button>
          <button
            className="terminalExpand"
            title={
              expanded ? "Восстановить размер терминала" : "Развернуть терминал"
            }
            aria-label="Развернуть терминал"
            aria-pressed={expanded}
            onClick={() => {
              setTerminalMode(expanded ? "normal" : "expanded");
              terms.get(tab)?.focus();
            }}
          >
            {expanded ? <Minimize2 /> : <Maximize2 />}
          </button>
        </div>
        {remote && !paths.current[tab] && (
          <div className="sshIdle" hidden={collapsed}>
            <Server />
            <div>
              <strong>{p.host}</strong>
              <small>После входа откроется {p.folder || "~"}</small>
            </div>
            {connectButton}
          </div>
        )}
        {tabs.map((id) =>
          p.host && !paths.current[id] ? null : (
            <Console
              host={paths.current[id]?.local ? "" : p.host}
              status={(value) => setStatus(id, value)}
              location={paths.current[id]}
              key={id}
              pid={p.id}
              id={id}
              visible={!collapsed && tab === id}
            />
          ),
        )}
      </footer>
    </main>
  );
}
function App({ initial }) {
  const [db, set] = use(initial),
    [id, select] = use(initial.projects[0].id),
    [opened, open] = use([id]),
    [form, edit] = use(null);
  const { projects, cards } = db;
  function activate(key) {
    select(key);
    if (!opened.includes(key)) open([...opened, key]);
  }
  function field(key, placeholder = "", required = false, type = "text") {
    return (
      <input
        type={type}
        required={required}
        placeholder={placeholder}
        value={form[key] || ""}
        onChange={(e) => edit({ ...form, [key]: e.target.value })}
      />
    );
  }
  const groupItems = form?.project
    ? projects
    : cards.filter((c) => (c.pid || "") === (form?.pid || ""));
  const groupColor =
    form?.groupColor ||
    groupItems.find((x) => x.group === form?.group?.trim())?.groupColor ||
    colors.Фиолетовый;
  async function save(remove = false) {
    const { project, password, clear, remote, ...item } = form;
    item.id ||= uid();
    item.group = item.group?.trim() || "";
    item.groupColor = item.group ? groupColor : undefined;
    if (!remove && item.code && /[\x00-\x1f]/.test(item.code))
      return alert("Проверьте управляющие символы");
    if (!remove && !item.name?.trim()) return alert("Введите название");
    const key = project ? "projects" : "cards";
    if (project && !remote)
      Object.assign(item, { host: "", key: "", port: "" });
    const previous = project && projects.find((x) => x.id === item.id);
    const changed =
      previous &&
      ["folder", "host", "key", "port"].some(
        (k) => (previous[k] || "") !== (item[k] || ""),
      );
    if (
      previous &&
      (remove || changed) &&
      !confirm("Вкладки этого проекта закроются. Продолжить?")
    )
      return;
    const next = {
      projects,
      cards,
      [key]: remove
        ? db[key].filter((x) => x.id !== item.id)
        : form.id
          ? db[key].map((x) => (x.id === item.id ? item : x))
          : [...db[key], item],
    };
    if (!remove && item.group) {
      next[key] = next[key].map((x) =>
        x.group === item.group && (x.pid || "") === (item.pid || "")
          ? { ...x, groupColor }
          : x,
      );
    }
    if (remove && project) next.cards = cards.filter((c) => c.pid !== item.id);
    const saved = await call(
      "update",
      next,
      { id: item.id, value: password },
      clear ? item.id : null,
    );
    if (project && (remove || changed)) {
      const layout = readLayout(item);
      delete layout.panels;
      if (remove || !item.rememberLayout)
        localStorage.removeItem(layoutKey(item.id));
      else localStorage.setItem(layoutKey(item.id), JSON.stringify(layout));
    }
    set(saved);
    edit(null);
    if (project) activate(remove ? saved.projects[0].id : item.id);
  }
  const remote = form?.remote ?? !!form?.host;
  const show = (f) => edit({ ...f, remote: !!f.host });
  return (
    <>
      <aside>
        <h2>
          <b className="logo">
            <Shell />
          </b>
          t-launcher
        </h2>
        <div className="row caption">
          ПРОЕКТЫ
          <span className="grow" />
          <button
            title="Создать проект"
            onClick={() => edit({ project: true, folder: "~" })}
          >
            <Plus />
          </button>
        </div>
        {grouped(projects, (p) => (
          <button
            className={p.id === id ? "on" : ""}
            key={p.id}
            onClick={() => activate(p.id)}
          >
            {p.host ? <Server /> : <Monitor />}
            <span>{p.name}</span>
          </button>
        ))}
        <button
          className="new"
          onClick={() => edit({ project: true, folder: "~" })}
        >
          <Plus />
          Новый проект
        </button>
      </aside>
      {projects
        .filter((p) => opened.includes(p.id))
        .map((p) => (
          <Workspace
            key={JSON.stringify([
              p.id,
              p.host || "",
              p.folder || "~",
              p.key || "",
              p.port || "",
            ])}
            p={p}
            cards={cards}
            active={p.id === id}
            edit={show}
          />
        ))}
      {form && (
        <div className="back">
          <form
            onSubmit={(e) => {
              e.preventDefault();
              save();
            }}
            onKeyDown={(e) => e.key === "Escape" && edit(null)}
          >
            <div className="row">
              <h2>
                {form.project
                  ? form.id
                    ? "Настройки проекта"
                    : "Новый проект"
                  : form.id
                    ? "Изменить команду"
                    : "Новая команда"}
              </h2>
              <span className="grow" />
              <button type="button" onClick={() => edit(null)}>
                <X />
              </button>
            </div>
            <label>Название{field("name", "", true)}</label>
            <GroupField
              items={groupItems}
              form={{ ...form, groupColor }}
              edit={edit}
            />
            {form.project ? (
              <>
                <label>
                  Подключение
                  <select
                    value={remote ? "ssh" : "local"}
                    onChange={(e) =>
                      edit({ ...form, remote: e.target.value === "ssh" })
                    }
                  >
                    <option value="local">Локальное</option>
                    <option value="ssh">SSH</option>
                  </select>
                </label>
                {remote && (
                  <>
                    <label>
                      Хост или псевдоним из ~/.ssh/config
                      <input
                        list="hosts"
                        required
                        placeholder="user@server"
                        value={form.host || ""}
                        onChange={(e) =>
                          edit({ ...form, host: e.target.value })
                        }
                      />
                    </label>
                    <datalist id="hosts">
                      {initial.hosts.map((h) => (
                        <option key={h}>{h}</option>
                      ))}
                    </datalist>
                    <label>Порт{field("port", "Из настроек SSH")}</label>
                    <label>
                      Ключ SSH
                      <input
                        list="keys"
                        placeholder="Автоматически"
                        value={form.key || ""}
                        onChange={(e) => edit({ ...form, key: e.target.value })}
                      />
                    </label>
                    <datalist id="keys">
                      {initial.keys.map((h) => (
                        <option key={h}>{h}</option>
                      ))}
                    </datalist>
                  </>
                )}
                <label>
                  Рабочая папка
                  <div className="row">
                    {field("folder", "~")}
                    {!remote && (
                      <button
                        type="button"
                        onClick={async () => {
                          const folder = await call("pick");
                          if (folder) edit({ ...form, folder });
                        }}
                      >
                        <FolderOpen />
                      </button>
                    )}
                  </div>
                </label>
                <label>
                  <input
                    type="checkbox"
                    name="rememberLayout"
                    checked={!!form.rememberLayout}
                    onChange={(e) =>
                      edit({ ...form, rememberLayout: e.target.checked })
                    }
                  />{" "}
                  Запоминать вид проекта после перезапуска
                  <small>
                    Режим и высоту терминала, выбранную вкладку, число панелей,
                    их расположение и папки.
                  </small>
                </label>
                <label>
                  Пароль sudo
                  {field(
                    "password",
                    form.hasSecret
                      ? "Сохранён · введите для замены"
                      : "Необязательно",
                    false,
                    "password",
                  )}
                </label>
                <label>
                  <input
                    type="checkbox"
                    checked={!!form.auto}
                    onChange={(e) => edit({ ...form, auto: e.target.checked })}
                  />{" "}
                  Использовать пароль для карточек sudo
                </label>
                {form.hasSecret && (
                  <label>
                    <input
                      type="checkbox"
                      onChange={(e) =>
                        edit({ ...form, clear: e.target.checked })
                      }
                    />{" "}
                    Удалить пароль
                  </label>
                )}
                <small>
                  При смене SSH-подключения сохранённый пароль удаляется.
                </small>
              </>
            ) : (
              <>
                <label>Описание{field("desc")}</label>
                <label>
                  Команда{field("code", "Например, git status", true)}
                </label>
                <div className="row wrap">
                  {Object.entries(icons).map(([icon, I]) => (
                    <button
                      type="button"
                      title={icon}
                      key={icon}
                      className={form.icon === icon ? "on" : ""}
                      onClick={() => edit({ ...form, icon })}
                    >
                      <I />
                    </button>
                  ))}
                </div>
                <label>
                  <input
                    type="checkbox"
                    checked={!form.pid}
                    onChange={(e) =>
                      edit({
                        ...form,
                        groupColor: undefined,
                        pid: e.target.checked ? "" : id,
                      })
                    }
                  />{" "}
                  Показывать во всех проектах
                </label>
              </>
            )}
            <div className="row">
              {form.id && (!form.project || projects.length > 1) && (
                <button
                  className="danger"
                  type="button"
                  onClick={() =>
                    confirm(
                      form.project
                        ? "Удалить проект с его карточками?"
                        : "Удалить карточку?",
                    ) && save(true)
                  }
                >
                  <Trash2 />
                  Удалить
                </button>
              )}
              <span className="grow" />
              <button className="primary">Сохранить</button>
            </div>
          </form>
        </div>
      )}
    </>
  );
}
call("init").then((initial) =>
  createRoot(document.querySelector("#root")).render(<App initial={initial} />),
);
