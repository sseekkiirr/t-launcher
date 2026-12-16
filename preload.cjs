const { contextBridge, ipcRenderer } = require("electron");
contextBridge.exposeInMainWorld("bridge", {
  call: (...args) => ipcRenderer.invoke("call", ...args),
  queue: (fn) => ipcRenderer.on("queue-state", (_, data) => fn(data)),
  progress: (fn) => ipcRenderer.on("transfer-progress", (_, data) => fn(data)),
  output: (fn) => ipcRenderer.on("output", (_, ...args) => fn(...args)),
});
