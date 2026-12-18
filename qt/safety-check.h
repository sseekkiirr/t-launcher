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
            auto button = box->button(answer);
            seen = button && button->icon().isNull() &&
                   (answer != QMessageBox::Cancel || button->text() == "Отмена") &&
                   (answer != QMessageBox::Yes || button->text() == "Да");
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
    // Follow the actual card click through project settings, cancelling before any keyring read.
    auto localProject = project;
    localProject["host"] = "";
    localProject["credentialId"] = id();
    localProject["useSudo"] = true;
    put(projects, localProject);
    auto originalCards = cards;
    auto sample = cards.first().toObject();
    sample["code"] = "sudo /usr/bin/id -un";
    cards = Arr{sample};
    render();
    if (!dialog(QMessageBox::Cancel, [&] { click(scroll->widget(), "Выполнить"); }) ||
        !input.isEmpty() || term->sudoProcess)
        return 149;
#ifndef Q_OS_WIN
    sample["code"] = "example-client connect";
    sample["validateSudo"] = true;
    cards = Arr{sample};
    render();
    if (!dialog(QMessageBox::Cancel, [&] { click(scroll->widget(), "Выполнить"); }) ||
        !input.isEmpty() || term->sudoProcess)
        return 150;
    sample["validateSudo"] = false;
    cards = Arr{sample};
    render();
    if (dialog(QMessageBox::Cancel, [&] { click(scroll->widget(), "Выполнить"); }) ||
        input != "example-client connect\r")
        return 151;
    input.clear();
#endif
    cards = originalCards;
    put(projects, project);
    render();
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
    for (int i = 0; i < term->rows + 4; ++i)
        term->message("copy-test");
    term->offset = 2;
    term->anchor = 0;
    term->end = 8;
    auto selection = term->selectedText();
    for (int keyCode : {Qt::Key_Control, Qt::Key_Shift}) {
        QKeyEvent press(QEvent::KeyPress, keyCode, Qt::ControlModifier);
        QApplication::sendEvent(term, &press);
    }
    QPointF point(30, 20);
    QMouseEvent right(QEvent::MouseButtonPress, point, point, Qt::RightButton,
                      Qt::RightButton, Qt::NoModifier);
    QApplication::sendEvent(term, &right);
    if (selection.isEmpty() || term->offset != 2 || term->selectedText() != selection)
        return 152;
#if defined(TL_CHECK) && defined(Q_OS_LINUX)
    QKeyEvent copy(QEvent::KeyPress, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
    QApplication::sendEvent(term, &copy);
    if (QApplication::clipboard()->text() != selection || term->offset != 2)
        return 153;
#endif
    term->offset = 0;
    term->anchor = -1;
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
    // Simulate split prompts and failed authentication without touching sudo or a keyring.
    for (int scenario = 0; scenario < 3; ++scenario) {
        auto proc = new QProcess(term);
        int reads = 0;
        bool received = false;
        watchSudo(term, proc, "test-prompt", [&](QProcess *, PasswordReady send) {
            ++reads;
            send("sample-test-value");
        });
        connect(proc, &QProcess::readyReadStandardOutput, proc, [&] { received = true; });
        QString script = "printf test- >&2; sleep 0.05; printf prompt >&2; "
                         "read -r value || exit 1; [ \"$value\" = sample-test-value ] || exit 2; echo received; ";
        if (scenario == 1)
            script += "printf test-prompt >&2; exec sleep 10";
        if (scenario == 2)
            script += "exec sleep 10";
        proc->start("/bin/sh", {"-c", script});
        QElapsedTimer wait;
        wait.start();
        bool cancelled = false;
        while (term->sudoProcess && wait.elapsed() < 3000) {
            QApplication::processEvents();
            if (scenario == 2 && received && !cancelled) {
                QKeyEvent event(QEvent::KeyPress, Qt::Key_C, Qt::ControlModifier);
                QApplication::sendEvent(term, &event);
                cancelled = true;
            }
        }
        if (term->sudoProcess || reads != 1 || !received || !input.isEmpty() ||
            term->text().contains("sample-test-value"))
            return 51 + scenario;
    }
    // A nested prompt must never send keystrokes back to the interactive shell.
    {
        auto proc = new QProcess(term);
        if (!privateSudoSession(proc, term))
            return 154;
        watchSudo(term, proc, "unused-marker", [](QProcess *, PasswordReady) {});
        proc->start("/bin/sh", {"-c", "exec </dev/tty 2>/dev/tty; stty -echo; "
                                     "echo TTY-READY >&2; read -r value; "
                                     "test \"$value\" = test123 && echo TTY-ACCEPTED"});
        QElapsedTimer wait;
        wait.start();
        bool sent = false;
        while (term->sudoProcess && wait.elapsed() < 4000) {
            QApplication::processEvents();
            if (!sent && term->text().contains("TTY-READY")) {
                sent = true;
                QKeyEvent key(QEvent::KeyPress, Qt::Key_T, Qt::NoModifier, "test");
                QApplication::sendEvent(term, &key);
                term->pasteCommand("123", false);
                QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                QApplication::sendEvent(term, &enter);
            }
        }
        if (!sent || term->sudoProcess || !term->text().contains("TTY-ACCEPTED") ||
            term->text().contains("test123") || !input.isEmpty())
            return 155;
    }
    // Exercise a manual retry with terminal echo disabled, without using a real account.
    {
        Terminal prompt({"/bin/sh", "-c",
                         "stty -echo || exit 1; echo READY; read -r first; "
                         "echo RETRY; read -r second; stty echo; "
                         "[ \"$first:$second\" = bad:good ] && echo ACCEPTED; "
                         "read -r next; echo \"NEXT-$next\""});
        auto waitFor = [&](QString text) {
            QElapsedTimer timeout;
            timeout.start();
            while (!prompt.text().contains(text) && timeout.elapsed() < 3000)
                QApplication::processEvents();
            return prompt.text().contains(text);
        };
        auto enter = [&](QString text) {
            for (auto ch : text) {
                QKeyEvent key(QEvent::KeyPress, ch.toUpper().unicode(), Qt::NoModifier, QString(ch));
                QApplication::sendEvent(&prompt, &key);
            }
            QKeyEvent key(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(&prompt, &key);
        };
        if (!waitFor("READY"))
            return 54;
        enter("bad");
        if (!waitFor("RETRY"))
            return 55;
        enter("good");
        if (!waitFor("ACCEPTED") || prompt.text().contains("good"))
            return 56;
        enter("test");
        if (!waitFor("NEXT-test"))
            return 57;
    }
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
