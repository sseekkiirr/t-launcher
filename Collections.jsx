import React, { useRef, useState } from "react";
import { GripVertical, Pencil, Palette, Trash2, Plus } from "lucide-react";
import { collections, groupKey } from "./ordering.js";

export const colors = {
  Фиолетовый: "#bda6ff",
  Голубой: "#88c7ff",
  Бирюзовый: "#62dbc8",
  Зелёный: "#a5dc83",
  Жёлтый: "#f5cf76",
  Оранжевый: "#ffab77",
  Розовый: "#ff99bd",
  Серый: "#b5bdcc",
};
export function GroupColors({ value, onChange }) {
  return (
    <>
      {Object.entries(colors).map(([label, color]) => (
        <button
          type="button"
          key={color}
          title={label}
          aria-label={label}
          style={{ background: color }}
          aria-pressed={value === color}
          onClick={() => onChange(color)}
        />
      ))}
    </>
  );
}

function GroupMenu({ menu, items, close, apply, create }) {
  const ref = useRef(null);
  const [action, choose] = useState("menu");
  const [error, setError] = useState("");
  const [busy, setBusy] = useState(false);
  const { first, kind, x, y } = menu;
  const key = groupKey(first);
  React.useLayoutEffect(() => {
    const dialog = ref.current;
    dialog.showModal();
    return () => dialog.close();
  }, []);
  React.useLayoutEffect(() => {
    if (action === "rename") ref.current.querySelector("input").select();
  }, [action]);
  async function save(name, color) {
    if (busy) return;
    const updated = { ...first, group: name, groupColor: color };
    if (
      name &&
      name !== first.group &&
      items.some((item) => groupKey(item) === groupKey(updated))
    ) {
      setError("Группа с таким названием уже есть. Выберите другое название.");
      return;
    }
    setBusy(true);
    try {
      await apply(
        items
          .map((item) => (groupKey(item) === key ? updated : item))
          .filter((item) => item.group),
        updated,
      );
    } catch (e) {
      setError(e.message);
      setBusy(false);
    }
  }
  const context = action === "menu";
  return (
    <dialog
      ref={ref}
      className={context ? "groupDialog menu" : "groupDialog"}
      aria-label={"Группа «" + first.group + "»"}
      style={
        context
          ? {
              left: Math.max(6, Math.min(x, innerWidth - 246)),
              top: Math.max(6, Math.min(y, innerHeight - 190)),
            }
          : undefined
      }
      onCancel={(e) => {
        e.preventDefault();
        if (!busy) close();
      }}
      onClick={(e) => {
        if (e.target === ref.current && !busy) close();
      }}
      onContextMenu={(e) => e.preventDefault()}
    >
      {context ? (
        <div>
          <button
            onClick={() => {
              close();
              create(kind, first);
            }}
          >
            <Plus />
            {kind === "projects" ? "Создать проект" : "Создать команду"}
          </button>
          <button onClick={() => choose("rename")}>
            <Pencil />
            Переименовать группу
          </button>
          <button onClick={() => choose("color")}>
            <Palette />
            Изменить цвет
          </button>
          <button className="danger" onClick={() => choose("delete")}>
            <Trash2 />
            Удалить группу
          </button>
        </div>
      ) : (
        <form
          onSubmit={(e) => {
            e.preventDefault();
            if (action === "delete") return save("", undefined);
            if (action !== "rename") return;
            const name = e.currentTarget.elements.groupName.value.trim();
            if (!name) return setError("Введите название группы.");
            save(name, first.groupColor);
          }}
        >
          <h2>
            {action === "rename"
              ? "Переименовать группу"
              : action === "color"
                ? "Цвет группы"
                : "Удалить группу?"}
          </h2>
          {action === "rename" ? (
            <label>
              Название
              <input
                name="groupName"
                defaultValue={first.group}
                required
                onChange={() => setError("")}
              />
            </label>
          ) : (
            <>
              <p>«{first.group}»</p>
              {action === "color" ? (
                <div className="row palette">
                  <GroupColors
                    value={first.groupColor || colors.Фиолетовый}
                    onChange={(color) => save(first.group, color)}
                  />
                </div>
              ) : (
                <p>
                  {kind === "projects"
                    ? "Все проекты останутся в списке без группы. Их команды и открытые вкладки сохранятся."
                    : "Все команды останутся в списке без группы. Их доступность в проектах сохранится."}
                </p>
              )}
            </>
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
            {action !== "color" && (
              <button
                disabled={busy}
                className={action === "delete" ? "danger" : "primary"}
              >
                {action === "delete" ? "Удалить только группу" : "Сохранить"}
              </button>
            )}
          </div>
        </form>
      )}
    </dialog>
  );
}

const GroupState = React.createContext(null);
const storageKey = "collapsedGroups";
function loadCollapsed() {
  try {
    return new Set(JSON.parse(localStorage.getItem(storageKey)));
  } catch {
    return new Set();
  }
}

export function GroupPreferences({
  projects,
  cards,
  children,
  saveGroups,
  create,
}) {
  const [menu, openMenu] = useState(null);
  async function apply(items, updated) {
    const { kind, first, onRename } = menu;
    await saveGroups(kind, items, first, updated);
    if (first.group !== updated.group) {
      const before = kind + ":" + groupKey(first);
      const after = kind + ":" + groupKey(updated);
      setCollapsed((previous) => {
        const next = new Set(previous);
        if (next.delete(before) && updated.group) next.add(after);
        return next;
      });
      onRename?.(first.group, updated.group);
    }
    openMenu(null);
  }
  const [collapsed, setCollapsed] = useState(loadCollapsed);
  // Only prune against the full database, never against a search or filtered view.
  React.useEffect(() => {
    const valid = new Set();
    for (const key of projects.map(groupKey))
      if (key) valid.add("projects:" + key);
    for (const key of cards.map(groupKey)) if (key) valid.add("cards:" + key);
    setCollapsed((previous) => {
      const next = new Set([...previous].filter((key) => valid.has(key)));
      return next.size === previous.size ? previous : next;
    });
  }, [projects, cards]);
  React.useEffect(() => {
    localStorage.setItem(storageKey, JSON.stringify([...collapsed]));
  }, [collapsed]);
  function toggle(id) {
    setCollapsed((previous) => {
      const next = new Set(previous);
      if (!next.delete(id)) next.add(id);
      return next;
    });
  }
  return (
    <GroupState.Provider value={{ collapsed, toggle, openMenu }}>
      {children}
      {menu && (
        <GroupMenu
          menu={menu}
          items={menu.kind === "cards" ? cards : projects}
          close={() => openMenu(null)}
          apply={apply}
          create={create}
        />
      )}
    </GroupState.Provider>
  );
}

export default function Collections({
  items,
  definitions,
  commands = false,
  onRename,
  move,
  children,
}) {
  const { collapsed, toggle, openMenu } = React.useContext(GroupState);
  const metadata = new Map(
    definitions.map((group) => [groupKey(group), group]),
  );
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
      {[...collections(items, definitions)].map(([key, rows]) => {
        const first = metadata.get(key) || rows[0];
        const group = { key, pid: first.pid || "", whole: true };
        const content = rows.map((item) => {
          const row = { key, id: item.id, pid: item.pid || "" };
          return children(item, grip(row), target(row));
        });
        const body = commands ? <div className="grid">{content}</div> : content;
        if (!key) return <React.Fragment key={key}>{body}</React.Fragment>;
        const id = (commands ? "cards:" : "projects:") + key;
        return (
          <details
            key={key}
            className="collection"
            open={!collapsed.has(id)}
            style={{ "--accent": first.groupColor || "#bda6ff" }}
            {...target(group)}
          >
            <summary
              title={first.group}
              onContextMenu={(e) => {
                e.preventDefault();
                openMenu({
                  kind: commands ? "cards" : "projects",
                  first,
                  x: e.clientX,
                  y: e.clientY,
                  onRename,
                });
              }}
              onClick={(e) => {
                e.preventDefault();
                toggle(id);
              }}
            >
              {grip(group)}
              {first.group}
              {commands && !first.pid && " · Общие"} <span>{rows.length}</span>
            </summary>
            {rows.length ? (
              body
            ) : (
              <div className="emptyGroup">
                Перетащите сюда {commands ? "команду" : "проект"}
              </div>
            )}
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
