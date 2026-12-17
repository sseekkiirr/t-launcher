const { app } = require("electron");
const fs = require("node:fs");
const assert = require("node:assert/strict");
const tmp = process.env.T_LAUNCHER_TEST_PROFILE;
if (!tmp) throw Error("Run npm run test:auto-ssh");
app.setPath("userData", tmp);
const restart = process.argv.includes("--restart");
const log = tmp + "/connections";
if (!restart) {
  fs.mkdirSync(tmp + "/work");
  fs.writeFileSync(log, "");
  fs.writeFileSync(
    tmp + "/projects.json",
    JSON.stringify({
      projects: [
        {
          id: "auto",
          name: "Auto",
          host: "mock.invalid",
          folder: tmp + "/work",
        },
        { id: "manual", name: "Manual", host: "manual.invalid", folder: "~" },
      ],
      cards: [],
    }),
  );
  fs.writeFileSync(
    tmp + "/mock-shell",
    `#!/bin/sh
while [ ! -f "$T_LAUNCHER_TEST_PROFILE/drop" ]; do sleep 0.1; done
rm "$T_LAUNCHER_TEST_PROFILE/drop"
exit 255
`,
    { mode: 0o700 },
  );
  fs.writeFileSync(
    tmp + "/ssh",
    `#!/bin/sh
while [ "$#" -gt 2 ]; do shift; done
echo "$1" >> "$T_LAUNCHER_TEST_PROFILE/connections"
[ "$1" = mock.invalid ] || exit 255
[ ! -f "$T_LAUNCHER_TEST_PROFILE/fail" ] || exit 255
export SHELL="$T_LAUNCHER_TEST_PROFILE/mock-shell"
exec /bin/sh -c "$2"
`,
    { mode: 0o700 },
  );
}
process.env.PATH = tmp + ":" + process.env.PATH;
app.on("browser-window-created", (_, win) => {
  win.webContents.once("did-finish-load", async () => {
    try {
      const run = (code) =>
        win.webContents.executeJavaScript(`(async()=>{
        const find=s=>document.querySelector("main:not([hidden]) "+s)
        const tick=()=>new Promise(r=>setTimeout(r,100))
        async function wait(s){
          for(let i=0;i<50;i++){
            if(find(s))return
            await tick()
          }
          throw Error("Missing "+s)
        }
        async function project(name){
          document.querySelector('aside [title="'+name+'"]').click()
          await tick()
        }
        ${code}
      })()`);
      if (!restart) {
        await run(`
          await wait(".sshState.idle")
          find('[title="Настройки проекта"]').click()
          await tick()
          const option=document.querySelector('[name=autoConnect]')
          if(option.checked)throw Error("Default enabled")
          const reconnect=document.querySelector('[name=autoReconnect]')
          if(reconnect.checked)throw Error('Reconnect enabled by default')
          reconnect.click()
          await tick()
          option.click()
          await tick()
          document.querySelector('form .primary').click()
          await wait(".sshState.connected")
          await project("Manual")
          await wait(".sshState.idle")
          await project("Auto")
          await wait(".sshState.connected")
          window.confirm=()=>true
          find(".sshAction").click()
          await wait(".sshState.closed")
          await tick()
          await project("Manual")
          await project("Auto")
          await wait(".sshState.connected")
          find('[aria-label="Новая вкладка"]').click()
          await wait(".sshState.idle")
        `);
      } else {
        await run(`
          await wait(".sshState.connected")
          if(!find(".tabs .on").textContent.includes("SSH 2"))throw Error("Wrong tab")
          await tick()
          if(!find(".screen:not([hidden]) .xterm-rows").textContent.includes("/work"))throw Error("Wrong folder")
        `);
      }
      if (restart) {
        fs.writeFileSync(tmp + "/drop", "");
        await run(`
          const session=find('.screen:not([hidden]) .xterm')
          await wait('.sshState.waiting')
          await wait('.sshState.connected')
          if(session!==find('.screen:not([hidden]) .xterm'))throw Error("Terminal replaced")
        `);
        fs.writeFileSync(tmp + "/drop", "");
        await run(`
          await wait('.sshState.waiting')
          find('.sshAction').click()
          await wait('.sshState.closed')
          await new Promise(resolve=>setTimeout(resolve,6250))
          if(!find('.sshState.closed'))throw Error("Cancelled reconnect ran")
          find('.sshAction').click()
          await wait('.sshState.connected')
        `);
        console.log("SSH reconnect and cancellation passed");
        fs.writeFileSync(tmp + "/fail", "");
        await run(`
          window.confirm=()=>true
          find(".sshAction").click()
          await wait(".sshState.closed")
          await project("Manual")
          await project("Auto")
          await wait(".sshState.failed")
          await tick()
          await tick()
          if(!find(".sshState.failed"))throw Error("Unexpected retry")
        `);
      }
      assert.equal(
        fs.readFileSync(log, "utf8"),
        "mock.invalid\n".repeat(restart ? 6 : 2),
      );
      console.log(
        restart
          ? "Startup SSH and active tab passed"
          : "Opt-in, switching and manual disconnect passed",
      );
      win.close();
    } catch (error) {
      console.error(error);
      app.exit(1);
    }
  });
});
require("./main.cjs");
setTimeout(() => app.exit(2), 40000);
