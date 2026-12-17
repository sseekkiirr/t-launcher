// Only change the SSH destination and command for the isolated benchmark.
const { app } = require("electron");
const fs = require("node:fs");
const path = require("node:path");
const profile = process.env.TL_PROFILE;
if (!profile || process.env.GITHUB_ACTIONS !== "true") throw Error("CI only");
app.setAppPath(path.resolve(__dirname, ".."));
app.setPath("userData", profile);
fs.writeFileSync(path.join(profile, "projects.json"), JSON.stringify({
  projects: [{id:"test", name:"SSH", host:"127.0.0.1", autoConnect:true, folder:"~"}],
  cards:[]
}));
const ssh = require("../ssh.cjs");
ssh.sshArgs = () => JSON.parse(process.env.TL_ARGS);
ssh.sshSession = () => "probe";
const pty = require("node-pty");
const spawn = pty.spawn;
pty.spawn = (...args) => {
  // Windows ConPTY may not resolve the bare "ssh" executable name.
  if (process.platform === "win32" && args[0] === "ssh") args[0] = process.env.TL_SSH;
  const proc = spawn(...args);
  let buffer = "";
  const listener = proc.onData(data => {
    buffer += data;
    if (buffer.includes("READY-SSH")) {
      listener.dispose();
      proc.write("pwd\r");
    }
  });
  return proc;
};
require("../main.cjs");
