const { app } = require("electron");
const profile = process.env.T_LAUNCHER_TEST_PROFILE;
if (!profile) throw Error("Run npm run test:tabs");
app.setPath("userData", profile);
const restart = process.argv.includes("--restore-tabs");
app.on("browser-window-created", (_, win) => {
  win.webContents.once("did-finish-load", async () => {
    try {
      await win.webContents.executeJavaScript(`(async()=>{
        const tick=()=>new Promise(r=>setTimeout(r,80))
        const tabs=()=>document.querySelectorAll('.tabs button:has(.closeTab)')
        const names=()=>[...tabs()].map(t=>t.querySelector('.tabLabel').textContent).join('|')
        for(let i=0;i<50&&!tabs().length;i++)await tick()
        async function rename(i,value,type='dblclick') {
          tabs()[i].dispatchEvent(new MouseEvent(type,{bubbles:true,cancelable:true}))
          await tick()
          const input=document.querySelector('dialog[open] input[name=tabName]')
          input.value=value
          input.form.requestSubmit()
          await tick()
        }
        if(${restart}){
          if(names()!=='Сборка|Логи')throw Error('Restore: '+names())
          tabs()[0].querySelector('.closeTab').click()
          await tick()
          if(names()!=='Логи')throw Error('Close: '+names())
          await rename(0,'   ')
          if(names()!=='Терминал 1'||localStorage.getItem('terminalTabs:mac'))throw Error('Reset: '+names())
        }else{
          const session=document.querySelector('.xterm')
          await rename(0,' Сборка ')
          for(const name of ['Временно','Логи']){
            document.querySelector('[aria-label="Новая вкладка"]').click()
            await tick()
            await rename(tabs().length-1,name,'contextmenu')
          }
          tabs()[1].querySelector('.closeTab').click()
          await tick()
          if(!session.isConnected||names()!=='Сборка|Логи')throw Error('Rename: '+names())
        }
      })()`);
      console.log(
        restart
          ? "Tab restoration and reset passed"
          : "Tab rename and close passed",
      );
      win.close();
    } catch (error) {
      console.error(error);
      app.exit(1);
    }
  });
});
require("./main.cjs");
setTimeout(() => app.exit(2), 15000);
