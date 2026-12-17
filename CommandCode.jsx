import React, { memo, useLayoutEffect, useRef } from "react";
import Prism from "prismjs";
import "prismjs/components/prism-bash.js";

const bash = Prism.languages.extend("bash", {
  parameter: {
    pattern: /(^|\s)--?[\w][\w.-]*(?=[=\s]|$)/,
    lookbehind: true,
  },
});

// Render text nodes so shell metacharacters and markup remain literal.
function renderTokens(tokens) {
  if (typeof tokens === "string") return tokens;
  return tokens.map((token, index) =>
    typeof token === "string" ? (
      token
    ) : (
      <span className={"sh-" + token.type} key={index}>
        {renderTokens(token.content)}
      </span>
    ),
  );
}

export const CommandCode = memo(function CommandCode({ text }) {
  // Avoid blocking input on very large pasted scripts or deeply nested syntax.
  if (text.length > 32768) return text;
  try {
    return renderTokens(Prism.tokenize(text, bash));
  } catch {
    return text;
  }
});

export function CommandEditor({ value, onChange }) {
  const field = useRef(null);
  const mirror = useRef(null);
  function sync() {
    const input = field.current;
    const layer = mirror.current;
    layer.style.width = input.clientWidth + "px";
    layer.scrollTop = input.scrollTop;
    layer.scrollLeft = input.scrollLeft;
  }
  useLayoutEffect(() => {
    const observer = new ResizeObserver(sync);
    observer.observe(field.current);
    return () => observer.disconnect();
  }, []);
  useLayoutEffect(sync, [value]);
  return (
    <span className="commandEditor">
      <span ref={mirror} className="commandMirror" aria-hidden="true">
        <CommandCode text={value} />
        {value.endsWith("\n") && "\u200b"}
      </span>
      <textarea
        ref={field}
        name="code"
        rows={5}
        spellCheck={false}
        required
        placeholder="Например, git status"
        value={value}
        onScroll={sync}
        onChange={onChange}
      />
    </span>
  );
}

const themes = {
  default: "Стандартная",
  ocean: "Океан",
  forest: "Хвойный лес",
  ember: "Угли",
  paper: "Бумага · светлая",
};

export function savedSyntaxTheme() {
  const name = localStorage.getItem("commandSyntaxTheme");
  return Object.hasOwn(themes, name) ? name : "default";
}

export function previewSyntaxTheme(name) {
  document.documentElement.dataset.syntaxTheme = name;
}
previewSyntaxTheme(savedSyntaxTheme());

const example = [
  "# Последние изменения в проекте",
  'cd "$HOME/projects" && git status --short',
  "git log --oneline | head -n 5",
].join("\n");

export function SyntaxThemePicker({ value, onChange }) {
  return (
    <>
      <h3>
        <label htmlFor="syntaxTheme">Тема подсветки команд</label>
      </h3>
      <select
        id="syntaxTheme"
        value={value}
        onChange={(e) => onChange(e.target.value)}
      >
        {Object.entries(themes).map(([id, name]) => (
          <option key={id} value={id}>
            {name}
          </option>
        ))}
      </select>
      <pre className="syntaxExample" aria-label="Пример подсветки команд">
        <CommandCode text={example} />
      </pre>
    </>
  );
}
