#pragma once
#include "widgets.h"
#include "ssh-errors.h"

namespace ui::session {
#ifdef Q_OS_MACOS
inline const QString checkPrompt = QStringLiteral("TL-READY>");
#endif
inline QString shellQuote(QString input) { return "'" + input.replace("'", "'\\''") + "'"; }
inline QString shellDirectory(QString folder) {
    if (folder.isEmpty() || folder == "~")
        return "\"$HOME\"";
    if (folder.startsWith("~/"))
        return "\"$HOME\"/" + shellQuote(folder.mid(2));
    return shellQuote(folder);
}

inline Terminal *start(QWidget *parent, const Obj &p, QWidget *page, const QString &host) {
    auto folder = page->property("folder").toString();
    if (folder.isEmpty())
        folder = page->property("local").toBool() && !str(p, "host").isEmpty()
                     ? str(p, "localFolder") : str(p, "folder");
    QStringList args;
    QString marker;
    if (host.isEmpty()) {
        if (folder.isEmpty() || folder == "~")
            folder = QDir::homePath();
        if (folder.startsWith("~/"))
            folder = QDir::homePath() + folder.mid(1);
        if (!QDir(folder).exists()) {
            QMessageBox::warning(parent, "Терминал", "Не найдена папка " + folder);
            return nullptr;
        }
#ifdef Q_OS_WIN
        args = {"powershell.exe", "-NoLogo", "-NoExit", "-Command",
                "$global:tlPrompt = $function:prompt; function global:prompt { "
                "if ($pwd.Provider.Name -eq 'FileSystem') { "
                "[Console]::Write(([char]27).ToString() + ']7;' + ([uri]$pwd.Path).AbsoluteUri + [char]7) }; "
                "& $global:tlPrompt }"};
#else
#ifdef Q_OS_MACOS
        // The packaged UI check must not depend on the user's login scripts.
        if (QCoreApplication::arguments().value(1) == "--ui-check")
            args = {"/usr/bin/env", "PS1=" + checkPrompt, "PROMPT_COMMAND=",
                    "/bin/bash", "--noprofile", "--norc", "-i"};
        else
#endif
            args = {qEnvironmentVariable("SHELL", "/bin/sh"), "-l"};
#endif
    } else {
        if (!host.contains(QRegularExpression("\\A(?!-)[a-zA-Z0-9_.@:-]+\\z")))
            return nullptr;
        args = {"ssh", "-tt", "-o", "ConnectTimeout=15", "-o", "ServerAliveInterval=20"};
        auto port = p["port"].toVariant().toString();
        if (!port.isEmpty())
            args << "-p" << port;
        auto key = str(p, "key");
        if (!key.isEmpty())
            args << "-i" << key;
        args << "--" << host;
        marker = "777;" + id();
        QString command = "cd -- " + shellDirectory(folder) + " || exit 72; ";
        // Preserve any existing prompt hook. Bash runs this before each prompt.
        command += "if [ -z \"$PROMPT_COMMAND\" ]; then export PROMPT_COMMAND=" +
                   shellQuote("printf '\\033]7;file://t-launcher%s\\007' \"$PWD\"") + "; fi; ";
        args << (command + "printf '\\033]" + marker +
                 "\\007' && exec \"${SHELL:-/bin/sh}\" -i");
        folder.clear();
    }
    auto terminal = new Terminal(args, folder);
    terminal->directory.path = host.isEmpty() ? folder : page->property("folder").toString();
    if (terminal->directory.path.isEmpty())
        terminal->directory.path = str(p, "folder");
    terminal->applyTheme(str(p, "terminalTheme"));
    terminal->waiting = marker.toUtf8();
    return terminal;
}

inline bool cancelReconnect(QWidget *page) {
    const bool pending = page->property("pending").toBool();
    for (auto timer : page->findChildren<QTimer *>("sshReconnect")) {
        timer->stop();
        timer->deleteLater();
    }
    page->setProperty("pending", false);
    page->setProperty("attempts", 0);
    return pending;
}

inline void scheduleReconnect(Terminal *terminal, QWidget *page, int delay,
                              std::function<void()> retry) {
    auto timer = new QTimer(terminal);
    timer->setObjectName("sshReconnect");
    timer->setSingleShot(true);
    QObject::connect(timer, &QTimer::timeout, timer, [=] {
        timer->deleteLater();
        if (!page->property("pending").toBool())
            return;
        page->setProperty("pending", false);
        retry();
    });
    timer->start(delay * 1000);
}

inline int handleSshExit(Terminal *terminal, QWidget *page, bool enabled) {
    bool lost = terminal->connected.isValid();
    auto status = terminal->exitCode();
    if (lost && status != 255) {
        terminal->message("[SSH завершён]");
        return 0;
    }
    if (!lost && status == 72) {
        terminal->message("[Не удалось открыть рабочую папку. Проверьте путь и права доступа.]");
        return 0;
    }
    auto diagnosis = lost ? ssh::Diagnosis{"Связь прервана. Проверьте сеть и VPN.", true}
                          : ssh::diagnose(QString::fromUtf8(terminal->received));
    if (diagnosis.hint.isEmpty())
        diagnosis.hint = "Не удалось открыть сеанс. Проверьте сообщение SSH выше.";
    terminal->message(QString("[SSH · код %1 · %2]").arg(status).arg(diagnosis.hint));
    int attempts = page->property("attempts").toInt();
    if (lost && terminal->connected.elapsed() >= 30000)
        attempts = 0;
    if (!enabled || attempts >= 3 || status != 255 || !diagnosis.network || (!lost && !attempts))
        return 0;
    int delay = 3 << attempts;
    page->setProperty("attempts", attempts + 1);
    page->setProperty("pending", true);
    terminal->message(QString("[Переподключение через %1 с · %2/3]").arg(delay).arg(attempts + 1));
    return delay;
}
} // namespace ui::session
