export function groupKey(item) {
  return item.group ? JSON.stringify([item.pid || "", item.group]) : "";
}

export function collections(items) {
  const groups = new Map();
  for (const item of items) {
    const key = groupKey(item);
    if (!groups.has(key)) groups.set(key, []);
    groups.get(key).push(item);
  }
  return groups;
}

// Always move in the full list, even when search or a project filter hides siblings.
export function reorder(items, source, target, after) {
  const groups = collections(items);
  if (source.whole) {
    const keys = [...groups.keys()];
    if (source.key === target.key || !groups.has(target.key)) return items;
    keys.splice(keys.indexOf(source.key), 1);
    keys.splice(keys.indexOf(target.key) + Number(after), 0, source.key);
    return keys.flatMap((key) => groups.get(key));
  }
  const item = items.find((row) => row.id === source.id);
  if (!item || target.id === item.id) return items;
  const destination = groups.get(target.key) || [];
  const first = destination[0];
  if (target.key && (!first || (first.pid || "") !== (item.pid || "")))
    return items;
  const origin = groups.get(groupKey(item));
  origin.splice(origin.indexOf(item), 1);
  const position = target.id
    ? destination.findIndex((row) => row.id === target.id) + Number(after)
    : destination.length;
  destination.splice(position, 0, {
    ...item,
    group: first?.group || "",
    groupColor: first?.groupColor,
  });
  groups.set(target.key, destination);
  return [...groups.values()].flat();
}
