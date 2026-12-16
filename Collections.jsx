import React, { useRef, useState } from "react";
import { GripVertical } from "lucide-react";
import { collections } from "./ordering.js";

export default function Collections({
  items,
  commands = false,
  move,
  children,
}) {
  const source = useRef(null);
  const highlighted = useRef(null);
  const [canUngroup, showUngroup] = useState(false);
  function clear() {
    if (highlighted.current) delete highlighted.current.dataset.insert;
    highlighted.current = null;
  }
  function finish() {
    clear();
    source.current = null;
    showUngroup(false);
  }
  function grip(row) {
    const label = row.whole
      ? "Переместить группу"
      : commands
        ? "Переместить команду"
        : "Переместить проект";
    return (
      <span
        className="sortGrip"
        draggable
        title={label}
        onClick={(e) => {
          e.stopPropagation();
          e.preventDefault();
        }}
        onDragStart={(e) => {
          source.current = row;
          e.dataTransfer.effectAllowed = "move";
          e.dataTransfer.setData(
            "application/x-t-launcher-sort",
            row.id || row.key,
          );
          e.dataTransfer.setDragImage(
            e.currentTarget.closest("article,button,summary"),
            12,
            12,
          );
          showUngroup(!row.whole && !!row.key);
        }}
        onDragEnd={finish}
      >
        <GripVertical />
      </span>
    );
  }
  function target(row) {
    function handle(e) {
      const from = source.current;
      if (!from || (from.whole && row.id)) return;
      e.stopPropagation();
      clear();
      if (
        from.whole
          ? !row.whole || from.key === row.key
          : from.id === row.id || (row.key && from.pid !== row.pid)
      )
        return;
      e.preventDefault();
      const el = e.currentTarget;
      const header = from.whole && e.target.closest("summary");
      const rect = (header || el).getBoundingClientRect();
      const horizontal = commands && !!row.id;
      const after = horizontal
        ? e.clientX > rect.left + rect.width / 2
        : e.clientY > rect.top + rect.height / 2;
      if (e.type === "drop") {
        finish();
        move(commands ? "cards" : "projects", from, row, after);
        return;
      }
      e.dataTransfer.dropEffect = "move";
      highlighted.current = el;
      el.dataset.insert =
        !from.whole && !row.id
          ? "inside"
          : horizontal
            ? after
              ? "right"
              : "left"
            : after
              ? "bottom"
              : "top";
    }
    return {
      onDragOver: handle,
      onDrop: handle,
      onDragLeave: (e) => {
        if (
          highlighted.current === e.currentTarget &&
          !e.currentTarget.contains(e.relatedTarget)
        )
          clear();
      },
    };
  }
  return (
    <>
      {[...collections(items)].map(([key, rows]) => {
        const first = rows[0];
        const group = { key, pid: first.pid || "", whole: true };
        const content = rows.map((item) => {
          const row = { key, id: item.id, pid: item.pid || "" };
          return children(item, grip(row), target(row));
        });
        const body = commands ? <div className="grid">{content}</div> : content;
        if (!key) return <React.Fragment key={key}>{body}</React.Fragment>;
        return (
          <details
            key={key}
            className="collection"
            open
            style={{ "--accent": first.groupColor || "#bda6ff" }}
            {...target(group)}
          >
            <summary title={first.group}>
              {grip(group)}
              {first.group}
              {commands && !first.pid && " · Общие"} <span>{rows.length}</span>
            </summary>
            {body}
          </details>
        );
      })}
      {canUngroup && (
        <div className="ungroup" {...target({ key: "" })}>
          Без группы
        </div>
      )}
    </>
  );
}
