// Preserve old keys as permanent IDs so existing parent links and collapsed
// preferences remain valid. New groups use UUIDs regardless of their names.
export function groupKey(item) {
  return item.group
    ? item.groupId || JSON.stringify([item.pid || "", item.group])
    : "";
}

export function groupList(items, saved = []) {
  const groups = new Map(
    saved.map((g) => [groupKey(g), { ...g, groupId: groupKey(g) }]),
  );
  for (const item of items) {
    const key = groupKey(item);
    if (key && !groups.has(key))
      groups.set(key, {
        groupId: key,
        group: item.group,
        pid: item.pid,
        groupColor: item.groupColor,
      });
  }
  return [...groups.values()];
}

export function nameTaken(groups, candidate) {
  return groups.some(
    (other) =>
      (!candidate.groupId || groupKey(other) !== candidate.groupId) &&
      (other.pid || "") === (candidate.pid || "") &&
      (other.parent || "") === (candidate.parent || "") &&
      other.group === candidate.group,
  );
}

export function groupPath(groups, current) {
  const parts = [];
  const seen = new Set();
  while (current && !seen.has(groupKey(current))) {
    seen.add(groupKey(current));
    parts.unshift(current.group);
    if (!current.parent) break;
    current = groups.find((g) => groupKey(g) === current.parent);
  }
  return parts.join(" › ");
}

export function collections(items, definitions) {
  const groups = new Map([["", []]]);
  for (const group of definitions) groups.set(groupKey(group), []);
  for (const item of items) groups.get(groupKey(item))?.push(item);
  if (!groups.get("").length) groups.delete("");
  return groups;
}

// A parent is a scoped group key. A group may never become its own ancestor.
export function canParent(definitions, source, parent) {
  const seen = new Set([source.key]);
  while (parent) {
    if (seen.has(parent)) return false;
    seen.add(parent);
    const group = definitions.find((g) => groupKey(g) === parent);
    if (!group || (group.pid || "") !== source.pid) return false;
    parent = group.parent;
  }
  return true;
}

// Move in the full list, even when search or a project filter hides siblings.
export function reorder(items, definitions, source, target, after) {
  if (source.whole) {
    const groups = [...definitions];
    const index = groups.findIndex((g) => groupKey(g) === source.key);
    if (index < 0 || source.key === target.key) return;
    const [moving] = groups.splice(index, 1);
    const destination = groups.findIndex((g) => groupKey(g) === target.key);
    if (target.key && destination < 0) return;
    const parent = target.inside ? target.key : groups[destination]?.parent;
    if (!canParent(definitions, source, parent)) return;
    if (nameTaken(definitions, { ...moving, parent })) return;
    const position = target.inside
      ? groups.length
      : destination + Number(after);
    groups.splice(position, 0, { ...moving, parent: parent || undefined });
    return { items, groups };
  }
  const item = items.find((row) => row.id === source.id);
  if (!item || target.id === item.id) return;
  const group = definitions.find((row) => groupKey(row) === target.key);
  if (target.key && (!group || (group.pid || "") !== (item.pid || ""))) return;
  const rows = items.filter((row) => row !== item);
  const position = target.id
    ? rows.findIndex((row) => row.id === target.id) + Number(after)
    : rows.length;
  rows.splice(position, 0, {
    ...item,
    groupId: group?.groupId,
    group: group?.group || "",
    groupColor: group?.groupColor,
  });
  return { items: rows, groups: definitions };
}
