import React from "react";
import { accent } from "./accent.js";

const ansi = [
  "black",
  "red",
  "green",
  "yellow",
  "blue",
  "magenta",
  "cyan",
  "white",
  "brightBlack",
  "brightRed",
  "brightGreen",
  "brightYellow",
  "brightBlue",
  "brightMagenta",
  "brightCyan",
  "brightWhite",
];

function theme(
  name,
  background,
  foreground,
  cursor,
  selectionBackground,
  colors,
) {
  const values = colors.split(" ");
  return {
    name,
    colors: {
      background,
      foreground,
      cursor,
      cursorAccent: background,
      selectionBackground,
      ...Object.fromEntries(ansi.map((key, i) => [key, "#" + values[i]])),
    },
  };
}

const themes = {
  default: {
    name: "Как в приложении",
    colors: { background: "#101217", foreground: "#e4e6ee" },
  },
  night: theme(
    "Ночной синий",
    "#101c30",
    "#d8e6ff",
    "#72d9ff",
    "#284568",
    "182840 ff818b 76d6a0 ffc979 79b9ff cba5ff 6edce5 c2d3e8 8194b2 ffa3ac a3f8bb ffe49b a2d6ff e0c6ff 9ef7ff f5faff",
  ),
  forest: theme(
    "Хвойный лес",
    "#10231e",
    "#d6ede0",
    "#91edb4",
    "#285548",
    "142f25 f68c83 8bda97 e1c87d 82bde6 d49ad6 62d7c7 b5d2c7 79998d ffb7a8 bdf3b3 fde39f addbff f3bfec 97f8e6 f0fff8",
  ),
  ember: theme(
    "Угли",
    "#251c19",
    "#f5e1cd",
    "#ffb65c",
    "#614232",
    "362825 ff8879 bbd682 ffc063 91bde7 e6a0c4 78d6ce dfcab8 a08b80 ffa996 dbec96 ffda88 b4dbff ffc1e4 9af6e7 fff7eb",
  ),
  black: theme(
    "Чёрный",
    "#000000",
    "#eeeeee",
    "#ffffff",
    "#364862",
    "181818 ff6868 72dc72 f5df68 72abff e589ff 56dede dedede 929292 ff9999 aaffaa ffff99 aacfff ffb0ff aaffff ffffff",
  ),
  paper: theme(
    "Бумага · светлая",
    "#faf7ef",
    "#282c33",
    "#145998",
    "#c1dcf4",
    "272b30 b1263b 216638 885309 195da5 833e8f 00676f 747474 62676c c42334 167043 925900 005ac1 922586 006b83 454b54",
  ),
};

export function terminalTheme(id) {
  const colors = Object.hasOwn(themes, id)
    ? themes[id].colors
    : themes.default.colors;
  return { cursor: accent(), ...colors };
}

export function TerminalThemePicker({ value, onChange }) {
  const { background, foreground, cursor, green, blue } = terminalTheme(value);
  return (
    <>
      <label>
        Тема терминала
        <select
          name="terminalTheme"
          value={value || "default"}
          onChange={(e) => onChange(e.target.value)}
        >
          {Object.entries(themes).map(([id, t]) => (
            <option key={id} value={id}>
              {t.name}
            </option>
          ))}
        </select>
      </label>
      <div
        className="themePreview"
        style={{ background, color: foreground }}
        aria-label="Пример оформления терминала"
      >
        <span style={{ color: green || "#0dbc79" }}>user@host</span>{" "}
        <span style={{ color: blue || "#3b8eea" }}>~/app</span> $ git status{" "}
        <span style={{ color: cursor }}>█</span>
      </div>
    </>
  );
}
