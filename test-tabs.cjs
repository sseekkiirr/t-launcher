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
        const tabs=()=>document.querySelectorAll('main:not([hidden]) .tabs button:has(.closeTab)')
        const names=()=>[...tabs()].map(t=>t.querySelector('.tabLabel').textContent).join('|')
        for(let i=0;i<50&&!tabs().length;i++)await tick()
        const checkActive=(i)=>{
          const saved=JSON.parse(localStorage.getItem('terminalTabs:mac'))
          if(!tabs()[i].matches('.on')||saved.filter(row=>row.active).length!==1||!saved[i].active)throw Error('Wrong active tab '+i)
        }
        async function move(from,to,after){
          const source=tabs()[from], target=tabs()[to]
          if(!source.draggable)throw Error('Not draggable')
          const rect=target.getBoundingClientRect()
          const dataTransfer=new DataTransfer()
          const send=(el,type)=>el.dispatchEvent(new DragEvent(type,{bubbles:true,cancelable:true,dataTransfer,clientX:rect.left+rect.width*(after ? .8 : .2)}))
          send(source,'dragstart')
          send(target,'dragover')
          await tick()
          if(!document.querySelector('.tabs [data-insert]'))throw Error('No insertion marker')
          send(target,'drop')
          send(source,'dragend')
          await tick()
        }
        async function rename(i,value,type='dblclick') {
          tabs()[i].dispatchEvent(new MouseEvent(type,{bubbles:true,cancelable:true}))
          await tick()
          const input=document.querySelector('dialog[open] input[name=tabName]')
          input.value=value
          input.form.requestSubmit()
          await tick()
        }
        if(${restart}){
          const demo=document.querySelector('aside [title="Demo"]')
          if(!demo?.matches('.on'))throw Error('Last project not restored')
          if(tabs().length!==2||!tabs()[1].matches('.on'))throw Error('Second project selection lost')
          document.querySelector('aside [title="Мой Mac"]').click()
          await tick()
          if(names()!=='Логи|Терминал 2|Сборка')throw Error('Restore: '+names())
          checkActive(2)
          await move(0,2,true)
          checkActive(1)
          tabs()[0].click()
          await tick()
          checkActive(0)
          if(names()!=='Терминал 2|Сборка|Логи')throw Error('Move right: '+names())
          tabs()[0].querySelector('.closeTab').click()
          await tick()
          checkActive(0)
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
          document.querySelector('[aria-label="Новая вкладка"]').click()
          await tick()
          const active=document.querySelector('.tabs .on')
          await move(0,2,true)
          if(names()!=='Логи|Терминал 2|Сборка'||!active.classList.contains('on')||document.querySelectorAll('.xterm')[2]!==session)throw Error('Move right: '+names())
          await move(2,0,false)
          if(names()!=='Сборка|Логи|Терминал 2')throw Error('Move left: '+names())
          tabs()[0].click()
          await tick()
          checkActive(0)
          await move(0,2,true)
          checkActive(2)
          tabs()[1].click()
          await tick()
          checkActive(1)
          tabs()[2].click()
          await tick()
          checkActive(2)
          document.querySelector('aside [title="Создать проект"]').click()
          await tick()
          const input=document.querySelector('form input')
          Object.getOwnPropertyDescriptor(HTMLInputElement.prototype,'value').set.call(input,'Demo')
          input.dispatchEvent(new Event('input',{bubbles:true}))
          await tick()
          document.querySelector('form .primary').click()
          await tick()
          document.querySelector('main:not([hidden]) [aria-label="Новая вкладка"]').click()
          await tick()
          if(tabs().length!==2||!tabs()[1].matches('.on'))throw Error('Second project setup failed')
        }
      })()`);
      console.log(
        restart
          ? "Last project, active tabs and reset passed"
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
