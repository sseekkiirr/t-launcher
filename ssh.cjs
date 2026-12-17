const quote = (s) => "'" + s.replaceAll("'", "'\\''") + "'";
function sshArgs(p) {
  if (
    !/^(?!-)[\w.@:-]+$/.test(p.host) ||
    (p.port && (!/^\d+$/.test(p.port) || +p.port > 65535 || +p.port < 1))
  )
    throw Error("Проверьте SSH-адрес и порт");
  return [
    ...(p.port ? ["-p", p.port] : []),
    ...(p.key ? ["-i", p.key] : []),
    "--",
    p.host,
  ];
}
const cd = (p, then = " && ") =>
  p.folder
    ? "cd -- " +
      (p.folder === "~"
        ? "~"
        : p.folder.startsWith("~/")
          ? "~/" + quote(p.folder.slice(2))
          : quote(p.folder)) +
      then
    : "";
function sshSession(p, id) {
  if (!/^[0-9a-f-]{36}$/.test(id)) throw Error("Некорректная вкладка");
  const enter = cd({ ...p, folder: p.folder || "~" }, " || exit 72; ");
  const command =
    enter +
    `printf '\\033]777;${id}\\007' && printf 'Подключено · ' && pwd && exec "\${SHELL:-/bin/sh}" -i`;
  return "sh -c " + quote(command);
}
module.exports = { quote, cd, sshArgs, sshSession };
