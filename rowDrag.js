// Let native text selection and embedded buttons handle their own gestures.
export function rowDrag(enabled, onDragStart, onDragEnd) {
  if (!enabled) return { draggable: false };
  return {
    draggable: true,
    onPointerDownCapture({ currentTarget, target }) {
      const control = target.closest("button, pre");
      currentTarget.draggable = !control || control === currentTarget;
    },
    onPointerUp({ currentTarget }) {
      currentTarget.draggable = true;
    },
    onDragStart,
    onDragEnd,
  };
}
