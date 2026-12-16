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
      win.close();
    } catch (e) {
      console.error(e);
      app.exit(1);
    }
  });
});
require("./main.cjs");
setTimeout(() => app.exit(2), 20000);
