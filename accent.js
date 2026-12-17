export const palette = {
  Голубой: "#80c5ff",
  Бирюзовый: "#62dbc8",
  Зелёный: "#a5dc83",
  Жёлтый: "#f5cf76",
  Оранжевый: "#ffab77",
  Розовый: "#ff99bd",
  Фиолетовый: "#b39aff",
  Серый: "#b5bdcc",
};
export const defaultAccent = palette.Голубой;
export function savedAccent() {
  const value = localStorage.getItem("appAccent");
  return /^#[0-9a-f]{6}$/i.test(value) ? value : defaultAccent;
}

// Keep dark custom colors legible as text and button fills on the dark UI.
export function displayAccent(value) {
  const rgb = value
    .slice(1)
    .match(/../g)
    .map((part) => parseInt(part, 16));
  for (let step = 0; step <= 100; step++) {
    const mixed = rgb.map((c) => Math.round(c + ((255 - c) * step) / 100));
    const [r, g, b] = mixed.map((c) =>
      c <= 10 ? c / 3294.6 : ((c / 255 + 0.055) / 1.055) ** 2.4,
    );
    if (0.2126 * r + 0.7152 * g + 0.0722 * b >= 0.39)
      return "#" + mixed.map((c) => c.toString(16).padStart(2, "0")).join("");
  }
}
export function accent() {
  return document.documentElement.style.getPropertyValue("--app-accent");
}
export function previewAccent(value) {
  document.documentElement.style.setProperty(
    "--app-accent",
    displayAccent(value),
  );
  window.dispatchEvent(new Event("accentchange"));
}
previewAccent(savedAccent());
