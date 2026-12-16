import React, { useLayoutEffect, useRef, useState } from "react";

export const commandWidthKey = (id) => "sidebar:commands:" + id;

export default function ResizableSidebar({ projectId, children }) {
  const commands = Boolean(projectId);
  const key = commands ? commandWidthKey(projectId) : "sidebar:projects";
  const minimum = commands ? 160 : 185;
  const reserve = commands ? 310 : 680;
  const panel = useRef(null);
  const drag = useRef(null);
  const [available, setAvailable] = useState(0);
  const [preferred, setPreferred] = useState(() => {
    const value = Number(localStorage.getItem(key));
    return Number.isFinite(value) && value >= minimum ? value : null;
  });
  useLayoutEffect(() => {
    const parent = panel.current.parentElement;
    const measure = () => {
      if (parent.clientWidth) setAvailable(parent.clientWidth);
    };
    measure();
    const observer = new ResizeObserver(measure);
    observer.observe(parent);
    return () => observer.disconnect();
  }, []);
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
  function followPointer(e) {
    const start = drag.current;
    if (start?.id === e.pointerId && e.clientX !== start.x) start.moved = true;
    if (start?.id === e.pointerId && start.moved)
      resize(start.width + e.clientX - start.x);
  }
  function reset() {
    localStorage.removeItem(key);
    setPreferred(null);
  }
  const label = commands
    ? "Ширина панели групп команд"
    : "Ширина панели проектов";
  return (
    <div ref={panel} className="sidebarFrame" style={{ width }}>
      {children}
      <div
        role="separator"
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
    </div>
  );
}
