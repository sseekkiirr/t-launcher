const { contextBridge, ipcRenderer } = require("electron");
contextBridge.exposeInMainWorld("bridge", {
  onMenu: (fn) => {
    const handler = (_, section) => fn(section);
    ipcRenderer.on("app-menu", handler);
    return () => ipcRenderer.removeListener("app-menu", handler);
  },
  onUpdateProgress: (fn) => {
    const handler = (_, data) => fn(data);
    ipcRenderer.on("update-progress", handler);
    return () => ipcRenderer.removeListener("update-progress", handler);
  },
  call: (...args) => ipcRenderer.invoke("call", ...args),
  queue: (fn) => ipcRenderer.on("queue-state", (_, data) => fn(data)),
  progress: (fn) => ipcRenderer.on("transfer-progress", (_, data) => fn(data)),
  output: (fn) => ipcRenderer.on("output", (_, ...args) => fn(...args)),
});
