export function groupKey(item) {
  return item.group ? JSON.stringify([item.pid || "", item.group]) : "";
}

// Older projects.json files only stored group names and colors on their members.
export function groupList(items, saved = []) {
  const groups = new Map(saved.map((group) => [groupKey(group), group]));
  for (const { group, pid, groupColor } of items) {
    if (!group) continue;
    const key = groupKey({ group, pid });
    if (!groups.has(key)) groups.set(key, { group, pid, groupColor });
  }
  return [...groups.values()];
}

export function collections(items, definitions) {
  const groups = new Map([["", []]]);
  for (const group of definitions) groups.set(groupKey(group), []);
  for (const item of items) groups.get(groupKey(item))?.push(item);
  if (!groups.get("").length) groups.delete("");
  return groups;
}

// Move in the full list, even when search or a project filter hides siblings.
export function reorder(items, definitions, source, target, after) {
  if (source.whole) {
    const groups = [...definitions];
    const index = groups.findIndex((group) => groupKey(group) === source.key);
    if (index < 0 || source.key === target.key) return;
    const [moving] = groups.splice(index, 1);
    const destination = groups.findIndex(
      (group) => groupKey(group) === target.key,
    );
    if (destination < 0) return;
    groups.splice(destination + Number(after), 0, moving);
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
    group: group?.group || "",
    groupColor: group?.groupColor,
  });
  return { items: rows, groups: definitions };
}
