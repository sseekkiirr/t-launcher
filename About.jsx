import React, { useEffect, useLayoutEffect, useRef, useState } from "react";
import { X, RefreshCw, Download } from "lucide-react";
const { call } = window.bridge;
const preference = "checkOnStartup";
const mb = (n) => (n / 1048576).toFixed(1) + " МБ";
export default function About({ request, close }) {
  const dialog = useRef(null);
  const [info, setInfo] = useState(null);
  const [automatic, enable] = useState(
    () => localStorage.getItem(preference) !== "off",
  );
  const [release, setRelease] = useState(null);
  const [busy, setBusy] = useState("");
  const [message, setMessage] = useState("");
  const [progress, setProgress] = useState(null);
  const [error, warn] = useState("");
  const running = useRef(false);
  async function check() {
    if (running.current) return;
    running.current = true;
    setBusy("Проверяем GitHub…");
    warn("");
    setMessage("");
    try {
      const latest = await call("checkUpdates");
      setRelease(latest);
      document.documentElement.toggleAttribute("data-update", latest.available);
    } catch (e) {
      setRelease(null);
      warn(
        "Не удалось проверить обновления. Проверьте подключение к GitHub и повторите попытку.",
      );
    } finally {
      setBusy("");
      running.current = false;
    }
  }
  async function install() {
    if (running.current) return;
    running.current = true;
    setBusy("Загрузка и проверка пакета…");
    warn("");
    setMessage("");
    try {
      const result = await call("installUpdate", release.version);
      setMessage(result?.message || "");
    } catch (e) {
      warn("Обновление не установлено. " + e.message.replace(/^.*Error: /, ""));
    } finally {
      setBusy("");
      setProgress(null);
      running.current = false;
    }
  }
  useEffect(() => {
    let cancelled = false;
    call("about").then((data) => {
      if (cancelled) return;
      setInfo(data);
      if (data.startup && automatic && !request) check();
    });
    const off = window.bridge.onUpdateProgress(setProgress);
    return () => {
      cancelled = true;
      off();
    };
  }, []);
  useLayoutEffect(() => {
    if (!request) return;
    const node = dialog.current;
    node.showModal();
    if (request.check) check();
    return () => node.close();
  }, [request]);
  if (!request) return null;
  return (
    <dialog
      ref={dialog}
      className="shortcutDialog aboutDialog"
      aria-label="О программе"
      onCancel={close}
    >
      <div className="row">
        <h2>О программе</h2>
        <span className="grow" />
        <button title="Закрыть" onClick={close}>
          <X />
        </button>
      </div>
      <div className="shortcutList">
        <h3>t-launcher</h3>
        {info && (
          <p className="appVersion">
            Версия {info.version} ·{" "}
            {
              { win32: "Windows", darwin: "macOS", linux: "Linux" }[
                info.platform
              ]
            }{" "}
            {info.arch}
          </p>
        )}
        <p>
          Менеджер команд для локальных и SSH-проектов со встроенным терминалом,
          двухпанельным проводником и очередью передач.
        </p>
        {info?.version === "0.1.3" && (
          <p>В пакете для Ubuntu исправлены права доступа к компоненту песочницы Chromium, из-за которых приложение могло не запускаться.</p>
        )}
        <h3>Обновления</h3>
        <label className="row">
          <input
            type="checkbox"
            checked={automatic}
            onChange={(e) => {
              enable(e.target.checked);
              localStorage.setItem(preference, e.target.checked ? "on" : "off");
            }}
          />
          Проверять при запуске приложения
        </label>
        <p role="status">
          {busy ||
            message ||
            (release?.available
              ? "Доступна версия " + release.version
              : release
                ? "Установлена актуальная версия."
                : "Стабильные версии публикуются на GitHub.")}
        </p>
        {progress && (
          <p>
            {mb(progress.bytes)}
            {progress.total > 0 ? " из " + mb(progress.total) : ""}
          </p>
        )}
        {error && (
          <p className="danger" role="alert">
            {error}
          </p>
        )}
        {release?.available && info?.packaged && (
          <button
            className="primary installUpdate"
            disabled={!!busy}
            onClick={install}
          >
            <Download />
            Обновить до {release.version}
          </button>
        )}
        <div className="row shortcutActions">
          <button onClick={() => call("releasePage")}>Релизы на GitHub</button>
          <span className="grow" />
          <button className="checkUpdates" disabled={!!busy} onClick={check}>
            <RefreshCw />
            Проверить обновления
          </button>
        </div>
      </div>
    </dialog>
  );
}
