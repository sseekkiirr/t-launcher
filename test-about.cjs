const { app, Menu } = require("electron");
const assert = require("node:assert/strict");
const dir = process.env.T_LAUNCHER_TEST_PROFILE;
if (!dir) throw Error("Run npm run test:updates");
app.setPath("userData", dir);
let checks = 0;
global.fetch = async (url) => {
  assert.equal(
    url.href,
    "https://github.com/sseekkiirr/t-launcher/releases/latest/download/SHA256SUMS",
  );
  checks++;
  return new Response(
    [
      "t-launcher-9.0.0-macos-arm64.zip",
      "t-launcher-9.0.0-windows-x64.zip",
      "t-launcher_9.0.0_amd64.deb",
    ]
      .map((x) => "b".repeat(64) + "  " + x)
      .join("\n"),
  );
};
app.on("browser-window-created", (_, win) =>
  win.webContents.once("did-finish-load", async () => {
    try {
      const run = (body) =>
        win.webContents.executeJavaScript(`(async()=>{
 const get=s=>document.querySelector(s)
 const wait=async s=>{for(let i=0;i<80;i++){if(get(s))return get(s);await new Promise(r=>setTimeout(r,50))}throw Error(s)}
 ${body}
 })()`);
      await run('await wait(".appSettings")');
      if (process.platform === "darwin") {
        const menu = Menu.getApplicationMenu().items[0].submenu.items;
        menu.find((x) => x.label === "Настройки…").click();
      } else await run('get(".appSettings").click()');
      await run(`
   (await wait(".aboutLink")).click()
   const label=await wait(".appVersion")
   if(!label.textContent.includes("${require("./package.json").version}"))throw Error("version")
   get(".checkUpdates").click()
   await wait("[data-update]")
   if(!get(".aboutDialog").textContent.includes("9.0.0"))throw Error("manual check")
   get(".aboutDialog input").click()
   get(".aboutDialog button").click()
   await wait(".shortcutDialog:not(.aboutDialog)")
   if(localStorage.getItem("checkOnStartup")!=="off")throw Error("preference")
 `);
      assert.equal(checks, 1);
      if (process.platform === "darwin") {
        const menu = Menu.getApplicationMenu().items[0].submenu.items;
        menu.find((x) => x.label === "Проверить обновления…").click();
        await run('await wait(".aboutDialog[open]")');
        await new Promise((r) => setTimeout(r, 200));
        assert.equal(checks, 2);
      }
      console.log("About, preferences and manual checks passed");
      win.close();
    } catch (e) {
      console.error(e);
      app.exit(1);
    }
  }),
);
require("./main.cjs");
setTimeout(() => app.exit(2), 15000);
