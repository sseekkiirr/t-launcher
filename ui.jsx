import { CommandCode, CommandEditor } from "./CommandCode.jsx";
import { terminalTheme, TerminalThemePicker } from "./TerminalTheme.jsx";
import {
  ShortcutProvider,
  useShortcutTitle,
  useWorkspaceShortcuts,
} from "./Shortcuts.jsx";
import ResizableSidebar, {
  clearCommandSidebar,
  useSidebar,
  SidebarToggle,
  ExplorerPanels,
} from "./ResizableSidebar.jsx";
import "./Transfers.jsx";
import Collections, {
  GroupPreferences,
  GroupColors,
  colors,
} from "./Collections.jsx";
import {
  collections,
  reorder,
  groupKey,
  groupList,
  groupPath,
  nameTaken,
} from "./ordering.js";
import React, { useState as use, useEffect, useRef } from "react";
import { createRoot } from "react-dom/client";
import { Terminal } from "@xterm/xterm";
import { FitAddon } from "@xterm/addon-fit";
import "@xterm/xterm/css/xterm.css";
import {
  FolderPlus,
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
  SlidersHorizontal,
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
const windows = navigator.platform.startsWith("Win");
const localMachine = navigator.platform.startsWith("Mac")
  ? "Mac"
  : windows
    ? "Windows"
    : "Linux";
const error = (e) => alert(e.message.replace(/^.*?Error: /, ""));
window.onunhandledrejection = (e) => error(e.reason);
window.bridge.output((id, s, done, reason) => {
  let t = terms.get(id);
  if (t) {
    t.write(s);
    if (done) {
      t.dead = true;
      t.ended?.(reason);
    }
  }
});
function Console({
  autoReconnect,
  theme,
  id,
  pid,
  visible,
  location,
  host,
  status,
}) {
  const ref = useRef();
  const reconnect = useRef(autoReconnect);
  React.useLayoutEffect(() => {
    reconnect.current = autoReconnect;
    if (!autoReconnect) terms.get(id)?.cancelRetry?.();
  }, [autoReconnect, id]);
  useEffect(() => {
    const t = new Terminal({
      fontFamily: "Menlo, monospace",
      fontSize: 13,
      lineHeight: 1.32,
      cursorBlink: true,
      theme: terminalTheme(theme),
    });
    terms.set(id, t);
    const fit = new FitAddon();
    t.loadAddon(fit);
    t.open(ref.current);
    fit.fit();
    let timer,
      connectedAt = 0,
      attempts = 0,
      stopped = false;
    const delays = [3, 6, 12];
    t.cancelRetry = () => {
      if (!timer) return;
      clearTimeout(timer);
      timer = null;
      status("closed");
      t.writeln("\r\n[Переподключение отменено]");
    };
    if (host) {
      status("connecting");
      t.writeln("SSH · " + host + " · подключение…");
      t.writeln("Рабочая папка · " + (location.folder || "~"));
      t.parser.registerOscHandler(777, (value) => {
        if (value !== id) return false;
        if (!t.dead) {
          t.connected = true;
          connectedAt = Date.now();
          status("connected");
        }
        return true;
      });
      t.ended = (reason) => {
        if (stopped) return;
        // Brief reconnects must not restart the backoff loop indefinitely.
        if (reason === "lost" && Date.now() - connectedAt >= 30000)
          attempts = 0;
        const retry =
          reason === "lost" || (attempts > 0 && reason === "network");
        if (!reconnect.current || !retry || attempts >= delays.length) {
          status(t.connected && reason !== "lost" ? "closed" : "failed");
          return;
        }
        const delay = delays[attempts++];
        status("waiting");
        t.writeln(
          "\r\n[Повтор SSH через " +
            delay +
            " с · " +
            attempts +
            "/" +
            delays.length +
            "]",
        );
        timer = setTimeout(() => {
          timer = null;
          if (stopped || !reconnect.current) return;
          t.connected = false;
          t.dead = false;
          status("connecting");
          t.write(
            "\x1b[?1049l\x1b[?2004l\x1b[0m\r\n[SSH · переподключение]\r\n",
          );
          openSession();
        }, delay * 1000);
      };
      t.focus();
    }
    function openSession() {
      call("open", id, pid, t.cols, t.rows, location).catch((e) => {
        if (stopped) return;
        t.ended?.();
        t.dead = true;
        t.writeln(e.message);
      });
    }
    openSession();
    t.onData((s) => {
      if (!t.dead) call("input", id, s);
    });
    const observer = new ResizeObserver(() => {
      if (ref.current?.clientWidth) {
        fit.fit();
        call("resize", id, t.cols, t.rows);
      }
    });
    observer.observe(ref.current);
    return () => {
      stopped = true;
      clearTimeout(timer);
      observer.disconnect();
      terms.delete(id);
      call("close", id);
      t.dispose();
    };
  }, []);
  useEffect(() => {
    const t = terms.get(id);
    const recolor = () => {
      t.options.theme = terminalTheme(theme);
    };
    recolor();
    if (theme && theme !== "default") return;
    window.addEventListener("accentchange", recolor);
    return () => window.removeEventListener("accentchange", recolor);
  }, [theme, id]);
  useEffect(() => {
    if (visible) terms.get(id)?.focus();
  }, [visible, id]);
  return (
    <div
      className="screen"
      style={{ background: terminalTheme(theme).background }}
      hidden={!visible}
      ref={ref}
    />
  );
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
            {local ? localMachine : "SSH"}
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
function GroupField({ items, form, edit }) {
  const name = form.group?.trim();
  return (
    <>
      <label>
        Группа
        <select
          name="groupId"
          value={form.addingGroup ? "new" : groupKey(form)}
          onChange={(e) => {
            const selected = items.find((g) => groupKey(g) === e.target.value);
            edit({
              ...form,
              addingGroup: e.target.value === "new",
              group: selected?.group || "",
              groupId: selected?.groupId,
              groupColor: undefined,
            });
          }}
        >
          <option value="">Без группы</option>
          {items.map((g) => (
            <option key={groupKey(g)} value={groupKey(g)}>
              {groupPath(items, g)}
            </option>
          ))}
          <option value="new">+ Новая группа</option>
        </select>
      </label>
      {form.addingGroup && (
        <label>
          Название новой группы
          <input
            name="newGroupName"
            required
            autoFocus
            value={form.group || ""}
            onChange={(e) => edit({ ...form, group: e.target.value })}
          />
        </label>
      )}
      {name && (form.project || form.addingGroup) && (
        <div className="row palette">
          Цвет группы
          <GroupColors
            value={form.groupColor}
            onChange={(color) => edit({ ...form, groupColor: color })}
          />
        </div>
      )}
    </>
  );
}
const tabNamesKey = (id) => "terminalTabs:" + id;
function restoreTabs(project) {
  let saved = [];
  try {
    const data = JSON.parse(localStorage.getItem(tabNamesKey(project.id)));
    if (Array.isArray(data))
      saved = data.filter((row) => typeof row?.name === "string");
  } catch {}
  const paths = {};
  const rows = saved.map((row, i) => {
    const id = uid();
    if (project.host && row.local === true)
      paths[id] = { local: true, folder: "~" };
    return {
      id,
      name: row.name,
      number:
        Number.isSafeInteger(row.number) && row.number > 0 ? row.number : i + 1,
    };
  });
  return {
    selected: rows[saved.findIndex((row) => row.active === true)]?.id,
    rows: rows.length ? rows : [{ id: uid(), name: "", number: 1 }],
    paths,
  };
}

function RenameTab({ name, fallback, save, close }) {
  const dialog = useRef(null);
  React.useLayoutEffect(() => {
    const node = dialog.current;
    node.showModal();
    node.querySelector("input").select();
    return () => node.close();
  }, []);
  return (
    <dialog
      ref={dialog}
      className="renameTab"
      aria-label="Переименовать вкладку"
      onCancel={close}
    >
      <form
        onSubmit={(e) => {
          e.preventDefault();
          save(e.currentTarget.elements.tabName.value.trim());
        }}
      >
        <h2>Переименовать вкладку</h2>
        <label>
          Название вкладки
          <input
            name="tabName"
            defaultValue={name || fallback}
            placeholder={fallback}
            maxLength={80}
            autoComplete="off"
          />
        </label>
        <small>Оставьте поле пустым, чтобы вернуть стандартное название.</small>
        <div className="row">
          <span className="grow" />
          <button type="button" onClick={close}>
            Отмена
          </button>
          <button className="primary">Сохранить</button>
        </div>
      </form>
    </dialog>
  );
}

function Workspace({
  p,
  cards,
  edit,
  active,
  move,
  definitions,
  newGroup,
  projectSidebar,
}) {
  const commandSidebar = useSidebar(p.id);
  const [expandedCard, expandCard] = use(null);
  const [initialLayout] = use(() => readLayout(p));
  const [restored] = use(() => restoreTabs(p));
  const paths = useRef(restored.paths);
  const [rows, setRows] = use(restored.rows);
  const tabs = rows.map((row) => row.id);
  const names = rows.map((row) => row.name);
  const [editingTab, rename] = use(null);
  const [states, updateStates] = use({});
  function setStatus(id, phase) {
    updateStates((prev) => ({ ...prev, [id]: phase }));
  }
  function openPath(folder, local) {
    const key = uid();
    revealTerminal();
    paths.current[key] = { folder, local };
    appendTab(key);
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
  const [tab, select] = use(restored.selected ?? tabs[0]),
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
    [explorerSplit, resizeSplit] = use(
      initialLayout.explorerSplit > 0 &&
        initialLayout.explorerSplit < 1 &&
        Number.isFinite(initialLayout.explorerSplit)
        ? initialLayout.explorerSplit
        : 0.5,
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
  const [selected, setGroup] = use(initialLayout.commandGroup || "");
  const inScope = (c) =>
    (!c.pid || c.pid === p.id) &&
    (filter === "Все" || Boolean(c.pid) === (filter === "Проект"));
  const available = definitions.filter(inScope);
  const selectedGroup = available.find((g) => groupKey(g) === selected);
  const selection = selectedGroup || selected === "ungrouped" ? selected : "";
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
        commandGroup: selection,
        height,
        exploring,
        explorerSplit,
        mode,
        panels: locations.map(({ local, folder }) => ({ local, folder })),
      }),
    );
  }, [
    p.id,
    p.rememberLayout,
    selection,
    terminalMode,
    height,
    exploring,
    explorerSplit,
    mode,
    locations,
  ]);
  const expanded = terminalMode === "expanded";
  const collapsed = terminalMode === "collapsed";
  const shortcutTitle = useShortcutTitle();
  function toggleCollapse() {
    setTerminalMode(collapsed ? "normal" : "collapsed");
  }
  function toggleExpand() {
    setTerminalMode(expanded ? "normal" : "expanded");
    terms.get(tab)?.focus();
  }
  const tabStrip = useRef(null);
  useEffect(() => {
    if (active)
      tabStrip.current
        ?.querySelector(".on")
        ?.scrollIntoView({ block: "nearest", inline: "nearest" });
  }, [active, tab, rows]);
  function showWorkspace(files) {
    if (files && !mode) panes(1);
    explore(files);
  }
  function newTab() {
    revealTerminal();
    const id = uid();
    appendTab(id);
    select(id);
  }
  function standardName(i) {
    return (
      (paths.current[tabs[i]]?.local
        ? localMachine
        : p.host
          ? "SSH"
          : "Терминал") +
      " " +
      rows[i].number
    );
  }
  React.useLayoutEffect(() => {
    const saved = rows.map(({ id, name, number }) => ({
      active: id === tab,
      name,
      number,
      local: !!paths.current[id]?.local,
    }));
    if (
      saved.length === 1 &&
      !saved[0].name &&
      !saved[0].local &&
      saved[0].number === 1
    )
      localStorage.removeItem(tabNamesKey(p.id));
    else localStorage.setItem(tabNamesKey(p.id), JSON.stringify(saved));
  }, [p.id, rows, tab]);
  function appendTab(id) {
    const used = new Set(rows.map((row) => row.number));
    let number = 1;
    while (used.has(number)) number++;
    setRows([...rows, { id, number, name: "" }]);
  }
  function closeTab(id) {
    const rest = rows.filter((row) => row.id !== id);
    if (!rest.length) rest.push({ id: uid(), name: "", number: 1 });
    if (rest.length === 1) rest[0] = { ...rest[0], number: 1 };
    setRows(rest);
    if (tab === id)
      select(rest[Math.min(tabs.indexOf(id), rest.length - 1)].id);
    delete paths.current[id];
  }

  const draggedTab = useRef(null);
  const [insertAt, markInsert] = use(null);
  function endDrag() {
    draggedTab.current = null;
    markInsert(null);
  }
  function tabDrop(e) {
    const from = tabs.indexOf(draggedTab.current);
    if (from < 0) return;
    e.preventDefault();
    e.dataTransfer.dropEffect = "move";
    const strip = e.currentTarget;
    const buttons = strip.querySelectorAll("button[data-terminal-tab]");
    let slot = 0;
    for (const button of buttons) {
      const rect = button.getBoundingClientRect();
      if (e.clientX < rect.left + rect.width / 2) break;
      slot++;
    }
    const to = slot > from ? slot - 1 : slot;
    if (e.type === "dragover") {
      const bounds = strip.getBoundingClientRect();
      if (e.clientX < bounds.left + 30) strip.scrollLeft -= 18;
      else if (e.clientX > bounds.right - 30) strip.scrollLeft += 18;
      markInsert(from === to ? null : slot);
      return;
    }
    endDrag();
    if (from === to) return;
    const reordered = [...rows];
    const [item] = reordered.splice(from, 1);
    reordered.splice(to, 0, item);
    setRows(reordered);
  }
  const tabIndex = tabs.indexOf(tab);
  function offsetIndex(step) {
    return (tabIndex + step + tabs.length) % tabs.length;
  }
  function tabTitle(index) {
    const tips = [
      names[index],
      "Двойной щелчок или ПКМ — переименовать",
      tabs.length > 1 && "Перетащите для изменения порядка",
    ].filter(Boolean);
    if (index === tabIndex) return tips.join("\n");
    if (index === offsetIndex(-1))
      tips.push(shortcutTitle("previousTab", "Предыдущая вкладка"));
    if (index === offsetIndex(1))
      tips.push(shortcutTitle("nextTab", "Следующая вкладка"));
    return tips.join("\n") || undefined;
  }
  function cycleTab(step) {
    revealTerminal();
    select(tabs[offsetIndex(step)]);
  }
  const openSettings = useWorkspaceShortcuts(active, {
    showCommands: expanded ? null : () => showWorkspace(false),
    showExplorer: expanded ? null : () => showWorkspace(true),
    newTab,
    closeTab: () => closeTab(tab),
    previousTab: () => cycleTab(-1),
    nextTab: () => cycleTab(1),
    projects: projectSidebar.toggle,
    commands:
      available.length && !exploring && !expanded
        ? commandSidebar.toggle
        : null,
    collapse: toggleCollapse,
    expand: toggleExpand,
  });
  function revealTerminal() {
    if (collapsed) setTerminalMode("normal");
  }
  const remote = !!p.host && !paths.current[tab]?.local;
  const phase = states[tab] || "idle";
  const busy =
    phase === "waiting" || phase === "connecting" || phase === "connected";
  function connect() {
    if (phase === "waiting") return terms.get(tab)?.cancelRetry?.();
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
    startSSH(tab, paths.current[tab]?.folder);
  }
  function startSSH(target, folder) {
    const next = uid();
    revealTerminal();
    paths.current[next] = { local: false, folder: folder ?? p.folder ?? "~" };
    if (target) {
      delete paths.current[target];
      setRows(
        rows.map((row) => (row.id === target ? { ...row, id: next } : row)),
      );
    } else appendTab(next);
    select(next);
    setStatus(next, "connecting");
  }

  // Only entering the project or enabling the option starts a connection.
  // Changes to tabs or connection status must never trigger retries.
  useEffect(() => {
    if (!active || !p.host || p.autoConnect !== true) return;
    if (
      tabs.some((id) =>
        ["connected", "connecting", "waiting"].includes(states[id]),
      )
    )
      return;
    const target = remote ? tab : tabs.find((id) => !paths.current[id]?.local);
    startSSH(target);
  }, [active, p.autoConnect, p.host]);
  const connectButton = (
    <button
      className={busy ? "on sshAction" : "primary sshAction"}
      onClick={connect}
    >
      {busy ? <Unplug /> : <Plug />}
      {phase === "connected"
        ? "Отключиться"
        : busy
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
    if (/[\x00-\x08\x0b-\x1f\x7f]/.test(code))
      return alert("Недопустимые символы в команде");
    if (!t || t.dead) return alert("Откройте новую вкладку терминала");
    if (paths.current[tab]?.local && card.pid)
      return alert("Для команды SSH-проекта выберите вкладку SSH");
    revealTerminal();
    if (/[\n\t]/.test(code)) {
      if (!t.modes.bracketedPasteMode) {
        if (code.includes("\t"))
          return alert(
            "Оболочка может принять табуляцию за автодополнение. Замените её пробелами или включите режим bracketed paste.",
          );
        if (!execute)
          return alert(
            "Оболочка не поддерживает безопасную многострочную вставку. Строки могут выполниться сразу.",
          );
        if (
          !confirm(
            "Оболочка будет получать команды построчно. Выполнить все строки?",
          )
        )
          return;
        call("input", tab, code.replaceAll("\n", "\r") + "\r");
      } else {
        t.paste(code);
        if (execute) call("input", tab, "\r");
      }
      t.focus();
      return;
    }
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
  const shown = cards.filter(
    (c) =>
      inScope(c) &&
      [c.name, c.desc, c.code, c.group]
        .join(" ")
        .toLowerCase()
        .includes(q.toLowerCase()),
  );
  return (
    <main hidden={!active}>
      <header>
        <SidebarToggle sidebar={projectSidebar} label="панель проектов" />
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
                  waiting: "Ожидание повтора SSH",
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
          className="appSettings"
          title={shortcutTitle("settings", "Настройки приложения")}
          aria-label="Настройки приложения"
          onClick={openSettings}
        >
          <SlidersHorizontal />
        </button>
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
                title={shortcutTitle(
                  i ? "showExplorer" : "showCommands",
                  label,
                )}
                onClick={() => showWorkspace(!!i)}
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
            title="Создать группу команд"
            onClick={() =>
              newGroup({
                kind: "cards",
                pid: filter === "Общие" ? "" : p.id,
                created: (pid) => {
                  search("");
                  setGroup("");
                  if (filter !== "Все") choose(pid ? "Проект" : "Общие");
                },
              })
            }
          >
            <FolderPlus />
          </button>
          <button
            className="primary"
            onClick={() =>
              edit({
                pid: selectedGroup
                  ? selectedGroup.pid || ""
                  : filter === "Общие"
                    ? ""
                    : p.id,
                icon: "Shell",
                group: selectedGroup?.group,
                groupId: selectedGroup?.groupId,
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
        className="commandSection"
        role="tabpanel"
        id={p.id + "-panel-0"}
        aria-labelledby={p.id + "-tab-0"}
        hidden={expanded || exploring}
      >
        <div className="filters">
          {available.length > 0 && (
            <SidebarToggle
              sidebar={commandSidebar}
              label="панель групп команд"
            />
          )}
          {["Все", "Проект", "Общие"].map((f) => (
            <button
              key={f}
              className={filter === f ? "on" : ""}
              onClick={() => choose(f)}
            >
              {f}
            </button>
          ))}
        </div>
        <Collections
          sidebar={commandSidebar}
          items={shown}
          definitions={available}
          newGroup={newGroup}
          selected={selection}
          select={setGroup}
          commands
          move={move}
          onRename={(before, after) => {
            if (selected === before) setGroup(after);
          }}
        >
          {(c, drop) => {
            const Icon = icons[c.icon];
            const tint =
              c.color ||
              available.find((g) => groupKey(g) === groupKey(c))?.groupColor ||
              c.groupColor;
            const large = expandedCard === c.id;
            return (
              <article
                key={c.id}
                className={large ? "expandedCard" : ""}
                data-group={c.group || ""}
                style={tint ? { "--card-color": tint } : undefined}
                data-tinted={tint ? "true" : undefined}
                {...drop}
              >
                <div className="row">
                  <b
                    className={"badge " + c.icon}
                    style={
                      tint
                        ? { color: tint, background: tint + "22" }
                        : undefined
                    }
                  >
                    <Icon />
                  </b>
                  <strong>{c.name}</strong>
                  <span className="grow" />
                  {!c.pid && <Globe aria-label="Общая" />}
                  <button
                    title={large ? "Свернуть карточку" : "Развернуть карточку"}
                    aria-expanded={large}
                    onClick={(e) => {
                      const card = e.currentTarget.closest("article");
                      expandCard(large ? null : c.id);
                      requestAnimationFrame(() =>
                        card.scrollIntoView({ block: "nearest" }),
                      );
                    }}
                  >
                    {large ? <Minimize2 /> : <Maximize2 />}
                  </button>
                  <button title="Редактировать" onClick={() => edit(c)}>
                    <Pencil />
                  </button>
                </div>
                {(!large || c.desc) && <p>{c.desc}</p>}
                <div className="row commandLine">
                  <pre>
                    <CommandCode text={c.code} />
                  </pre>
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
          }}
        </Collections>
      </section>
      <div
        className="explorer"
        role="tabpanel"
        id={p.id + "-panel-1"}
        aria-labelledby={p.id + "-tab-1"}
        hidden={expanded || !exploring}
      >
        <ExplorerPanels
          split={explorerSplit}
          resizeSplit={resizeSplit}
          dual={mode === 2}
        >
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
        </ExplorerPanels>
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
          <div
            className="tabs"
            ref={tabStrip}
            onDragOver={tabDrop}
            onDrop={tabDrop}
            onDragLeave={(e) => {
              if (!e.currentTarget.contains(e.relatedTarget)) markInsert(null);
            }}
          >
            {tabs.map((id, i) => (
              <button
                key={id}
                className={tab === id ? "on" : ""}
                data-terminal-tab=""
                draggable={tabs.length > 1}
                data-insert={
                  insertAt === i
                    ? "left"
                    : insertAt === tabs.length && i === tabs.length - 1
                      ? "right"
                      : undefined
                }
                onDragStart={(e) => {
                  draggedTab.current = id;
                  e.dataTransfer.effectAllowed = "move";
                  e.dataTransfer.setData("application/x-t-launcher-tab", id);
                }}
                onDragEnd={endDrag}
                title={tabTitle(i)}
                onDoubleClick={() => rename(i)}
                onContextMenu={(e) => {
                  e.preventDefault();
                  rename(i);
                }}
                onClick={() => {
                  revealTerminal();
                  select(id);
                }}
              >
                <Shell />
                <span className="tabLabel">{names[i] || standardName(i)}</span>
                <span
                  className="closeTab"
                  title={
                    id === tab
                      ? shortcutTitle("closeTab", "Закрыть вкладку")
                      : "Закрыть вкладку"
                  }
                  onClick={(e) => {
                    e.stopPropagation();
                    closeTab(id);
                  }}
                >
                  <X />
                </span>
              </button>
            ))}
            <button
              aria-label="Новая вкладка"
              title={shortcutTitle("newTab", "Новая вкладка")}
              onClick={newTab}
            >
              <Plus />
            </button>
          </div>
          <button
            className="terminalCollapse"
            title={shortcutTitle(
              "collapse",
              collapsed ? "Восстановить размер терминала" : "Свернуть терминал",
            )}
            aria-label="Свернуть терминал"
            aria-pressed={collapsed}
            onClick={toggleCollapse}
          >
            {collapsed ? <ChevronUp /> : <ChevronDown />}
          </button>
          <button
            className="terminalExpand"
            title={shortcutTitle(
              "expand",
              expanded
                ? "Восстановить размер терминала"
                : "Развернуть терминал",
            )}
            aria-label="Развернуть терминал"
            aria-pressed={expanded}
            onClick={toggleExpand}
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
              autoReconnect={p.autoReconnect === true}
              theme={p.terminalTheme}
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
      {editingTab !== null && (
        <RenameTab
          name={names[editingTab]}
          fallback={standardName(editingTab)}
          close={() => rename(null)}
          save={(value) => {
            setRows(
              rows.map((row, i) =>
                i === editingTab ? { ...row, name: value } : row,
              ),
            );
            rename(null);
          }}
        />
      )}
    </main>
  );
}
function NewGroup({ draft, projectId, groups, close, save }) {
  const [pid, setPid] = use(draft.pid);
  const [color, setColor] = use(colors.Фиолетовый);
  const [error, setError] = use("");
  const [busy, setBusy] = use(false);
  const commands = draft.kind === "cards";
  return (
    <div className="back">
      <form
        className="newGroup"
        onKeyDown={(e) => {
          if (e.key === "Escape" && !busy) close();
        }}
        onSubmit={async (e) => {
          e.preventDefault();
          const group = e.currentTarget.elements.groupName.value.trim();
          if (!group) return setError("Введите название группы.");
          const item = {
            group,
            groupId: uid(),
            pid,
            groupColor: color,
            parent: draft.parent,
          };
          if (nameTaken(groups, item))
            return setError("Группа с таким названием уже есть.");
          setBusy(true);
          try {
            await save(item);
            draft.created?.(pid);
            close();
          } catch (e) {
            setError(e.message);
            setBusy(false);
          }
        }}
      >
        <h2>
          {draft.parent
            ? "Новая подгруппа"
            : commands
              ? "Новая группа команд"
              : "Новая группа проектов"}
        </h2>
        {draft.parent && <small>В группе «{draft.parentName}»</small>}
        <label>
          Название
          <input
            name="groupName"
            autoFocus
            required
            onChange={() => setError("")}
          />
        </label>
        <div className="row palette">
          Цвет группы
          <GroupColors value={color} onChange={setColor} />
        </div>
        {commands && !draft.parent && (
          <label>
            <input
              type="checkbox"
              checked={!pid}
              onChange={(e) => {
                setPid(e.target.checked ? "" : projectId);
                setError("");
              }}
            />{" "}
            Показывать во всех проектах
          </label>
        )}
        {error && (
          <p role="alert" className="danger">
            {error}
          </p>
        )}
        <div className="row">
          <span className="grow" />
          <button type="button" disabled={busy} onClick={close}>
            Отмена
          </button>
          <button className="primary" disabled={busy}>
            Создать группу
          </button>
        </div>
      </form>
    </div>
  );
}
function ProjectButton({ p, drop, selected, activate }) {
  const title = useShortcutTitle();
  return (
    <button
      {...drop}
      className={selected ? "on" : ""}
      title={title("project:" + p.id, p.name)}
      onClick={() => activate(p.id)}
    >
      {p.host ? <Server /> : <Monitor />}
      <span>{p.name}</span>
    </button>
  );
}

function App({ initial }) {
  const projectSidebar = useSidebar();
  const [db, set] = use(initial),
    [id, select] = use(() => {
      const last = localStorage.getItem("activeProjectId");
      return (
        initial.projects.find((project) => project.id === last)?.id ??
        initial.projects[0].id
      );
    }),
    [opened, open] = use([id]),
    [form, edit] = use(null);
  const [draft, newGroup] = use(null);
  React.useLayoutEffect(() => {
    localStorage.setItem("activeProjectId", id);
  }, [id]);
  const { projects, cards } = db;
  const catalog = React.useMemo(
    () => ({
      projects: groupList(projects, db.groups?.projects),
      cards: groupList(cards, db.groups?.cards),
    }),
    [db],
  );
  const orderedProjects = React.useMemo(() => {
    const buckets = collections(projects, catalog.projects);
    const result = [];
    function visit(parent, prefix) {
      for (const p of buckets.get(parent) || [])
        result.push({ id: p.id, path: prefix + p.name });
      for (const group of catalog.projects)
        if ((group.parent || "") === parent)
          visit(groupKey(group), prefix + group.group + " › ");
    }
    visit("", "");
    return result;
  }, [projects, catalog]);
  async function persist(kind, items, groups) {
    set(
      await call("update", {
        projects,
        cards,
        [kind]: items,
        groups: { ...catalog, [kind]: groups },
      }),
    );
  }
  async function move(key, source, target, after) {
    const ordered = reorder(db[key], catalog[key], source, target, after);
    if (ordered) await persist(key, ordered.items, ordered.groups);
  }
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
    ? catalog.projects
    : catalog.cards.filter((c) => (c.pid || "") === (form?.pid || ""));
  const groupColor =
    form?.groupColor ||
    groupItems.find(
      (x) => form && !form.addingGroup && groupKey(x) === groupKey(form),
    )?.groupColor ||
    colors.Фиолетовый;
  async function save(remove = false) {
    const { project, password, clear, remote, addingGroup, ...item } = form;
    item.id ||= uid();
    if (addingGroup && !remove) {
      item.group = item.group?.trim();
      if (!item.group) return alert("Введите название группы.");
      if (nameTaken(groupItems, item))
        return alert(
          "На верхнем уровне уже есть группа с таким названием. Выберите её из списка.",
        );
      item.groupId = uid();
    } else if (item.group) item.groupId = groupKey(item);
    else item.groupId = undefined;
    item.group ||= "";
    item.groupColor = item.group ? groupColor : undefined;
    if (!remove && item.code && /[\x00-\x08\x0b-\x1f\x7f]/.test(item.code))
      return alert("Проверьте управляющие символы");
    if (!remove && !item.name?.trim()) return alert("Введите название");
    const key = project ? "projects" : "cards";
    if (project && !remote)
      Object.assign(item, {
        host: "",
        key: "",
        port: "",
        autoConnect: false,
        autoReconnect: false,
      });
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
      groups: { ...catalog },
      projects,
      cards,
      [key]: remove
        ? db[key].filter((x) => x.id !== item.id)
        : form.id
          ? db[key].map((x) => (x.id === item.id ? item : x))
          : [...db[key], item],
    };
    if (!remove && item.group) {
      next.groups[key] = groupList([item], catalog[key]).map((g) =>
        groupKey(g) === groupKey(item) ? { ...g, groupColor } : g,
      );
      next[key] = next[key].map((x) =>
        groupKey(x) === groupKey(item) ? { ...x, groupColor } : x,
      );
    }
    if (remove && project) {
      next.cards = cards.filter((c) => c.pid !== item.id);
      next.groups.cards = catalog.cards.filter((g) => g.pid !== item.id);
    }
    const saved = await call(
      "update",
      next,
      { id: item.id, value: password },
      clear ? item.id : null,
    );
    if (project && remove) {
      clearCommandSidebar(item.id);
      localStorage.removeItem(tabNamesKey(item.id));
    }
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
    <ShortcutProvider
      projects={orderedProjects}
      current={id}
      activate={activate}
    >
      <GroupPreferences
        projects={catalog.projects}
        cards={catalog.cards}
        create={(kind, { group, groupId, pid }) =>
          edit(
            kind === "projects"
              ? { project: true, folder: "~", group, groupId }
              : { pid: pid || "", icon: "Shell", group, groupId },
          )
        }
        saveGroups={(kind, groups, first, updated) =>
          persist(
            kind,
            db[kind].map((item) =>
              groupKey(item) === groupKey(first)
                ? {
                    ...item,
                    group: updated.group,
                    groupId: updated.group ? groupKey(first) : undefined,
                    groupColor: updated.groupColor,
                  }
                : item,
            ),
            groups,
          )
        }
      >
        <ResizableSidebar sidebar={projectSidebar}>
          <aside>
            <h2>
              <svg
                className="logo"
                viewBox="160 160 704 704"
                fill="none"
                strokeLinecap="round"
                strokeLinejoin="round"
                aria-hidden="true"
              >
                <path
                  stroke="currentColor"
                  strokeWidth="52"
                  d="M369 546 C433 336 602 214 798 226 C810 422 688 591 478 655 Z M369 546 H220 C264 450 340 397 431 410 M478 655 V804 C574 760 627 684 614 593"
                />
                <g stroke="var(--app-accent)">
                  <circle cx="612" cy="412" r="61" strokeWidth="46" />
                  <path
                    strokeWidth="56"
                    d="M221 650 L303 724 L221 798 M338 798 H382"
                  />
                </g>
              </svg>
              t-launcher
            </h2>
            <div className="row caption">
              ПРОЕКТЫ
              <span className="grow" />
              <button
                title="Создать группу проектов"
                onClick={() => newGroup({ kind: "projects" })}
              >
                <FolderPlus />
              </button>
              <button
                title="Создать проект"
                onClick={() => edit({ project: true, folder: "~" })}
              >
                <Plus />
              </button>
            </div>
            <Collections
              items={projects}
              definitions={catalog.projects}
              newGroup={newGroup}
              move={move}
            >
              {(p, drop) => (
                <ProjectButton
                  key={p.id}
                  p={p}
                  drop={drop}
                  selected={p.id === id}
                  activate={activate}
                />
              )}
            </Collections>
          </aside>
        </ResizableSidebar>
        {projects
          .filter((p) => opened.includes(p.id))
          .map((p) => (
            <Workspace
              projectSidebar={projectSidebar}
              key={JSON.stringify([
                p.id,
                p.host || "",
                p.folder || "~",
                p.key || "",
                p.port || "",
              ])}
              p={p}
              cards={cards}
              definitions={catalog.cards}
              newGroup={newGroup}
              move={move}
              active={p.id === id}
              edit={show}
            />
          ))}
        {draft && (
          <NewGroup
            draft={draft}
            groups={catalog[draft.kind]}
            projectId={id}
            close={() => newGroup(null)}
            save={(item) =>
              persist(draft.kind, db[draft.kind], [
                ...catalog[draft.kind],
                item,
              ])
            }
          />
        )}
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
                <button
                  type="button"
                  title="Закрыть"
                  onClick={() => edit(null)}
                >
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
                          onChange={(e) =>
                            edit({ ...form, key: e.target.value })
                          }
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
                  {remote && (
                    <label>
                      <input
                        type="checkbox"
                        name="autoConnect"
                        checked={form.autoConnect === true}
                        onChange={(e) =>
                          edit({ ...form, autoConnect: e.target.checked })
                        }
                      />{" "}
                      Подключаться по SSH при открытии проекта
                      <small>
                        В том числе при запуске приложения. При включении
                        подключение начнётся после сохранения.
                      </small>
                    </label>
                  )}
                  {remote && (
                    <label>
                      <input
                        type="checkbox"
                        name="autoReconnect"
                        checked={form.autoReconnect === true}
                        onChange={(e) =>
                          edit({ ...form, autoReconnect: e.target.checked })
                        }
                      />{" "}
                      Переподключаться при обрыве SSH
                      <small>
                        До трёх попыток с паузами 3, 6 и 12 секунд. Команды
                        повторно не запускаются.
                      </small>
                    </label>
                  )}
                  <TerminalThemePicker
                    value={form.terminalTheme}
                    onChange={(terminalTheme) =>
                      edit({ ...form, terminalTheme })
                    }
                  />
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
                      Режим и высоту терминала, выбранную вкладку и группу
                      команд, ширину и число панелей проводника, их расположение
                      и папки.
                    </small>
                  </label>
                  {(!windows || remote) && (
                    <>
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
                          onChange={(e) =>
                            edit({ ...form, auto: e.target.checked })
                          }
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
                  )}
                </>
              ) : (
                <>
                  <label>Описание{field("desc")}</label>
                  <div className="row palette commandPalette">
                    Цвет команды
                    <GroupColors
                      value={form.color}
                      onChange={(color) => edit({ ...form, color })}
                    />
                    <button
                      type="button"
                      onClick={() => edit({ ...form, color: undefined })}
                    >
                      Авто
                    </button>
                  </div>
                  <label>
                    Команда
                    <CommandEditor
                      value={form.code || ""}
                      onChange={(e) => edit({ ...form, code: e.target.value })}
                    />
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
                          group: "",
                          groupId: undefined,
                          addingGroup: false,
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
      </GroupPreferences>
    </ShortcutProvider>
  );
}
call("init").then((initial) =>
  createRoot(document.querySelector("#root")).render(<App initial={initial} />),
);
