const { app } = require("electron"),
  fs = require("fs");
if (!process.env.T_LAUNCHER_TEST_PROFILE) {
  console.error("Run smoke tests with node run-smoke.cjs");
  app.exit(1);
  return;
}
app.setPath("userData", process.env.T_LAUNCHER_TEST_PROFILE);
const tmp = app.getPath("userData");
const uiOnly = process.argv.includes("--ui");
if (!uiOnly) {
  fs.mkdirSync(tmp + "/mock");
  fs.mkdirSync(tmp + "/source");
  fs.mkdirSync(tmp + "/source/nested");
  fs.writeFileSync(tmp + "/source/nested/test", "round trip");
  fs.copyFileSync(__dirname + "/test-sftp.cjs", tmp + "/mock/ssh");
  fs.chmodSync(tmp + "/mock/ssh", 0o700);
}
app.on("browser-window-created", (_, win) => {
  const wc = win.webContents;
  wc.setBackgroundThrottling(false);
  const send = wc.send.bind(wc);
  wc.send = (event, data, ...args) => {
    if (event === "transfer-progress" && data.phase === "interrupted")
      console.log("Interrupted:", data.reason);
    return send(event, data, ...args);
  };
  wc.once("did-finish-load", async () => {
    try {
      await new Promise((r) => setTimeout(r, 1500));
      const tabKey = async (keyCode, modifiers, expected, count) => {
        for (const type of ["keyDown", "keyUp"])
          wc.sendInputEvent({ type, keyCode, modifiers });
        await new Promise((r) => setTimeout(r, 150));
        const tabs = await wc.executeJavaScript(
          `[...document.querySelectorAll('.tabs button:has(.closeTab)')].map(el=>el.classList.contains('on'))`,
        );
        if (tabs.length !== count || !tabs[expected])
          throw Error("Shortcut " + keyCode + " " + tabs);
      };
      const tabMods =
        process.platform === "darwin" ? ["meta"] : ["control", "shift"];
      await tabKey("T", tabMods, 1, 2);
      await tabKey("Tab", ["control"], 0, 2);
      await tabKey("Tab", ["control", "shift"], 1, 2);
      await tabKey("W", tabMods, 0, 1);
      console.log("Terminal tab shortcuts passed");
      const result = await wc.executeJavaScript(`(async()=>{
 const click=s=>document.querySelector(s).click()
 click('.run')
 await new Promise(r=>setTimeout(r,800))
 const requireHome=${JSON.stringify(require("os").homedir())}; const lines=document.querySelector('.xterm-rows').innerText
 click('[role=tab][id$="-tab-1"]')
 click('[aria-label="Новая вкладка"]')
 await new Promise(r=>setTimeout(r,800))
 click('[title="Две панели"]')
 await new Promise(r=>setTimeout(r,800))
 const panels=()=>[...document.querySelectorAll('[role=tabpanel]')].filter(el=>el.getClientRects().length)
 const visible=kind=>panels().length===1&&panels()[0].matches(kind)&&document.querySelector('footer').clientHeight>0
 const checkExpand=async kind=>{
   const footer=document.querySelector('footer')
   const height=footer.clientHeight
   const terminal=()=>footer.querySelector('.screen:not([hidden]) .xterm')
   const original=terminal()
   const area=panels()[0].clientHeight
   click('.terminalCollapse')
   await new Promise(r=>setTimeout(r,100))
   if(!visible(kind)||panels()[0].clientHeight<=area||terminal()||footer.clientHeight!==footer.querySelector('.terminalBar').offsetHeight||footer.querySelector('.handle').getClientRects().length)throw Error("Terminal collapse "+kind)
   click(kind==='section'?'.tabs .on':'.terminalCollapse')
   await new Promise(r=>setTimeout(r,100))
   if(footer.clientHeight!==height||terminal()!==original||!visible(kind))throw Error("Terminal reopen "+kind)
   click('.terminalExpand')
   await new Promise(r=>setTimeout(r,100))
   if(panels().length||document.querySelector('.workspaceBar').getClientRects().length||footer.querySelector('.handle').getClientRects().length||
      Math.abs(footer.getBoundingClientRect().top-document.querySelector('main header').getBoundingClientRect().bottom)>1||footer.clientHeight<=height)throw Error("Terminal expand "+kind)
   click('.terminalExpand')
   await new Promise(r=>setTimeout(r,100))
   if(!visible(kind)||footer.clientHeight!==height||!original||terminal()!==original)throw Error("Terminal restore "+kind)
 }
 const right=document.querySelector('.pane+.pane')
 await checkExpand('.explorer')
 if(!visible('.explorer')||parseFloat(getComputedStyle(right).borderLeftWidth)<1)throw Error("Explorer layout")
 click('[role=tab][id$="-tab-0"]')
 await new Promise(r=>setTimeout(r,100))
 if(!visible('section')||document.querySelector('.commandTools').hidden)throw Error("Commands layout")
 await checkExpand("section")
 click('[role=tab][id$="-tab-1"]')
 await new Promise(r=>setTimeout(r,100))
 if(!visible('.explorer')||right!==document.querySelector('.pane+.pane'))throw Error("Lost panels")
 const result=[document.querySelectorAll('article').length,lines.includes(requireHome),document.querySelectorAll('.screen').length,document.querySelectorAll('.pane').length,document.querySelectorAll('.entry').length>0]
 const tick=()=>new Promise(r=>setTimeout(r,200))
 const type=async(el,value)=>{
 Object.getOwnPropertyDescriptor(Object.getPrototypeOf(el),'value').set.call(el,value)
 el.dispatchEvent(new Event('input',{bubbles:true}))
 await tick()
 }
 const cards=[...document.querySelectorAll('main:not([hidden]) article')]
 const expand=card=>card.querySelector('button[aria-expanded]').click()
 expand(cards[0])
 await tick()
 if(!cards[0].matches('.expandedCard')||getComputedStyle(cards[0]).gridColumnEnd!=='-1')throw Error('Card expansion failed')
 expand(cards[1])
 await tick()
 if(cards[0].matches('.expandedCard')||!cards[1].matches('.expandedCard'))throw Error('Two expanded cards')
 expand(cards[1])
 await tick()
 const chooseGroup=async name=>{
   const select=document.querySelector('form select[name=groupId]')
   const found=[...select.options].find(o=>o.textContent===name)
   select.value=found?found.value:'new'
   select.dispatchEvent(new Event('change',{bubbles:true}))
   await tick()
   if(!found)await type(document.querySelector('input[name=newGroupName]'),name)
 }
 click('aside [title="Создать проект"]')
 await tick()
 await type(document.querySelector('form input'),'Demo')
 await chooseGroup('Work')
 click('.palette [title="Голубой"]')
 await tick()
 click('form .primary')
 await tick()
 result.push(document.querySelectorAll('main:not([hidden]) article').length)
 click('main:not([hidden]) .commandTools .primary')
 await tick()
 await type(document.querySelector('form input'),'Demo command')
 await chooseGroup('Demo group')
 click('.palette [title="Зелёный"]')
 await tick()
 click('.commandPalette [title="Розовый"]')
 await tick()
 const script=['# пример','  echo "<b>$HOME</b>" && git status --short','echo '+ 'x'.repeat(250),'pwd'].join(String.fromCharCode(10))
 const checkCode=el=>{
   if(el.textContent!==script||el.querySelector('b'))throw Error('Shell text changed')
   const colors=['function','comment','operator','string','environment','parameter'].map(t=>{
     const span=el.querySelector('.sh-'+t)
     if(!span)throw Error('Missing token '+t+' '+el.innerHTML)
     return getComputedStyle(span).color
   })
   if(new Set(colors).size!==colors.length)throw Error('Missing token colors')
   return colors.join()
 }
 const editor=document.querySelector('form textarea[name=code]')
 await type(editor,script)
 const mirror=document.querySelector('.commandMirror')
 const palette=checkCode(mirror)
 editor.scrollTop=editor.scrollHeight
 await tick()
 if(!editor.scrollTop||Math.abs(mirror.scrollTop-editor.scrollTop)>1)throw Error('Editor scroll out of sync '+mirror.scrollTop+'/'+editor.scrollTop)
 click('form .primary')
 await tick()
 result.push(document.querySelectorAll('main:not([hidden]) article').length)
 const longCard=document.querySelector('main:not([hidden]) article[data-group="Demo group"]')
 if(!longCard||longCard.querySelector('pre').textContent.split(String.fromCharCode(10)).length!==4)throw Error('Multiline card lost')
 if(getComputedStyle(longCard.querySelector('.badge')).color!=='rgb(255, 153, 189)')throw Error('Card tint lost')
 if(getComputedStyle(longCard.querySelector('pre')).overflow!=='hidden')throw Error('Compact command should clip')
 if(checkCode(longCard.querySelector('pre'))!==palette)throw Error('Card colors')
 longCard.querySelector('[title="Редактировать"]').click()
 await tick()
 if(document.querySelector('textarea[name=code]').value!==script||checkCode(document.querySelector('.commandMirror'))!==palette)throw Error('Edit highlighting')
 click('form [title="Закрыть"]')
 await tick()
 expand(longCard)
 await tick()
 const codeBlock=longCard.querySelector('pre')
 if(codeBlock.scrollWidth>codeBlock.clientWidth+1||codeBlock.scrollHeight>codeBlock.clientHeight+1||!codeBlock.clientHeight)throw Error('Expanded card clips the command')
 expand(longCard)
 await tick()
 const sort=async(start,end,after=false)=>{
   const dataTransfer=new DataTransfer()
   if(!start.draggable)throw Error('Row not draggable')
   const rect=end.getBoundingClientRect()
   const clientX=after?rect.right-2:rect.left+2
   const clientY=after==="inside"?rect.top+rect.height/2:after?rect.bottom-2:rect.top+2
   for(const [event,target] of [['dragstart',start],['dragover',end],['drop',end],['dragend',start]]){
     target.dispatchEvent(new DragEvent(event,{bubbles:true,cancelable:true,dataTransfer,clientX,clientY}))
   }
   await tick()
 }
 for(const commands of [true,false]){
   const root=commands?'main:not([hidden]) section':'aside'
   const rows=label=>commands?[...document.querySelectorAll(root+' article')].filter(el=>el.dataset.group===label):[...document.querySelector(root+' summary[title="'+label+'"]').parentNode.querySelectorAll(':scope > button')]
   const header=label=>document.querySelector(root+' summary[title="'+label+'"]')
   const first=commands?'Demo group':'Work'
   for(const name of ['Keep','Move']){
     click(commands?'main:not([hidden]) .commandTools .primary':'aside [title="Создать проект"]')
     await tick()
     await type(document.querySelector('form input'),name)
     await chooseGroup('Second')
     if(commands)await type(document.querySelector('form textarea[placeholder*=git]'),'pwd')
     click('form .primary')
     await tick()
   }
   await sort(rows('Second')[1],header(first))
   if(rows(first).length!==2||rows('Second').length!==1)throw Error('Move to group '+root)
   await sort(rows(first)[1],rows(first)[0])
   if(!rows(first)[0].textContent.includes('Move'))throw Error('Move before sibling '+root)
   const addEmpty=async(name,shared=false)=>{
     click(commands?'main:not([hidden]) [title="Создать группу команд"]':'aside [title="Создать группу проектов"]')
     await tick()
     await type(document.querySelector('.newGroup [name=groupName]'),name)
     click('.newGroup [title="Бирюзовый"]')
     if(shared)click('.newGroup input[type=checkbox]')
     await tick()
     click('.newGroup .primary')
     await tick()
     if(rows(name).length||header(name).querySelector('.count').textContent!=='0')throw Error("Empty group not created "+name)
   }
   await addEmpty('Empty')
   if(commands)await addEmpty('Empty shared',true)
   await sort(rows('Second')[0],header('Empty'))
   if(rows('Empty').length!==1||rows('Second').length)throw Error('Drop into empty group failed')
   await sort(rows('Empty')[0],header('Second'))
   if(rows('Empty').length||rows('Second').length!==1)throw Error('Last item move failed')
   header(first).dispatchEvent(new MouseEvent('contextmenu',{bubbles:true,cancelable:true}))
   await tick()
   ;[...document.querySelectorAll('dialog.menu button')].find(el=>el.textContent==='Создать подгруппу').click()
   await tick()
   await type(document.querySelector('.newGroup [name=groupName]'),'Child')
   click('.newGroup .primary')
   await tick()
   if(!header(first).parentNode.contains(header('Child')))throw Error("Child creation failed")
   await sort(header('Empty'),header('Child'),'inside')
   await sort(header(first),header('Empty'),'inside')
   if(!header('Child').parentNode.contains(header('Empty'))||!header(first).parentNode.contains(header('Child')))throw Error("Move or cycle guard failed")
   const child=parent=>header(parent).parentNode.querySelector('summary[title="Twin"]')
   for(const parent of ['Second','Empty','Empty']){
     const duplicate=!!child(parent)
     header(parent).dispatchEvent(new MouseEvent('contextmenu',{bubbles:true,cancelable:true}))
     await tick()
     ;[...document.querySelectorAll('dialog.menu button')].find(el=>el.textContent==='Создать подгруппу').click()
     await tick()
     await type(document.querySelector('.newGroup [name=groupName]'),'Twin')
     click('.newGroup .primary')
     await tick()
     if(duplicate){
       if(!document.querySelector('.newGroup [role=alert]'))throw Error("Duplicate sibling accepted")
       document.querySelector('.newGroup').dispatchEvent(new KeyboardEvent('keydown',{key:'Escape',bubbles:true}))
       await tick()
     }
     if(!child(parent))throw Error("Same name under distinct parents rejected")
   }
   await sort(child('Empty'),header('Second'),'inside')
   if(!child('Empty')||!child('Second'))throw Error("Moved onto duplicate sibling")
   await sort(rows('Second')[0],child('Second'))
   if(child('Second').querySelector('.count').textContent!=='1'||child('Empty').querySelector('.count').textContent!=='0')throw Error('Mixed same-name groups')
   await sort(commands?rows('Twin')[0]:child('Second').parentNode.querySelector(':scope > button'),header('Second'))
   const folded=commands?first:'Second'
   if(commands)header(first).querySelector('.branchToggle').click()
   else header(folded).click()
   await tick()
   await sort(header(first),header('Second'),true)
   if(header(folded).parentNode.open)throw Error('Collapsed group opened on reorder '+root)
   if(document.querySelector(root+' summary').title!=='Second')throw Error('Move group '+root)
   if(commands){
     const shared=document.querySelector(root+' article')
     await sort(shared,rows(first)[0])
     if(rows(first).length!==2)throw Error('Card ordering changed membership')
     await sort(shared,header(first))
     if(rows(first).length!==2)throw Error('Moved shared command to private group')
     header(first).click()
     await tick()
     if(document.querySelectorAll(root+' article').length!==2||rows(first).length!==2)throw Error('Command tree selection failed')
     click(root+' .commandTree > button')
     await tick()
     const search=document.querySelector('main:not([hidden]) .search input')
     await type(search,'Keep')
     await type(search,'')
     if(header(first).parentNode.open)throw Error('Collapsed group opened after search')
     header('Second').click()
     await tick()
     click('main:not([hidden]) .terminalExpand')
     await tick()
   }
 }
 ;[...document.querySelectorAll('aside button')].find(el=>el.textContent.includes('Demo')).click()
 await tick()
 if(document.querySelector('main:not([hidden]) summary[title="Demo group"]').parentNode.open)throw Error('Collapsed group opened on switch')
 click('aside>button')
 await tick()
 result.push(document.querySelectorAll('main:not([hidden]) article').length,document.querySelectorAll('main:not([hidden]) .screen').length)
 click('main:not([hidden]) [title="Настройки проекта"]')
 await tick()
 const screens=[...document.querySelectorAll('main:not([hidden]) .screen .xterm')]
 const picker=document.querySelector('select[name=terminalTheme]')
 if(!screens.length||picker.value!=='default')throw Error('Missing default terminal theme')
 picker.value='paper'
 picker.dispatchEvent(new Event('change',{bubbles:true}))
 await tick()
 const paper='rgb(250, 247, 239)'
 if(getComputedStyle(document.querySelector('.themePreview')).backgroundColor!==paper)throw Error('Theme preview')
 const remember=document.querySelector('input[name=rememberLayout]')
 if(remember.checked)throw Error('Layout persistence enabled by default')
 remember.click()
 await tick()
 click('form .primary')
 await tick()
 if(screens.some(el=>!el.isConnected||getComputedStyle(el.closest('.screen')).backgroundColor!==paper))throw Error('Terminal theme or session lost')
 if([...document.querySelectorAll('main[hidden] .screen')].some(el=>getComputedStyle(el).backgroundColor===paper))throw Error('Theme leaked between projects')
 const active=s=>document.querySelector('main:not([hidden]) '+s)
 active('[role=tab][id$="-tab-0"]').click()
 await tick()
 const card=active('article')
 for(const selector of ['pre','button']){
   const child=card.querySelector(selector)
   child.dispatchEvent(new PointerEvent('pointerdown',{bubbles:true}))
   if(card.draggable)throw Error('Control started a drag')
   child.dispatchEvent(new PointerEvent('pointerup',{bubbles:true}))
   if(!card.draggable)throw Error('Card drag not restored')
 }
 if(document.querySelector('.sortGrip,.grip')||getComputedStyle(document.querySelector('.queueBar select')).backgroundImage==='none')throw Error('Drag handles or select styling')
 active('summary[title="Empty shared"]').click()
 await tick()
 const handle=document.querySelector('main:not([hidden]) .handle')
 handle.dispatchEvent(new PointerEvent('pointermove',{bubbles:true,buttons:1,clientY:innerHeight-184}))
 await tick()
 click('main:not([hidden]) .terminalCollapse')
 await tick()
 return result
 })()`);
      const settle = () => new Promise((resolve) => setTimeout(resolve, 150));
      const dragDivider = async (selector, width) => {
        const { x, y, current } = await wc.executeJavaScript(`(()=>{
          const panel=document.querySelector('${selector}')
          const box=panel.getBoundingClientRect()
          return {x:Math.round(box.right-1),y:Math.round(box.top+box.height/2),current:panel.offsetWidth}
        })()`);
        const end = x + width - current;
        await wc.executeJavaScript(
          `document.querySelector('${selector}').parentElement.querySelector(':scope > .sidebarDivider').addEventListener('pointerdown',e=>{window.testPointer=e.pointerId},{once:true})`,
        );
        wc.sendInputEvent({
          type: "mouseDown",
          x,
          y,
          button: "left",
          clickCount: 1,
        });
        await settle();
        // Electron's synthetic mouseMove reports buttons=0 even with leftButton.
        const halfway = Math.round((x + end) / 2);
        await wc.executeJavaScript(
          `document.querySelector('${selector}').parentElement.querySelector(':scope > .sidebarDivider').dispatchEvent(new PointerEvent('pointermove',{pointerId:window.testPointer,clientX:${halfway},buttons:1,bubbles:true}))`,
        );
        await settle();
        if (
          (await wc.executeJavaScript(
            `document.querySelector('${selector}').offsetWidth`,
          )) !==
          current + halfway - x
        )
          throw Error("Divider did not track pointer");
        wc.sendInputEvent({
          type: "mouseUp",
          x: end,
          y,
          button: "left",
          clickCount: 1,
        });
        await settle();
        const actual = await wc.executeJavaScript(
          `document.querySelector('${selector}').offsetWidth`,
        );
        if (actual !== width)
          throw Error(selector + " drag failed " + actual + " vs " + width);
      };
      const tree = "main:not([hidden]) .commandTree";
      await dragDivider("aside", 268);
      await dragDivider(tree, 252);
      const size = win.getSize();
      await wc.executeJavaScript(
        'document.querySelector("aside + .sidebarDivider").dispatchEvent(new KeyboardEvent("keydown",{key:"End",bubbles:true}))',
      );
      await settle();
      win.setSize(960, 720);
      for (let attempt = 0; ; attempt++) {
        await settle();
        const [viewport, main, results] = await wc.executeJavaScript(
          '[innerWidth, document.querySelector("main:not([hidden])").clientWidth, document.querySelector("main:not([hidden]) .commandResults").clientWidth]',
        );
        if (viewport === 960 && main >= 680 && results >= 290) break;
        if (attempt >= 8)
          throw Error("Sidebars overflow narrow window " + [viewport, main, results]);
      }
      win.setSize(...size);
      await settle();
      await wc.executeJavaScript(
        'document.querySelector("aside + .sidebarDivider").dispatchEvent(new MouseEvent("dblclick",{bubbles:true}))',
      );
      await settle();
      if (
        (await wc.executeJavaScript(
          'document.querySelector("aside").offsetWidth',
        )) !== 212
      )
        throw Error("Sidebar reset failed");
      await dragDivider("aside", 268);
      await wc.executeJavaScript(`(async()=>{
        const active=s=>document.querySelector('main:not([hidden]) '+s)
        const toggle=async scope=>{
          active(scope+' .sidebarToggle').click()
          await new Promise(r=>setTimeout(r,100))
        }
        const check=(projects,commands)=>{
          if(document.querySelector('aside').offsetWidth!==projects||active('.commandTree').offsetWidth!==commands)throw Error('Sidebar visibility '+projects+' '+commands)
          if(!active('summary[title="Empty shared"][aria-current=true]'))throw Error('Group selection lost')
        }
        check(268,252)
        const tick=()=>new Promise(r=>setTimeout(r,80))
        const press=async(code,shiftKey=false)=>{
          const mac=navigator.platform.startsWith('Mac')
          const event=new KeyboardEvent('keydown',{code,key:code==='KeyB'?'и':code,metaKey:mac,ctrlKey:!mac,shiftKey,cancelable:true,bubbles:true})
          document.activeElement.dispatchEvent(event)
          await tick()
          return event.defaultPrevented
        }
        if(!await press('KeyJ')||active('.terminalCollapse').ariaPressed!=='false')throw Error('Collapse shortcut')
        active('.screen:not([hidden]) textarea').focus()
        if(!await press('KeyJ',true)||active('.terminalExpand').ariaPressed!=='true')throw Error('Expand from terminal')
        await press('KeyJ',true)
        await press('Digit2')
        if(active('.explorer').hidden)throw Error('Explorer shortcut')
        await press('Digit1')
        if(active('section').hidden)throw Error('Commands shortcut')
        await press('KeyJ')
        await press('KeyB')
        check(0,252)
        await press('KeyB',true)
        check(0,0)
        await press('KeyB')
        await press('KeyB',true)
        await press('Comma')
        const accent=()=>getComputedStyle(document.querySelector('aside .logo circle')).stroke
        const original=accent()
        const pick=()=>document.querySelectorAll('.accentPicker .swatch')[1].click()
        pick()
        await tick()
        if(accent()===original)throw Error('Accent preview')
        document.querySelector('.shortcutDialog [title="Закрыть"]').click()
        await tick()
        if(accent()!==original)throw Error('Accent cancel')
        await press('Comma')
        pick()
        const dialog=document.querySelector('dialog.shortcutDialog[open]')
        if(!dialog||dialog.querySelectorAll('[data-shortcut]').length!==13+dialog.querySelectorAll('[data-shortcut^="project:"]').length)throw Error('Missing shortcut editor')
        const record=dialog.querySelector('[data-shortcut=projects]')
        record.focus()
        record.click()
        await tick()
        await press('KeyJ')
        if(!dialog.querySelector('[role=alert]')||active('.terminalCollapse').ariaPressed!=='true')throw Error('Shortcut conflict')
        await press('Digit8')
        const rebind=dialog.querySelector('[data-shortcut=showExplorer]')
        rebind.focus()
        rebind.click()
        await tick()
        await press('Digit9')
        const direct=dialog.querySelector('[data-shortcut^="project:"]')
        direct.focus()
        direct.click()
        await tick()
        await press('Digit9')
        if(!dialog.querySelector('[role=alert]'))throw Error('Project shortcut conflict')
        await press('Digit7')
        dialog.querySelector('.primary').click()
        await tick()
        const project=()=>document.querySelector('aside button.on')
        const first=project()
        if(!first.title.endsWith('7'))throw Error('Project tooltip')
        await press('BracketLeft',true)
        if(project()===first)throw Error('Previous project')
        await press('BracketRight',true)
        if(project()!==first)throw Error('Next project')
        await press('BracketRight',true)
        if(project()===first)throw Error('Project cycle')
        await press('Digit7')
        if(project()!==first)throw Error('Direct project shortcut')
        await press('Digit2')
        if(!active('.explorer').hidden)throw Error("Old shortcut still active")
        await press('Digit9')
        if(active('.explorer').hidden)throw Error("New shortcut inactive")
        await press('Digit1')
        if(!active('header .sidebarToggle').title.endsWith('8'))throw Error('Shortcut tooltip')
        await press('KeyB')
        check(268,252)
        await press('Digit8')
        check(0,252)
        await press('Digit8')
        check(268,252)
        const width=active('.commandResults').clientWidth
        await toggle('header')
        check(0,252)
        await toggle('.filters')
        check(0,0)
        if(active('.commandResults').clientWidth<width+500)throw Error('Collapsed panels still occupy space')
        await toggle('header')
        check(268,0)
        await toggle('.filters')
        check(268,252)
        await toggle('.filters')
        await toggle('header')
      })()`);
      await wc.executeJavaScript(
        `document.querySelector('main:not([hidden]) [role=tab][id$="-tab-1"]').click()`,
      );
      await settle();
      const left = "main:not([hidden]) .panels > .pane:first-child";
      const full = await wc.executeJavaScript(
        `document.querySelector('${left}').parentElement.clientWidth`,
      );
      const targetWidth = Math.round(full * 0.55);
      await dragDivider(left, targetWidth);
      await wc.executeJavaScript(`(async()=>{
        const active=s=>document.querySelector('main:not([hidden]) '+s)
        const tick=()=>new Promise(r=>setTimeout(r,150))
        active('[title="Две панели"]').click()
        await tick()
        if(active('.panels .sidebarDivider')||active('.pane').offsetWidth!==${full})throw Error("Single pane did not fill explorer")
        active('[title="Две панели"]').click()
        await tick()
        if(active('.pane').offsetWidth!==${targetWidth})throw Error("Explorer split lost on toggle")
      })()`);
      console.log("Explorer divider drag and toggle passed");
      console.log("Sidebar drag, minimum workspace and reset passed");
      if (uiOnly) {
        console.log("UI checks passed without file transfers");
        win.close();
        return;
      }
      process.env.PATH = tmp + "/mock:" + process.env.PATH;
      await wc.executeJavaScript(`(async()=>{
        const {call}=window.bridge
        const db=await call('init')
        localStorage.setItem('workspace:mock',JSON.stringify({exploring:true,mode:2,panels:[{local:true,folder:${JSON.stringify(tmp)}},{local:false,folder:'/remote/test'}]}))
        db.projects.push({id:'mock',rememberLayout:true,host:'mock.invalid',name:'Mock',folder:"~/dev project's folder"})
        db.cards.push({id:'shared-test',pid:'',name:'Shared',group:'Shared group',groupColor:'#ffab77',icon:'Shell',code:'pwd'})
        await call('update',db)
        const tmp=${JSON.stringify(tmp)}
        await call('transfer','mock',true,tmp+'/source',tmp,'remote',false)
        await call('transfer','mock',false,tmp+'/remote',tmp,'returned',true)
      })()`);
      require("node:assert").strictEqual(
        fs.readFileSync(tmp + "/returned/nested/test", "utf8"),
        "round trip",
      );
      const assert = require("node:assert/strict");
      const { dialog } = require("electron");
      let prompts = 0;
      dialog.showMessageBox = async (_, opts) => {
        assert.ok(opts.checkboxLabel);
        assert.deepEqual(opts.buttons, [
          "Пропустить",
          "Заменить",
          "Отменить копирование",
        ]);
        return { response: prompts++ === 0 ? 0 : 1, checkboxChecked: true };
      };
      for (const dir of ["source", "remote", "returned"]) {
        fs.writeFileSync(tmp + "/" + dir + "/nested/second", dir);
      }
      fs.writeFileSync(tmp + "/source/nested/test", "changed");
      await wc.executeJavaScript(`(async()=>{
        const tmp=${JSON.stringify(tmp)}
        await window.bridge.call('transfer','mock',true,tmp+'/source',tmp,'remote',false)
        await window.bridge.call('transfer','mock',false,tmp+'/remote',tmp,'returned',true)
        await window.bridge.call('transfer','mac',false,tmp+'/source',tmp,'returned',false)
      })()`);
      assert.equal(prompts, 3);
      assert.equal(
        fs.readFileSync(tmp + "/remote/nested/second", "utf8"),
        "remote",
      );
      assert.equal(
        fs.readFileSync(tmp + "/returned/nested/test", "utf8"),
        "changed",
      );
      // Skip existing large files in both directions but still copy new siblings.
      dialog.showMessageBox = async () => ({
        response: 0,
        checkboxChecked: true,
      });
      fs.writeFileSync(tmp + "/source/nested/test", Buffer.alloc(4194304, 1));
      fs.writeFileSync(tmp + "/source/new.txt", "new");
      await wc.executeJavaScript(`(async()=>{
        const tmp=${JSON.stringify(tmp)}
        await window.bridge.call('transfer','mock',true,tmp+'/source',tmp,'remote',false)
        await window.bridge.call('transfer','mock',false,tmp+'/remote',tmp,'returned',true)
      })()`);
      assert.equal(
        fs.readFileSync(tmp + "/remote/nested/test", "utf8"),
        "round trip",
      );
      assert.equal(
        fs.readFileSync(tmp + "/returned/nested/test", "utf8"),
        "changed",
      );
      assert.equal(fs.readFileSync(tmp + "/returned/new.txt", "utf8"), "new");
      fs.writeFileSync(tmp + "/mock/slow", "12");
      fs.mkdirSync(tmp + "/cancel");
      fs.writeFileSync(tmp + "/cancel/old", "preserved");
      dialog.showMessageBox = async () => ({
        response: 1,
        checkboxChecked: true,
      });
      fs.mkdirSync(tmp + "/queue-test");
      const sequence = await wc.executeJavaScript(`(async()=>{
        const tmp=${JSON.stringify(tmp)}
        const {call}=window.bridge
        const wait=async predicate=>{
          for(let i=0;i<150;i++){
            await new Promise(r=>setTimeout(r,30))
            if(await predicate())return
          }
          throw Error("Queue timeout "+document.querySelector("#transfers").innerText)
        }
        const toggle=()=>document.querySelector(".queueToggle").click()
        const setLimit=n=>{
          const select=document.querySelector(".queueBar select")
          select.value=String(n)
          select.dispatchEvent(new Event("change",{bubbles:true}))
        }
        toggle()
        setLimit(1)
        await wait(async()=>{const s=await call("queueState");return s.paused&&s.limit===1})
        const results=[]
        const tasks=["a","b","c"].map(name=>call("transfer","mock",true,tmp+"/source/nested/test",tmp+"/queue-test",name,false).then(()=>results.push(name)))
        const rows=()=>[...document.querySelectorAll(".transfer.queued")]
        await wait(()=>rows().length===3)
        const ids=rows().map(row=>row.dataset.job)
        const state=()=>call("queueState")
        rows()[2].querySelector('[title="Выше"]').click()
        await wait(async()=>(await state()).order[1]===ids[2])
        rows()[1].querySelector('[title="Выше"]').click()
        await wait(async()=>(await state()).order[0]===ids[2])
        rows()[2].querySelector(".pause").click()
        toggle()
        await wait(async()=>{const s=await state();return s.running.length===1&&s.running[0]===ids[2]&&document.querySelector(".transfer.copying progress")?.value>0})
        setLimit(2)
        await wait(()=>document.querySelectorAll(".transfer.copying").length===2)
        toggle()
        await wait(async()=>{const s=await state();return s.paused&&!s.running.length&&rows().length===2})
        setLimit(1)
        toggle()
        await wait(()=>results.length===2)
        await wait(()=>!!document.querySelector(".transfer.paused .resume"))
        document.querySelector(".transfer.paused .resume").click()
        await Promise.all(tasks)
        return results
      })()`);
      assert.deepEqual(sequence, ["c", "a", "b"]);
      for (const name of sequence)
        assert.deepEqual(
          fs.readFileSync(tmp + "/queue-test/" + name),
          fs.readFileSync(tmp + "/source/nested/test"),
        );
      console.log(
        "Queue order, concurrency, global and individual pause passed",
        sequence,
      );
      fs.mkdirSync(tmp + "/group/nested", { recursive: true });
      fs.mkdirSync(tmp + "/group-out/nested", { recursive: true });
      for (const f of ["a", "b", "c", "d"])
        fs.writeFileSync(tmp + "/group/nested/" + f, Buffer.alloc(786432, f));
      fs.writeFileSync(tmp + "/group-out/nested/d", "keep");
      const folderOrder = await wc.executeJavaScript(`(async()=>{
        const tmp=${JSON.stringify(tmp)}
        const {call}=window.bridge
        const tick=()=>new Promise(r=>setTimeout(r,30))
        const wait=async fn=>{
          for(let i=0;i<180;i++){await tick();if(fn())return}
          throw Error("Folder timeout: "+document.querySelector("#transfers").innerText)
        }
        await call("configureQueue","pause")
        const task=call("transfer","mock",true,tmp+"/group",tmp,"group-out",false,true)
        const find=s=>document.querySelector(s)
        await wait(()=>find(".queued .folderToggle"))
        find(".queued .folderToggle").click()
        const rows=()=>[...document.querySelectorAll(".folderRows .childRow")]
        await wait(()=>rows().length===4)
        const child=letter=>rows().find(r=>r.querySelector(".childPath").textContent==="nested/"+letter)
        const click=(letter,title)=>child(letter).querySelector('[title="'+title+'"]').click()
        click("b","Приостановить файл")
        click("d","Отменить передачу файла")
        click("c","Файл выше")
        await wait(()=>child("c")===rows()[1])
        click("c","Файл выше")
        await wait(()=>child("c")===rows()[0]&&child("b").classList.contains("paused")&&child("d").classList.contains("cancelled"))
        const order=[]
        window.bridge.progress(update=>{
          if(update.name==="group-out"&&update.phase==="copying"&&update.file.startsWith("group-out/")&&!order.includes(update.file))order.push(update.file)
        })
        await call("configureQueue","run")
        await wait(()=>child("a").classList.contains("done")&&find(".transfer.paused .folderToggle"))
        const output=await call("files","mac","list",tmp+"/group-out/nested")
        if(output.items.map(i=>i.name).sort().join()!=="a,c,d")throw Error("Incorrect partial folder")
        click("b","Продолжить файл")
        await task
        return order
      })()`);
      assert.deepEqual(folderOrder, [
        "group-out/nested/c",
        "group-out/nested/a",
        "group-out/nested/b",
      ]);
      assert.equal(
        fs.readFileSync(tmp + "/group-out/nested/d", "utf8"),
        "keep",
      );
      for (const f of ["a", "b", "c"])
        assert.deepEqual(
          fs.readFileSync(tmp + "/group-out/nested/" + f),
          fs.readFileSync(tmp + "/group/nested/" + f),
        );
      await wc.executeJavaScript(
        `window.bridge.call("transfer","mac",false,${JSON.stringify(tmp)}+"/group",${JSON.stringify(tmp)},"local-group",false,true)`,
      );
      assert.equal(fs.readdirSync(tmp + "/local-group/nested").length, 4);
      console.log("Folder controls passed", folderOrder);
      fs.mkdirSync(tmp + "/active");
      fs.writeFileSync(tmp + "/active/big", Buffer.alloc(4194304, 3));
      fs.writeFileSync(tmp + "/active/next", "next");
      await wc.executeJavaScript(`(async()=>{
        const tmp=${JSON.stringify(tmp)}
        const task=window.bridge.call("transfer","mock",true,tmp+"/active",tmp,"active-out",false,true)
        const wait=async f=>{
          for(let i=0;i<200;i++){
            await new Promise(r=>setTimeout(r,35))
            if(f())return
          }
          throw Error("No child progress: "+document.querySelector("#transfers").innerText)
        }
        const row=()=>document.querySelector(".copying .folderToggle")
        await wait(row)
        row().click()
        const big=()=>[...document.querySelectorAll(".childRow")].find(el=>el.querySelector(".childPath")?.textContent==="big")
        await wait(()=>big()&&document.querySelector(".transfer.copying progress")?.value>10)
        big().querySelector('[title="Приостановить файл"]').click()
        await wait(()=>big()?.classList.contains("paused")&&document.querySelector(".transfer.paused .folderToggle"))
        const listed=await window.bridge.call("files","mac","list",tmp+"/active-out")
        if(listed.items.length!==1||listed.items[0].name!=="next")throw Error("Unexpected partial folder")
        big().querySelector('[title="Продолжить файл"]').click()
        await task
      })()`);
      assert.deepEqual(
        fs.readFileSync(tmp + "/active-out/big"),
        fs.readFileSync(tmp + "/active/big"),
      );
      console.log("Mid-file pause and resume passed");
      const cancelled = await wc.executeJavaScript(`(async()=>{
        const tmp=${JSON.stringify(tmp)}
        const task=window.bridge.call("transfer","mock",true,tmp+"/source/nested/test",tmp+"/cancel","old",false)
        for(let i=0;i<100;i++){
          await new Promise(r=>setTimeout(r,40))
          const row=document.querySelector(".transfer.copying")
          if(row && row.innerText.includes("Осталось ≈") && row.innerText.includes("МБ/с")){
            const percent=row.querySelector("progress").value
            if(percent<=0||percent>=100) continue
            row.querySelector(".danger").click()
            return (await task).cancelled
          }
        }
        return false
      })()`);
      assert.equal(cancelled, true);
      assert.deepEqual(fs.readdirSync(tmp + "/cancel"), ["old"]);
      assert.equal(fs.readFileSync(tmp + "/cancel/old", "utf8"), "preserved");
      console.log("Progress, ETA, cancellation and cleanup passed");
      const pauseResult = await wc.executeJavaScript(`(async()=>{
        const tmp=${JSON.stringify(tmp)}
        const task=window.bridge.call("transfer","mock",true,tmp+"/source/nested/test",tmp+"/cancel","old",false)
        const wait=async (query)=>{
          for(let i=0;i<140;i++){
            await new Promise(r=>setTimeout(r,40))
            const row=document.querySelector(query)
            if(row && row.querySelector("progress").value>0)return row
          }
          throw Error(query+" "+document.querySelector("#transfers").innerText)
        }
        const row=await wait(".transfer.copying")
        row.querySelector(".pause").click()
        const paused=await wait(".transfer.paused")
        const before=paused.querySelector("progress").value
        paused.querySelector(".resume").click()
        const next=await wait(".transfer.copying")
        const after=next.querySelector("progress").value
        await task
        return [before,after]
      })()`);
      assert.ok(pauseResult[1] >= pauseResult[0]);
      assert.deepEqual(
        fs.readFileSync(tmp + "/cancel/old"),
        fs.readFileSync(tmp + "/source/nested/test"),
      );
      assert.deepEqual(fs.readdirSync(tmp + "/cancel"), ["old"]);
      console.log("Pause/resume passed", pauseResult);
      fs.writeFileSync(tmp + "/mock/drop", "1");
      await wc.executeJavaScript(`(async()=>{
        const tmp=${JSON.stringify(tmp)}
        const task=window.bridge.call("transfer","mock",false,tmp+"/source/nested/test",tmp+"/cancel","download",true)
        for(let i=0;i<150;i++){
          await new Promise(r=>setTimeout(r,40))
          const btn=document.querySelector(".transfer.interrupted .resume")
          if(btn){btn.click();return await task}
        }
        throw Error("No interrupted state")
      })()`);
      const count = Number(fs.readFileSync(tmp + "/mock/bytes", "utf8"));
      assert.ok(count >= 3145728 && count < 3146752);
      assert.deepEqual(
        fs.readFileSync(tmp + "/cancel/download"),
        fs.readFileSync(tmp + "/source/nested/test"),
      );
      assert.deepEqual(fs.readdirSync(tmp + "/cancel").sort(), [
        "download",
        "old",
      ]);
      console.log("Disconnect recovery passed. Retry bytes:", count);
      console.log("Mock SSH round trip passed", result);
      assert.equal(result.join(), "4,true,2,2,true,2,3,4,2");
      assert.deepEqual(fs.readdirSync(tmp + "/transfers"), []);
      fs.writeFileSync(tmp + "/mock/slow", "30");
      fs.writeFileSync(tmp + "/cancel/restart", "original");
      await wc.executeJavaScript(`(async()=>{
        const tmp=${JSON.stringify(tmp)}
        window.bridge.call("transfer","mock",false,tmp+"/source/nested/test",tmp+"/cancel","restart",true)
        for(let i=0;i<120;i++){
          await new Promise(r=>setTimeout(r,40))
          const bar=document.querySelector(".transfer.copying progress")
          if(bar && bar.value>20 && bar.value<80)return
        }
        throw Error("Restart test did not reach mid-transfer")
      })()`);
      fs.mkdirSync(tmp + "/multi");
      fs.mkdirSync(tmp + "/out");
      fs.writeFileSync(tmp + "/multi/one", "1");
      fs.writeFileSync(tmp + "/multi/two", "2");
      await wc.executeJavaScript(`(async()=>{
        const tmp=${JSON.stringify(tmp)}
        const tick=()=>new Promise(r=>setTimeout(r,90))
        const panes=[...document.querySelectorAll("main:not([hidden]) .pane")]
        for(const [index,pane] of panes.entries()){
          const input=pane.querySelector("input")
          Object.getOwnPropertyDescriptor(HTMLInputElement.prototype,"value").set.call(input,tmp+(index?"/out":"/multi"))
          input.dispatchEvent(new Event("input",{bubbles:true}))
          await tick()
          input.dispatchEvent(new KeyboardEvent("keydown",{key:"Enter",bubbles:true}))
        }
        await new Promise(r=>setTimeout(r,550))
        const entries=[...panes[0].querySelectorAll(".entry")]
        if(entries.map(e=>e.textContent).join()!=="one,two"||panes[1].querySelector(".entry")||panes[1].querySelector("small"))throw Error("Test folder not loaded")
        entries[0].click()
        await tick()
        entries[1].dispatchEvent(new MouseEvent("click",{bubbles:true,metaKey:true}))
        await tick()
        const drag=(start,end)=>{
          const dataTransfer=new DataTransfer()
          for(const [event,target] of [["dragstart",start],["dragover",end],["drop",end],["dragend",start]]){
            target.dispatchEvent(new DragEvent(event,{bubbles:true,cancelable:true,dataTransfer}))
          }
        }
        drag(entries[0],panes[1].querySelector(".listing"))
        await tick()
        const rows=[...document.querySelectorAll(".transfer.queued")]
        if(rows.length!==2)throw Error("Expected two waiting files")
        if(!rows[1].draggable)throw Error("Queue not draggable")
        drag(rows[1],rows[0])
        await tick()
        if(document.querySelector(".transfer.queued strong").textContent!=="two")throw Error("Drag order lost")
      })()`);
      assert.deepEqual(fs.readdirSync(tmp + "/out"), []);
      assert.equal(
        await wc.executeJavaScript(
          "localStorage.getItem('sidebar:projects:collapsed')",
        ),
        "true",
      );
      win.close();
    } catch (e) {
      console.error(e);
      app.exit(1);
    }
  });
});
require("./main.cjs");
setTimeout(() => app.exit(2), 65000);
