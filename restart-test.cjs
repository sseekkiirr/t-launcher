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
 if(!active('summary[title="Empty shared"][aria-current=true]')||active('article'))throw Error("Selected command group not restored")
 if(document.querySelector('aside').offsetWidth||active('header .sidebarToggle').getAttribute('aria-expanded')!=='false')throw Error('Project sidebar collapse not restored '+localStorage.getItem('sidebar:projects:collapsed')+' '+document.querySelector('aside').offsetWidth)
 if(!active('[role=tab][id$="-tab-1"]').title.endsWith('9'))throw Error("Explorer shortcut lost")
 if(getComputedStyle(document.querySelector('aside .logo')).backgroundColor!=='rgb(98, 219, 200)')throw Error('Accent lost on restart')
 if(!document.querySelector('aside button.on').title.endsWith('7'))throw Error('Project shortcut lost on restart')
 if(!active('header .sidebarToggle').title.endsWith('8'))throw Error('Shortcut lost on restart')
 const mac=navigator.platform.startsWith('Mac')
 window.dispatchEvent(new KeyboardEvent('keydown',{code:'Digit8',metaKey:mac,ctrlKey:!mac,bubbles:true}))
 await tick()
 if(document.querySelector('aside').offsetWidth!==268)throw Error('Project sidebar width lost')
 active('[role=tab][id$="-tab-0"]').click()
 await tick()
 if(active('.commandTree').offsetWidth||active('.filters .sidebarToggle').getAttribute('aria-expanded')!=='false')throw Error('Command tree collapse not restored')
 active('.filters .sidebarToggle').click()
 await tick()
 if(active('.commandTree').offsetWidth!==252)throw Error('Command sidebar width lost')
 active('[role=tab][id$="-tab-1"]').click()
 await tick()
 const ratio=()=>active('.pane').offsetWidth/active('.panels').clientWidth
 if(Math.abs(ratio()-.55)>.002)throw Error('Explorer split not restored '+ratio())
 active('.panels .sidebarDivider').dispatchEvent(new MouseEvent('dblclick',{bubbles:true}))
 await tick()
 if(Math.abs(ratio()-.5)>.002)throw Error('Explorer split reset failed')
 const addresses=[...document.querySelectorAll('main:not([hidden]) .pane input')].map(el=>el.value)
 if(addresses.length!==2||!addresses[0].endsWith('/multi')||!addresses[1].endsWith('/out'))throw Error('Pane paths lost '+addresses)
 active('.terminalCollapse').click()
 await tick()
 if(active('footer').style.height!=="184px")throw Error("Terminal height lost")
 active('[title="Настройки проекта"]').click()
 await tick()
 if(document.querySelector('select[name=terminalTheme]').value!=='paper'||getComputedStyle(active('.screen')).backgroundColor!=='rgb(250, 247, 239)')throw Error('Theme lost after restart')
 const remember=document.querySelector('input[name=rememberLayout]')
 if(!remember.checked)throw Error("Layout preference lost")
 remember.click()
 await tick()
 document.querySelector("form .primary").click()
 await tick()
 active('.panels .sidebarDivider').dispatchEvent(new KeyboardEvent('keydown',{key:'End',bubbles:true}))
 await tick()
 if(ratio()<=.5||active('.pane+.pane').offsetWidth<280)throw Error('Minimum explorer width failed '+ratio()+' '+active('.pane+.pane').offsetWidth)
 if(localStorage.getItem('workspace:mac')!==null)throw Error("Layout not cleared")
 ;[...document.querySelectorAll("aside button")].find(el=>el.innerText.includes("Demo")).click()
 await tick()
 if(active('.commandTree').offsetWidth===252)throw Error('Shared project-specific tree width')
 if(!active('.commandTree>button.on')||active('summary[aria-current=true]'))throw Error('Remembered group without opt-in')
 if(!active('section:not([hidden])')||active('footer').style.height!=="260px")throw Error("Disabled layout restored")
 for(const summary of [document.querySelector('aside summary[title="Empty"]'),active('section summary[title="Empty"]'),active('section summary[title="Empty shared"]')]){
   if(summary?.querySelector('.count').textContent!=='0'||summary.parentNode.style.getPropertyValue('--accent')!=='#62dbc8') throw Error('Empty group not restored')
 }
 for(const root of [document.querySelector("aside"),active("section")]){
   if(root.querySelectorAll('summary[title="Twin"]').length!==2)throw Error('Lost duplicate names on restart')
 }
 const projectGroup=document.querySelector('aside summary[title="Work"]').parentNode
 const commandGroup=active('section summary[title="Demo group"]').parentNode
 if(document.querySelector('aside summary').title!=='Second'||active('section summary').title!=='Second')throw Error('Group order lost')
 if(!projectGroup.open||commandGroup.open||document.querySelector('aside summary[title="Second"]').parentNode.open||!active('section summary[title="Second"]').parentNode.open)throw Error('Group expansion state lost')
 for(const container of [projectGroup,commandGroup])if(!container.querySelector('summary[title="Child"]').parentNode.querySelector('summary[title="Empty"]'))throw Error("Nesting lost")
 commandGroup.querySelector('.branchToggle').click()
 commandGroup.querySelector('summary').click()
 await tick()
 if(!commandGroup.open)throw Error('Cannot reopen restored group')
 if(!projectGroup.querySelector('button').textContent.includes('Move')||!active('section article').textContent.includes('Move'))throw Error('Item order lost')
 if(projectGroup.style.getPropertyValue('--accent')!=='#88c7ff'||commandGroup.style.getPropertyValue('--accent')!=='#a5dc83')throw Error('Group colors lost')
 if(!active('section .commandLine [title="Вставить"]')||!active('section .commandLine .run'))throw Error('Command actions missing')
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
      await wc.executeJavaScript(`(async()=>{
        const tick=()=>new Promise(r=>setTimeout(r,120))
        const before=await window.bridge.call("init")
        const terminal=document.querySelector("main:not([hidden]) .xterm")
        for(const kind of ["cards","projects"]){
          const root=document.querySelector(kind==="cards"?"main:not([hidden]) section":"aside")
          const old=kind==="cards"?"Demo group":"Work"
          const group=name=>root.querySelector('summary[title="'+name+'"]')
          const menu=async(name,label)=>{
            group(name).dispatchEvent(new MouseEvent("contextmenu",{bubbles:true,cancelable:true,clientX:innerWidth-1,clientY:innerHeight-1}))
            await tick()
            const dialog=document.querySelector("dialog.menu[open]")
            if(!dialog||dialog.getBoundingClientRect().bottom>innerHeight)throw Error("Group menu outside viewport")
            const action=[...dialog.querySelectorAll("button")].find(button=>button.textContent===label)
            if(!action)throw Error("Missing action "+label)
            action.click()
            await tick()
          }
          if(kind==="cards") group(old).querySelector(".branchToggle").click()
          else group(old).click()
          await tick()
          await menu(old,"Переименовать группу")
          const form=document.querySelector("dialog form")
          form.elements.groupName.value="Second"
          form.requestSubmit()
          await tick()
          if(!form.querySelector('[role=alert]'))throw Error("Duplicate group accepted")
          form.elements.groupName.value="Renamed"
          form.requestSubmit()
          await tick()
          if(group(old)||!group("Renamed")||group("Renamed").parentNode.open)throw Error("Lost collapsed state on rename "+kind)
          await menu("Renamed","Изменить цвет")
          document.querySelector('dialog button[title="Розовый"]').click()
          await tick()
          const changed=await window.bridge.call("init")
          const rows=changed[kind].filter(item=>item.group==="Renamed")
          if(rows.length!==2||rows.some(item=>item.groupColor!=="#ff99bd"))throw Error("Group color failed "+kind)
          await menu("Renamed","Удалить группу")
          document.querySelector("dialog form .danger").click()
          await tick()
          const after=await window.bridge.call("init")
          if(!group("Child")||!group("Child").parentNode.contains(group("Empty")))throw Error("Subgroups lost on delete")
          if(group("Renamed")||after[kind].length!==before[kind].length||rows.some(row=>!after[kind].some(item=>item.id===row.id&&!item.group&&item.pid===row.pid&&item.code===row.code)))throw Error("Group removal lost items "+kind)
          if(!terminal||terminal!==document.querySelector("main:not([hidden]) .xterm"))throw Error("Terminal replaced")
          for(const name of kind==="cards"?["Second","Shared group","Empty","Empty shared"]:["Second","Empty"]){
            const original=before.groups[kind].find(item=>item.group===name)
            const opened=group(name).parentNode.open
            await menu(name,kind==="cards"?"Создать команду":"Создать проект")
            const editor=document.querySelector(".back form")
            if(!editor.querySelector("select[name=groupId]").selectedOptions[0].textContent.endsWith(name)||editor.querySelector("input").value)throw Error("Bad group defaults")
            const labels=[...editor.querySelector("select[name=groupId]").options].map(o=>o.textContent)
            if((kind==="projects"||original.pid)&&(!labels.includes("Second › Twin")||!labels.includes("Child › Empty › Twin")))throw Error("Missing distinct paths "+labels)
            if(kind==="cards"&&editor.querySelector("input[type=checkbox]").checked!==!original.pid)throw Error("Wrong scope")
            const type=async(input,value)=>{
              Object.getOwnPropertyDescriptor(Object.getPrototypeOf(input),"value").set.call(input,value)
              input.dispatchEvent(new Event("input",{bubbles:true}))
              await tick()
            }
            const title="Created "+kind+" "+name
            await type(editor.querySelector("input"),title)
            if(kind==="cards")await type(editor.querySelector("textarea[placeholder*=git]"),"pwd")
            editor.requestSubmit()
            await tick()
            const saved=(await window.bridge.call("init"))[kind].find(item=>item.name===title)
            if(!saved||saved.group!==name||saved.groupColor!==original.groupColor||saved.pid!==original.pid||group(name).parentNode.open!==opened)throw Error("Create in group failed "+title)
          }
        }
      })()`);
      console.log("Project and command group menu tests passed");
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
        `document.querySelector('main:not([hidden]) [aria-label="Новая вкладка"]').click()`,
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
