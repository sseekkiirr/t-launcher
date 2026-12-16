import React, { useRef, useState } from "react";
import {
  FolderPlus,
  ChevronRight,
  GripVertical,
  Pencil,
  Palette,
  Trash2,
  Plus,
} from "lucide-react";
import {
  collections,
  groupKey,
  canParent,
  nameTaken,
  groupPath,
} from "./ordering.js";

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
    if (name && name !== first.group && nameTaken(items, updated)) {
      setError("Группа с таким названием уже есть. Выберите другое название.");
      return;
    }
    if (!name) {
      const remaining = items.filter((g) => groupKey(g) !== key);
      const conflict = remaining.find(
        (g) =>
          g.parent === key &&
          nameTaken(remaining, { ...g, parent: first.parent }),
      );
      if (conflict) {
        setError(
          "На уровень выше уже есть группа «" +
            conflict.group +
            "». Переименуйте или переместите подгруппу перед удалением.",
        );
        return;
      }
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
              top: Math.max(6, Math.min(y, innerHeight - 236)),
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
          <button
            onClick={() => {
              close();
              menu.subgroup();
            }}
          >
            <FolderPlus />
            Создать подгруппу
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
                  Подгруппы перейдут на уровень выше.{" "}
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
    const parent = updated.group ? groupKey(updated) : first.parent;
    await saveGroups(
      kind,
      items.map((g) => (g.parent === groupKey(first) ? { ...g, parent } : g)),
      first,
      updated,
    );
    if (first.group !== updated.group) {
      const before = kind + ":" + groupKey(first);
      const after = kind + ":" + groupKey(updated);
      setCollapsed((previous) => {
        const next = new Set(previous);
        if (next.delete(before) && updated.group) next.add(after);
        return next;
      });
      onRename?.(groupKey(first), groupKey(updated));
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
  newGroup,
  selected,
  select,
  commands = false,
  onRename,
  move,
  children,
}) {
  const { collapsed, toggle, openMenu } = React.useContext(GroupState);

  const source = useRef(null);
  const highlighted = useRef(null);
  const [dragKind, setDragKind] = useState("");
  function clear() {
    if (highlighted.current) delete highlighted.current.dataset.insert;
    highlighted.current = null;
  }
  function finish() {
    clear();
    source.current = null;
    setDragKind("");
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
          setDragKind(row.whole ? "group" : row.key ? "item" : "");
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
      if (!from) return;
      e.stopPropagation();
      clear();
      const el = e.currentTarget;
      const rect = el.getBoundingClientRect();
      const horizontal = commands && !!row.id;
      const ratio = horizontal
        ? (e.clientX - rect.left) / rect.width
        : (e.clientY - rect.top) / rect.height;
      const after = ratio > 0.5;
      const inside =
        !row.id &&
        (!from.whole || !row.key || (ratio >= 0.25 && ratio <= 0.75));
      if (from.whole) {
        if (
          !row.whole ||
          from.key === row.key ||
          !canParent(definitions, from, inside ? row.key : row.parent)
        )
          return;
      } else if (
        from.id === row.id ||
        (!row.id && row.key && from.pid !== row.pid)
      )
        return;
      if (from.whole) {
        const moving = definitions.find((g) => groupKey(g) === from.key);
        if (
          moving &&
          nameTaken(definitions, {
            ...moving,
            parent: inside ? row.key : row.parent,
          })
        ) {
          if (e.type === "dragover") e.dataTransfer.dropEffect = "none";
          return;
        }
      }
      e.preventDefault();
      if (e.type === "drop") {
        finish();
        // Cards share one grid. Only dropping onto the tree changes membership.
        const key = commands && row.id ? from.key : row.key;
        move(
          commands ? "cards" : "projects",
          from,
          { ...row, key, inside },
          after,
        );
        return;
      }
      e.dataTransfer.dropEffect = "move";
      highlighted.current = el;
      el.dataset.insert = inside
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
  const buckets = collections(items, definitions);
  const branches = new Map();
  for (const entry of definitions) {
    const parent = entry.parent || "";
    if (!branches.has(parent)) branches.set(parent, []);
    branches.get(parent).push(entry);
  }
  function renderItem(item) {
    const row = { key: groupKey(item), id: item.id, pid: item.pid || "" };
    return children(item, grip(row), target(row));
  }
  function renderGroup(first) {
    const key = groupKey(first);
    const group = {
      key,
      pid: first.pid || "",
      whole: true,
      parent: first.parent,
    };
    const rows = buckets.get(key);
    const nested = branches.get(key) || [];
    const kind = commands ? "cards" : "projects";
    const id = kind + ":" + key;
    const closed = collapsed.has(id);
    return (
      <details
        key={key}
        className="collection"
        open={!closed}
        style={{ "--accent": first.groupColor || colors.Фиолетовый }}
      >
        <summary
          title={first.group}
          aria-current={commands && selected === key ? "true" : undefined}
          {...target(group)}
          onContextMenu={(e) => {
            e.preventDefault();
            openMenu({
              kind,
              first,
              x: e.clientX,
              y: e.clientY,
              onRename,
              subgroup: () =>
                newGroup({
                  kind,
                  parent: key,
                  parentName: groupPath(definitions, first),
                  pid: first.pid,
                  created: () => {
                    if (closed) toggle(id);
                  },
                }),
            });
          }}
          onClick={(e) => {
            e.preventDefault();
            if (commands) select(key);
            else toggle(id);
          }}
        >
          {commands &&
            (nested.length ? (
              <button
                className="branchToggle"
                title={closed ? "Развернуть" : "Свернуть"}
                onClick={(e) => {
                  e.preventDefault();
                  e.stopPropagation();
                  toggle(id);
                }}
              >
                <ChevronRight />
              </button>
            ) : (
              <i className="leaf" />
            ))}
          {grip(group)}
          <strong>
            {first.group}
            {commands && !first.pid && " · Общие"}
          </strong>
          <span className="count">{rows.length}</span>
        </summary>
        {!commands && rows.map(renderItem)}
        {!!nested.length && (
          <div className="branches">{nested.map(renderGroup)}</div>
        )}
        {!commands && !nested.length && !rows.length && (
          <div className="emptyGroup" {...target(group)}>
            Перетащите сюда проект
          </div>
        )}
      </details>
    );
  }
  const tree = (branches.get("") || []).map(renderGroup);
  const root = dragKind === "group" && (
    <div className="ungroup" {...target({ key: "", whole: true })}>
      На верхний уровень
    </div>
  );
  if (!commands)
    return (
      <>
        {buckets.get("")?.map(renderItem)}
        {tree}
        {root}
        {dragKind === "item" && (
          <div className="ungroup" {...target({ key: "" })}>
            Без группы
          </div>
        )}
      </>
    );
  const chosen = selected === "ungrouped" ? "" : selected;
  const visible = selected ? buckets.get(chosen) || [] : items;
  return (
    <div className="commandBrowser">
      {definitions.length > 0 && (
        <nav className="commandTree" aria-label="Группы команд">
          <button className={!selected ? "on" : ""} onClick={() => select("")}>
            Все команды
          </button>
          <button
            className={selected === "ungrouped" ? "on" : ""}
            onClick={() => select("ungrouped")}
            {...target({ key: "" })}
          >
            Без группы
          </button>
          {tree}
          {root}
        </nav>
      )}
      <div className="commandResults">
        <div className="grid">{visible.map(renderItem)}</div>
        {!visible.length && <p>Здесь пока нет команд</p>}
      </div>
    </div>
  );
}
