const { app, dialog } = require("electron");
const fs = require("node:fs");
const assert = require("node:assert/strict");
const tmp = process.env.T_LAUNCHER_TEST_PROFILE;
if (!tmp) throw Error("Run via run-smoke.cjs");
app.setPath("userData", tmp);
process.env.PATH = tmp + "/mock:" + process.env.PATH;
const entries = fs.readdirSync(tmp + "/transfers");
assert.equal(entries.length, 3);
const record = entries
  .map((entry) => JSON.parse(fs.readFileSync(tmp + "/transfers/" + entry)))
  .find((row) => row.name === "restart");
assert.ok(record.progress.done > 0);
assert.equal(record.choices.length, 1);
assert.equal(record.endpoint.secret, undefined);
const partial = tmp + "/cancel/.t-launcher-" + record.job;
const saved = fs
  .readdirSync(partial)
  .filter((f) => f !== "lock")
  .reduce((n, f) => n + fs.statSync(partial + "/" + f).size, 0);
assert.ok(saved > 0 && saved < 4194304);
assert.equal(fs.readFileSync(tmp + "/cancel/restart", "utf8"), "original");
fs.writeFileSync(tmp + "/mock/bytes", "0");
dialog.showMessageBox = async () => {
  throw Error("Duplicate conflict prompt");
};
app.on("browser-window-created", (_, win) => {
  const wc = win.webContents;
  wc.once("did-finish-load", async () => {
    try {
      await new Promise((r) => setTimeout(r, 650));
      assert.equal(fs.readFileSync(tmp + "/mock/bytes", "utf8"), "0");
      await wc.executeJavaScript(`(async()=>{
 const active=s=>document.querySelector("main:not([hidden]) "+s)
 const tick=()=>new Promise(r=>setTimeout(r,150))
 if(!active('.terminalCollapse[aria-pressed=true]')||!active('.explorer:not([hidden]) .pane'))throw Error("Project layout lost")
 const addresses=[...document.querySelectorAll('main:not([hidden]) .pane input')].map(el=>el.value)
 if(addresses.length!==2||!addresses[0].endsWith('/multi')||!addresses[1].endsWith('/out'))throw Error('Pane paths lost '+addresses)
 active('.terminalCollapse').click()
 await tick()
 if(active('footer').style.height!=="184px")throw Error("Terminal height lost")
 active('[title="Настройки проекта"]').click()
 await tick()
 const remember=document.querySelector('input[name=rememberLayout]')
 if(!remember.checked)throw Error("Layout preference lost")
 remember.click()
 await tick()
 document.querySelector("form .primary").click()
 await tick()
 if(localStorage.getItem('workspace:mac')!==null)throw Error("Layout not cleared")
 ;[...document.querySelectorAll("aside button")].find(el=>el.innerText.includes("Demo")).click()
 await tick()
 if(!active('section:not([hidden])')||active('footer').style.height!=="260px")throw Error("Disabled layout restored")
 const projectGroup=document.querySelector('aside summary[title="Work"]').parentNode
 const commandGroup=active('section summary[title="Demo group"]').parentNode
 if(document.querySelector('aside summary').title!=='Second'||active('section summary').title!=='Second')throw Error('Group order lost')
 if(!projectGroup.open||commandGroup.open||document.querySelector('aside summary[title="Second"]').parentNode.open||!active('section summary[title="Second"]').parentNode.open)throw Error('Group expansion state lost')
 commandGroup.querySelector('summary').click()
 await tick()
 if(!commandGroup.open)throw Error('Cannot reopen restored group')
 if(!projectGroup.querySelector('button').textContent.includes('Move')||!commandGroup.querySelector('article').textContent.includes('Move'))throw Error('Item order lost')
 if(projectGroup.style.getPropertyValue('--accent')!=='#88c7ff'||commandGroup.style.getPropertyValue('--accent')!=='#a5dc83')throw Error('Group colors lost')
 if(!commandGroup.querySelector('.commandLine [title="Вставить"]')||!commandGroup.querySelector('.commandLine .run'))throw Error('Command actions missing')
 if(document.querySelector(".queueBar select").value!=="1")throw Error("Queue limit lost")
 const row=document.querySelector(".transfer.paused")
 if(!row||row.querySelector("progress").value<=0)throw Error("Missing restored job")
 const names=[...document.querySelectorAll(".transfer.paused strong")].map(el=>el.textContent)
 if(names.slice(1).join()!=="two,one")throw Error("Lost order "+names)
 document.querySelector(".queueBar .on").click()
 for(let i=0;i<200;i++){
   await new Promise(r=>setTimeout(r,50))
   if(document.querySelectorAll(".transfer.complete").length===3)return
 }
 throw Error(document.querySelector("#transfers").innerText)
 })()`);
      const retry = Number(fs.readFileSync(tmp + "/mock/bytes", "utf8"));
      assert.ok(retry >= 4194304 - saved && retry < 4194304 - saved + 1024);
      assert.deepEqual(
        fs.readFileSync(tmp + "/cancel/restart"),
        fs.readFileSync(tmp + "/source/nested/test"),
      );
      assert.deepEqual(fs.readdirSync(tmp + "/transfers"), []);
      assert.ok(!fs.existsSync(partial));
      assert.equal(fs.readFileSync(tmp + "/out/two", "utf8"), "2");
      assert.equal(fs.readFileSync(tmp + "/out/one", "utf8"), "1");
      console.log("Multiple selection, drag reorder and queue restore passed");
      console.log("Restart recovery passed", { saved, retry });
      // Only a local shell in the temporary test profile. Never invoke real ssh.
      const folder = tmp + "/dev project's folder";
      fs.mkdirSync(folder);
      fs.writeFileSync(
        tmp + "/mock/ssh",
        `#!/bin/sh
while [ "$#" -gt 2 ]; do shift; done
[ "$1" = "mock.invalid" ] || exit 1
export HOME="$(dirname "$(dirname "$0")")"
export SHELL=/bin/sh
touch "$HOME/connection-started"
if [ -f "$HOME/timeout" ]; then
  printf "ssh: connect to host mock.invalid port 22: Operation timed out\n" >&2
  exit 255
fi
exec /bin/sh -c "$2"
`,
      );
      const check = async (result, expected = "dev project's folder") =>
        wc.executeJavaScript(`(async()=>{
        const tick=()=>new Promise(r=>setTimeout(r,80))
        const find=s=>document.querySelector("main:not([hidden]) "+s)
        find(".sshAction").click()
        for(let i=0;i<60;i++){
          await tick()
          if(find(".sshState.${result}")){
            const output=find(".screen:not([hidden]) .xterm-rows")?.innerText
            if(output?.includes(${JSON.stringify(expected)})) return output
          }
        }
        throw Error(find("footer").innerText+" "+find("header").innerText)
      })()`);
      await wc.executeJavaScript(
        `[...document.querySelectorAll("aside button")].find(el=>el.innerText.includes("Mock")).click()`,
      );
      await new Promise((r) => setTimeout(r, 400));
      await wc.executeJavaScript(`(()=>{
        const panes=document.querySelectorAll('main:not([hidden]) .pane')
        if(panes.length!==2||panes[0].querySelector('button').textContent!=='Mac'||panes[1].querySelector('button').textContent!=='SSH'||panes[1].querySelector('input').value!=='/remote/test'||!panes[1].querySelector('.listing .primary'))throw Error('Remote panel state lost')
      })()`);
      assert.ok(!fs.existsSync(tmp + "/connection-started"));
      assert.ok((await check("connected")).includes("dev project's folder"));
      assert.ok(fs.existsSync(tmp + "/connection-started"));
      await wc.executeJavaScript(
        `document.querySelector('main:not([hidden]) [title="Новая вкладка"]').click()`,
      );
      await new Promise((r) => setTimeout(r, 200));
      fs.renameSync(folder, tmp + "/moved");
      assert.match(
        await check("failed", "рабочая папка недоступна"),
        /рабочая папка недоступна/,
      );
      fs.writeFileSync(tmp + "/timeout", "");
      const timeout = await check("failed", "VPN");
      assert.ok(
        timeout.includes("VPN") && timeout.includes("Operation timed out"),
        timeout,
      );
      fs.unlinkSync(tmp + "/timeout");
      console.log("SSH timeout and VPN hint passed");
      fs.renameSync(tmp + "/moved", folder);
      assert.ok((await check("connected")).includes("dev project's folder"));
      console.log(
        "Explicit SSH connection, project directory, failed cd and retry passed",
      );
      win.close();
    } catch (e) {
      console.error(e);
      app.exit(1);
    }
  });
});
require("./main.cjs");
setTimeout(() => app.exit(2), 35000);
