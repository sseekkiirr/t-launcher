const { app } = require("electron");
const profile = process.env.T_LAUNCHER_TEST_PROFILE;
if (!profile) throw Error("Run npm run test:syntax");
app.setPath("userData", profile);
const restart = process.argv.includes("--restart");
app.on("browser-window-created", (_, win) => {
  win.webContents.once("did-finish-load", async () => {
    try {
      await win.webContents.executeJavaScript(`(async()=>{
        const tick=()=>new Promise(r=>setTimeout(r,80))
        const get=s=>document.querySelector(s)
        for(let i=0;i<50&&!get('article pre');i++)await tick()
        const card=get('article pre')
        const tokenColor=el=>getComputedStyle(el.querySelector('.sh-function,.sh-builtin')).color
        const original=tokenColor(card)
        const open=async()=>{get('.appSettings').click();await tick()}
        await open()
        const picker=get('#syntaxTheme')
        const sample=get('.syntaxExample')
        if(!sample.clientHeight||!sample.querySelector('.sh-parameter'))throw Error("Missing example")
        if(${restart}){
          if(picker.value!=='paper'||original!=='rgb(24, 88, 160)'||original!==tokenColor(sample))throw Error('Theme lost')
          get('.shortcutDialog [title="Закрыть"]').click()
          await tick()
          get('article [title="Редактировать"]').click()
          await tick()
          if(tokenColor(get('.commandMirror'))!==original||get('textarea[name=code]').value!==card.textContent)throw Error('Editor mismatch')
          return
        }
        const colors=new Set()
        for(const option of picker.options){
          picker.value=option.value
          picker.dispatchEvent(new Event('change',{bubbles:true}))
          await tick()
          if(tokenColor(sample)!==tokenColor(card))throw Error('Preview differs from card')
          colors.add(tokenColor(card))
        }
        if(colors.size!==5)throw Error('Missing palette')
        get('.shortcutDialog [title="Закрыть"]').click()
        await tick()
        if(tokenColor(card)!==original)throw Error('Cancel did not revert')
        await open()
        get('#syntaxTheme').value='paper'
        get('#syntaxTheme').dispatchEvent(new Event('change',{bubbles:true}))
        await tick()
        get('.shortcutDialog .primary').click()
        await tick()
        if(tokenColor(card)===original)throw Error('Save did not apply')
      })()`);
      console.log(
        restart
          ? "Syntax theme restored in editor and cards"
          : "Theme previews, cancel and save passed",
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
