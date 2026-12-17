#pragma once

inline int ui::Workspace::checkSafety() {
    const QString key = "safety";
    projects.append(Obj{{"id", key}, {"name", "Test"}, {"host", "example.invalid"},
                        {"folder", "/remote-only"}, {"autoConnect", true},
                        {"qtIndex", 1},
                        {"qtTabs", Arr{Obj{{"name", "Server"}, {"local", false}}, "Legacy"}}});
    cards = Arr{Obj{{"id", "test"}, {"pid", key}, {"name", "Test"}, {"code", "echo test"}}};
    activate(key);
    auto tabs = terminals[key];
    auto page = static_cast<QStackedWidget *>(tabs->currentWidget());
    if (page->property("local").isValid() || page->count() != 1 || !plug->isHidden())
        return 31;
    if (autoTarget(tabs) != -1 || !invalidCommand("echo\x1b[31m") ||
        invalidCommand("echo first\necho second\t"))
        return 40;
    if (!ssh::diagnose("Operation timed out").hint.contains("VPN") ||
        !ssh::diagnose("Could not resolve hostname").hint.contains("DNS") ||
        !ssh::diagnose("Connection refused").hint.contains("порт") ||
        !ssh::diagnose("subsystem request failed").hint.contains("SFTP") ||
        ssh::diagnose("Permission denied").network ||
        ssh::diagnose("REMOTE HOST IDENTIFICATION HAS CHANGED! Connection closed").network ||
        !ssh::diagnose("Broken pipe").network)
        return 41;
    auto click = [](QWidget *root, QString name) {
        for (auto b : root->findChildren<QPushButton *>())
            if (b->accessibleName() == name && b->isVisible()) {
                b->click();
                return true;
            }
        return false;
    };
    if (!click(page, "Открыть локально"))
        return 32;
    auto term = dynamic_cast<Terminal *>(page->currentWidget());
    if (!term || !page->property("local").toBool())
        return 33;
    if (autoTarget(tabs) != 0 || !localInRemoteProject(current(), page) ||
        localInRemoteProject(Obj{}, page) || localInRemoteProject(current(), tabs->widget(0)))
        return 42;
    auto remote = static_cast<QStackedWidget *>(tabs->widget(0));
    remote->setProperty("pending", true);
    if (autoTarget(tabs) != -1)
        return 43;
    remote->setProperty("pending", false);
    auto running = new QWidget;
    remote->addWidget(running);
    remote->setCurrentWidget(running);
    if (autoTarget(tabs) != -1)
        return 44;
    running->setProperty("closed", true);
    if (autoTarget(tabs) != 0)
        return 45;
    delete running;
    // Keep the profile offline when reopening a known local tab alongside an SSH tab.
    auto project = current();
    project["autoConnect"] = false;
    put(projects, project);
    // Inspect input bytes without delivering test commands to the shell.
    term->timer.stop();
    auto &input = term->pty.pending;
    input.clear();
    auto dialog = [&](QMessageBox::StandardButton answer, auto action) {
        bool seen = false;
        QTimer timer;
        connect(&timer, &QTimer::timeout, [&] {
            auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box)
                return;
            seen = box->button(answer) != nullptr;
            if (seen)
                box->button(answer)->click();
            else
                box->reject();
        });
        timer.start(10);
        action();
        return seen;
    };
    for (QString name : {"Вставить", "Выполнить"})
        if (!dialog(QMessageBox::Ok, [&] { click(scroll->widget(), name); }) || !input.isEmpty())
            return 34;
    issue("echo test", true, {});
    if (input != "echo test\r")
        return 35;
    input.clear();
    QString lines = "echo first\necho second";
    auto run = [&] { issue(lines, true, {}); };
    if (!dialog(QMessageBox::Cancel, run) || !input.isEmpty() ||
        !dialog(QMessageBox::Ok, [&] { issue(lines, false, {}); }) || !input.isEmpty() ||
        !dialog(QMessageBox::Ok, [&] { issue("echo\ttest", true, {}); }) || !input.isEmpty())
        return 36;
    if (!dialog(QMessageBox::Yes, run) || input != "echo first\recho second\r")
        return 37;
    input.clear();
    term->message("\033[?2004h");
    if (dialog(QMessageBox::Ok, [&] { issue(lines, false, {}); }) ||
        input != "\033[200~echo first\necho second\033[201~")
        return 38;
    input.clear();
    setTabName(tabs, 1, "SSH 1");
    remember();
    save();
    service->shutdown();
    Workspace restored(QFileInfo(file).absolutePath(), true);
    auto saved = restored.terminals.value(key);
    if (!saved || saved->count() != 2 || saved->currentIndex() != 1 ||
        saved->tabText(1) != "SSH 1" || !saved->widget(1)->property("local").toBool() ||
        !saved->widget(0)->property("local").isValid() || saved->widget(0)->property("local").toBool() ||
        !restored.plug->isHidden())
        return 39;
#ifndef Q_OS_WIN
    // Exercise actual PTY launch with an offline stand-in for OpenSSH.
    QTemporaryDir bin;
    if (!bin.isValid())
        return 46;
    QFile fake(bin.filePath("ssh"));
    if (!fake.open(QFile::WriteOnly))
        return 47;
    fake.write("#!/bin/sh\necho started >> \"$0.log\"\necho 'Connection refused' >&2\nexit 255\n");
    fake.close();
    if (!fake.setPermissions(QFileDevice::ReadOwner | QFileDevice::ExeOwner))
        return 48;
    auto path = qgetenv("PATH");
    qputenv("PATH", bin.path().toUtf8());
    project["autoConnect"] = true;
    put(restored.projects, project);
    restored.activate(key, true);
    restored.addTab(saved);
    restored.activate(key);
    qputenv("PATH", path);
    auto sshPage = static_cast<QStackedWidget *>(saved->widget(0));
    auto sshTerm = dynamic_cast<Terminal *>(sshPage->currentWidget());
    if (!sshTerm || saved->currentIndex() != 2 ||
        static_cast<QStackedWidget *>(saved->widget(2))->count() != 1)
        return 49;
    QElapsedTimer timeout;
    timeout.start();
    while (!sshTerm->property("closed").toBool() && timeout.elapsed() < 3000)
        QApplication::processEvents();
    QFile log(fake.fileName() + ".log");
    if (!log.open(QFile::ReadOnly) || log.readAll() != "started\n" ||
        !sshTerm->text().contains("отклонил"))
        return 50;
#endif
    return 0;
}
