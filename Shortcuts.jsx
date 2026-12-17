import About from "./About.jsx";
import {
  SyntaxThemePicker,
  savedSyntaxTheme,
  previewSyntaxTheme,
} from "./CommandCode.jsx";
import {
  palette,
  defaultAccent,
  previewAccent,
  savedAccent,
  displayAccent,
} from "./accent.js";
import React, { useContext, useLayoutEffect, useRef, useState } from "react";
import { Keyboard, RotateCcw, X } from "lucide-react";

const mac = navigator.platform.startsWith("Mac");
const primary = mac ? "Meta" : "Control";
const storage = "appShortcuts";
const commonLabels = {
  previousProject: "Предыдущий проект",
  nextProject: "Следующий проект",
  projects: "Показать или скрыть проекты",
  commands: "Показать или скрыть группы команд",
  collapse: "Свернуть терминал до вкладок",
  expand: "Развернуть терминал до заголовка",
  showCommands: "Перейти к командам",
  showExplorer: "Перейти в проводник",
  newTab: "Создать вкладку терминала",
  closeTab: "Закрыть активную вкладку терминала",
  previousTab: "Предыдущая вкладка терминала",
  nextTab: "Следующая вкладка терминала",
  settings: "Открыть настройки приложения",
};
const defaults = {
  previousProject: primary + "+Shift+BracketLeft",
  nextProject: primary + "+Shift+BracketRight",
  projects: primary + "+KeyB",
  commands: primary + "+Shift+KeyB",
  collapse: primary + "+KeyJ",
  expand: primary + "+Shift+KeyJ",
  showCommands: primary + "+Digit1",
  showExplorer: primary + "+Digit2",
  newTab: mac ? "Meta+KeyT" : "Control+Shift+KeyT",
  closeTab: mac ? "Meta+KeyW" : "Control+Shift+KeyW",
  previousTab: "Control+Shift+Tab",
  nextTab: "Control+Tab",
  settings: primary + "+Comma",
};
const modifiers = ["Control", "Alt", "Meta", "Shift"];
const names = {
  Control: mac ? "⌃" : "Ctrl",
  Alt: mac ? "⌥" : "Alt",
  Meta: mac ? "⌘" : "Meta",
  Shift: mac ? "⇧" : "Shift",
  Comma: ",",
  Period: ".",
  Slash: "/",
  Backslash: "\\",
  Backquote: "`",
  BracketLeft: "[",
  BracketRight: "]",
  Minus: "-",
  Equal: "=",
  Semicolon: ";",
  Quote: "'",
  ArrowLeft: "←",
  ArrowRight: "→",
  ArrowDown: "↓",
  ArrowUp: "↑",
  Space: "Пробел",
  Enter: "Enter",
  Tab: "Tab",
};
function format(binding) {
  if (!binding) return "Не назначено";
  const parts = binding.split("+");
  const code = parts.pop();
  if (mac)
    parts.sort(
      (a, b) =>
        ["Control", "Alt", "Shift", "Meta"].indexOf(a) -
        ["Control", "Alt", "Shift", "Meta"].indexOf(b),
    );
  return [...parts, code]
    .map((key) => names[key] || key.replace(/^(Key|Digit)/, ""))
    .join(mac ? "" : " + ");
}
function chord(e) {
  return [...modifiers.filter((m) => e.getModifierState(m)), e.code].join("+");
}
function read(labels) {
  try {
    const saved = JSON.parse(localStorage.getItem(storage)) || {};
    const assigned = new Set(Object.values(saved));
    return Object.fromEntries(
      Object.keys(labels).map((key) => {
        const binding = defaults[key] || "";
        return [
          key,
          typeof saved[key] === "string"
            ? saved[key]
            : assigned.has(binding)
              ? ""
              : binding,
        ];
      }),
    );
  } catch {
    return defaults;
  }
}
const Context = React.createContext(null);
export function ShortcutProvider({ children, projects, current, activate }) {
  const labels = { ...commonLabels };
  const projectActions = {};
  const index = projects.findIndex((p) => p.id === current);
  for (const p of projects) {
    const key = "project:" + p.id;
    labels[key] = p.path;
    projectActions[key] = () => activate(p.id);
  }
  function cycle(step) {
    activate(projects[(index + step + projects.length) % projects.length].id);
  }
  projectActions.previousProject = () => cycle(-1);
  projectActions.nextProject = () => cycle(1);
  const [bindings, set] = useState(() => read(labels));
  useLayoutEffect(() => {
    const remaining = Object.entries(bindings).filter(([key]) =>
      Object.hasOwn(labels, key),
    );
    if (remaining.length === Object.keys(bindings).length) return;
    const next = Object.fromEntries(remaining);
    localStorage.setItem(storage, JSON.stringify(next));
    set(next);
  }, [projects, bindings]);
  const [open, show] = useState(false);
  const [about, showAbout] = useState(null);
  useLayoutEffect(
    () =>
      window.bridge.onMenu((section) => {
        if (document.querySelector(".back")) return;
        if (section === "settings") {
          showAbout(null);
          show(true);
        } else showAbout({ check: section === "check" });
      }),
    [],
  );
  return (
    <Context.Provider
      value={{ bindings, projectActions, settings: () => show(true) }}
    >
      {children}
      {open && (
        <ShortcutSettings
          about={() => showAbout({})}
          labels={labels}
          initial={bindings}
          close={() => show(false)}
          save={(next) => {
            localStorage.setItem(storage, JSON.stringify(next));
            set(next);
            show(false);
          }}
        />
      )}
      <About request={about} close={() => showAbout(null)} />
    </Context.Provider>
  );
}
export function useShortcutTitle() {
  const { bindings } = useContext(Context);
  return (key, label) =>
    bindings[key] ? label + " · " + format(bindings[key]) : label;
}

export function useWorkspaceShortcuts(active, actions) {
  const { bindings, settings, projectActions } = useContext(Context);
  useLayoutEffect(() => {
    if (!active) return;
    const handle = (e) => {
      if (
        !e.code ||
        e.isComposing ||
        e.defaultPrevented ||
        document.querySelector("dialog[open], .back")
      )
        return;
      const combo = chord(e);
      const key = Object.keys(bindings).find((k) => bindings[k] === combo);
      const action =
        key === "settings" ? settings : actions[key] || projectActions[key];
      if (!action) return;
      e.preventDefault();
      e.stopPropagation();
      if (!e.repeat) action();
    };
    window.addEventListener("keydown", handle, true);
    return () => window.removeEventListener("keydown", handle, true);
  }, [active, actions, bindings, settings, projectActions]);
  return settings;
}

function ShortcutSettings({ about, labels, initial, close, save }) {
  const dialog = useRef(null);
  const [syntaxTheme, setSyntaxTheme] = useState(savedSyntaxTheme);
  const [color, setColor] = useState(savedAccent);
  function choose(value) {
    stop();
    setColor(value);
    previewAccent(value);
  }
  const [draft, set] = useState(initial);
  const [record, listen] = useState(null);
  const [error, warn] = useState("");
  useLayoutEffect(() => {
    const node = dialog.current;
    node.showModal();
    return () => {
      node.close();
      previewAccent(savedAccent());
      previewSyntaxTheme(savedSyntaxTheme());
    };
  }, []);
  function stop() {
    listen(null);
    warn("");
  }
  function capture(e) {
    if (!record) return;
    if (e.code === "Tab" && !e.ctrlKey) {
      stop();
      return;
    }
    e.preventDefault();
    e.stopPropagation();
    if (e.repeat || /^(Shift|Control|Alt|Meta)(Left|Right)$/.test(e.code))
      return;
    if (e.code === "Escape") {
      stop();
      return;
    }
    const combo = chord(e);
    const fn = /^F([1-9]|1[0-9]|2[0-4])$/.test(e.code);
    if (
      !fn &&
      ((!e.metaKey && !e.ctrlKey && !e.altKey) ||
        !(
          /^(Key[A-Z]|Digit[0-9])$/.test(e.code) || Object.hasOwn(names, e.code)
        ))
    )
      return warn(
        "Используйте букву или цифру с " +
          (mac ? "⌘, ⌥ или ⌃" : "Ctrl или Alt") +
          ", либо функциональную клавишу.",
      );
    if (
      (e.ctrlKey &&
        !e.altKey &&
        !e.metaKey &&
        !e.shiftKey &&
        /^Key[A-Z]$/.test(e.code) &&
        (mac || !["KeyB", "KeyJ"].includes(e.code))) ||
      [
        primary + "+KeyQ",
        "Control+KeyW",
        primary + "+KeyR",
        primary + "+KeyH",
        primary + "+KeyM",
        primary + "+KeyZ",
        primary + "+KeyX",
        primary + "+KeyC",
        primary + "+KeyV",
        primary + "+KeyA",
        primary + "+Shift+KeyZ",
        "Control+Shift+KeyC",
        "Control+Shift+KeyV",
        "Alt+F4",
      ].includes(combo)
    )
      return warn(
        "Это сочетание используется системой, редактором или терминалом. Выберите другое.",
      );
    const conflict = Object.keys(labels).find(
      (k) => k !== record && draft[k] === combo,
    );
    if (conflict)
      return warn("Уже назначено для действия «" + labels[conflict] + "».");
    set({ ...draft, [record]: combo });
    stop();
  }
  return (
    <dialog
      className="shortcutDialog"
      ref={dialog}
      aria-label="Настройки приложения"
      onKeyDownCapture={capture}
      onCancel={(e) => {
        e.preventDefault();
        close();
      }}
    >
      <div className="row">
        <h2>Настройки приложения</h2>
        <span className="grow" />
        <button
          className="aboutLink"
          onClick={() => {
            stop();
            about();
          }}
        >
          О программе
        </button>
        <button title="Закрыть" onClick={close}>
          <X />
        </button>
      </div>
      <div className="shortcutList">
        <h3>Акцентный цвет</h3>
        <div className="row accentPicker">
          {Object.entries(palette).map(([name, value]) => (
            <button
              key={name}
              title={name}
              aria-label={name}
              aria-pressed={color === value}
              className="swatch"
              style={{ background: value }}
              onClick={() => choose(value)}
            />
          ))}
          <label className="row">
            Свой цвет
            <input
              type="color"
              value={color}
              onChange={(e) => choose(e.target.value)}
            />
          </label>
          <button
            title="Вернуть исходный цвет"
            onClick={() => choose(defaultAccent)}
          >
            <RotateCcw />
          </button>
        </div>
        {displayAccent(color) !== color && (
          <p>Для читаемости оттенок осветлён до {displayAccent(color)}.</p>
        )}
        <SyntaxThemePicker
          value={syntaxTheme}
          onChange={(name) => {
            stop();
            setSyntaxTheme(name);
            previewSyntaxTheme(name);
          }}
        />
        <h3 className="row">
          <Keyboard />
          Горячие клавиши
        </h3>
        <p>
          Нажмите на сочетание и введите новое. Esc отменяет ввод. Повторное
          нажатие сочетания терминала возвращает обычный размер.
        </p>
        {Object.entries(labels).map(([key, label], index) => (
          <React.Fragment key={key}>
            {index === Object.keys(commonLabels).length && (
              <h3>Быстрый переход к проекту</h3>
            )}
            <div className="row shortcutRow">
              <span className="grow">{label}</span>
              <button
                data-shortcut={key}
                aria-label={label + " · " + format(draft[key])}
                className={record === key ? "recording" : ""}
                onClick={() => {
                  warn("");
                  listen(record === key ? null : key);
                }}
              >
                {record === key ? "Нажмите клавиши…" : format(draft[key])}
              </button>
              <button
                title="Убрать сочетание"
                disabled={!draft[key]}
                onClick={() => {
                  stop();
                  set({ ...draft, [key]: "" });
                }}
              >
                <X />
              </button>
            </div>
          </React.Fragment>
        ))}
      </div>
      {error && (
        <p role="alert" className="danger">
          {error}
        </p>
      )}
      <div className="row shortcutActions">
        <button
          onClick={() => {
            stop();
            set(defaults);
          }}
        >
          <RotateCcw />
          Сбросить клавиши
        </button>
        <span className="grow" />
        <button onClick={close}>Отмена</button>
        <button
          className="primary"
          disabled={!!record}
          onClick={() => {
            localStorage.setItem("appAccent", color);
            localStorage.setItem("commandSyntaxTheme", syntaxTheme);
            save(draft);
          }}
        >
          Сохранить
        </button>
      </div>
    </dialog>
  );
}
