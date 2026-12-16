import { useShortcutTitle } from "./Shortcuts.jsx";
import React, { useLayoutEffect, useRef, useState } from "react";

import { PanelLeftClose, PanelLeftOpen } from "lucide-react";

const sidebarKey = (id) => (id ? "sidebar:commands:" + id : "sidebar:projects");

export function clearCommandSidebar(id) {
  const key = sidebarKey(id);
  localStorage.removeItem(key);
  localStorage.removeItem(key + ":collapsed");
}

export function useSidebar(projectId) {
  const id = sidebarKey(projectId);
  const key = id + ":collapsed";
  const [collapsed, setCollapsed] = useState(
    () => localStorage.getItem(key) === "true",
  );
  function toggle() {
    localStorage.setItem(key, String(!collapsed));
    setCollapsed(!collapsed);
  }
  return { id, collapsed, toggle, commands: Boolean(projectId) };
}

export function SidebarToggle({ sidebar, label }) {
  const { id, collapsed, toggle } = sidebar;
  const shortcutTitle = useShortcutTitle();
  const title = (collapsed ? "Развернуть " : "Свернуть ") + label;
  return (
    <button
      className="sidebarToggle"
      title={shortcutTitle(sidebar.commands ? "commands" : "projects", title)}
      aria-label={title}
      aria-controls={id}
      aria-expanded={!collapsed}
      onClick={toggle}
    >
      {collapsed ? <PanelLeftOpen /> : <PanelLeftClose />}
    </button>
  );
}

function useContainerWidth(panel, measureParent = false) {
  const [available, setAvailable] = useState(0);
  useLayoutEffect(() => {
    const parent = measureParent ? panel.current.parentElement : panel.current;
    const measure = () => {
      if (parent.clientWidth) setAvailable(parent.clientWidth);
    };
    measure();
    const observer = new ResizeObserver(measure);
    observer.observe(parent);
    return () => observer.disconnect();
  }, []);
  return available;
}

function WidthDivider({
  label,
  minimum,
  maximum,
  width,
  resize,
  reset,
  style,
}) {
  const drag = useRef(null);
  function followPointer(e) {
    const start = drag.current;
    if (start?.id === e.pointerId && e.clientX !== start.x) start.moved = true;
    if (start?.id === e.pointerId && start.moved)
      resize(start.width + e.clientX - start.x);
  }
  return (
    <div
      role="separator"
      style={style}
      aria-label={label}
      aria-orientation="vertical"
      aria-valuemin={minimum}
      aria-valuemax={maximum}
      aria-valuenow={width}
      tabIndex={0}
      className="sidebarDivider"
      title="Потяните для изменения ширины. Двойной щелчок вернёт исходную ширину."
      onPointerDown={(e) => {
        if (e.button !== 0 || !e.isPrimary) return;
        e.currentTarget.setPointerCapture(e.pointerId);
        drag.current = { id: e.pointerId, x: e.clientX, width };
      }}
      onPointerMove={followPointer}
      onPointerUp={followPointer}
      onLostPointerCapture={() => {
        drag.current = null;
      }}
      onDoubleClick={reset}
      onKeyDown={(e) => {
        if (e.key === "ArrowLeft") resize(width - 10);
        else if (e.key === "ArrowRight") resize(width + 10);
        else if (e.key === "Home") resize(minimum);
        else if (e.key === "End") resize(maximum);
        else return;
        e.preventDefault();
      }}
    />
  );
}

export function ExplorerPanels({ split, resizeSplit, dual, children }) {
  const panel = useRef(null);
  const available = useContainerWidth(panel);
  const minimum = Math.min(280, Math.floor(available / 2));
  const maximum = available - minimum;
  const width = Math.min(
    maximum,
    Math.max(minimum, Math.round(available * split)),
  );
  return (
    <div
      ref={panel}
      className="panels"
      style={dual && available ? { "--pane-width": width + "px" } : undefined}
    >
      {children}
      {dual && available > 0 && (
        <WidthDivider
          label="Ширина левой панели проводника"
          minimum={minimum}
          maximum={maximum}
          width={width}
          style={{ left: width - 5, right: "auto" }}
          resize={(value) =>
            resizeSplit(Math.min(maximum, Math.max(minimum, value)) / available)
          }
          reset={() => resizeSplit(0.5)}
        />
      )}
    </div>
  );
}

export default function ResizableSidebar({ sidebar, children }) {
  const { id: key, commands } = sidebar;
  const minimum = commands ? 160 : 185;
  const reserve = commands ? 310 : 680;
  const panel = useRef(null);
  const available = useContainerWidth(panel, true);
  const [preferred, setPreferred] = useState(() => {
    const value = Number(localStorage.getItem(key));
    return Number.isFinite(value) && value >= minimum ? value : null;
  });
  const initial = commands
    ? Math.round(Math.max(182, Math.min(245, available * 0.19)))
    : 212;
  const maximum = available ? Math.max(minimum, available - reserve) : initial;
  const clamp = (value) =>
    Math.min(maximum, Math.max(minimum, Math.round(value)));
  const width = clamp(preferred ?? initial);
  function resize(value) {
    const next = clamp(value);
    setPreferred(next);
    localStorage.setItem(key, String(next));
  }
  function reset() {
    localStorage.removeItem(key);
    setPreferred(null);
  }
  const label = commands
    ? "Ширина панели групп команд"
    : "Ширина панели проектов";
  return (
    <div
      ref={panel}
      id={key}
      hidden={sidebar.collapsed}
      className="sidebarFrame"
      style={{ width }}
    >
      {children}
      <WidthDivider
        label={label}
        minimum={minimum}
        maximum={maximum}
        width={width}
        resize={resize}
        reset={reset}
      />
    </div>
  );
}
