#pragma once

inline int ui::Workspace::checkSafety() {
    try {
        FileBridge duplicate(this, QFileInfo(file).absolutePath());
        return 174;
    } catch (const std::runtime_error &error) {
        if (!QString::fromUtf8(error.what()).contains(
                QString("PID: %1").arg(QCoreApplication::applicationPid())))
            return 175;
    }
    try {
        FileBridge invalid(this, file + "/missing");
        return 176;
    } catch (const std::runtime_error &error) {
        if (!QString::fromUtf8(error.what()).contains("Не удалось создать блокировку"))
            return 177;
    }
    const QByteArray url = "\033]7;file://host/my%20folder\033\\";
    const QByteArray raw = "\033]7;file://t-launcher/my #folder\007";
    for (const auto &message : {url, raw}) {
        for (int split = 0; split <= message.size(); ++split) {
            Osc7Directory directory;
            directory.feed(message.left(split));
            directory.feed(message.mid(split));
            if (directory.path != (message == url ? "/my folder" : "/my #folder"))
                return 167;
        }
    }
    Osc7Directory directory;
    directory.feed(raw + url + "\033]7;file://host/bad%00path\007");
    if (directory.path != "/my folder")
        return 168;
    const QByteArray prefix = "\033]7;file://host";
    const QByteArray oversized = prefix + "/" + QByteArray(16384, 'x');
    directory.feed(oversized + "\007");
    directory.feed(oversized);
    if (directory.path != "/my folder")
        return 169;
    directory.feed(raw);
    if (directory.path != "/my #folder")
        return 170;
    directory.feed(oversized.left(16384) + "\033");
    directory.feed("\\");
    if (directory.path.size() != 16384 - prefix.size())
        return 171;
    const auto rows = session::restoreTabs(Obj{{"host", "example.invalid"},
        {"qtTabs", Arr{"SSH 1", Obj{{"number", 1}, {"local", false}},
                       Obj{{"number", 1}, {"local", true}}}}});
    if (rows.size() != 3 || rows[0].local.isValid() || rows[0].name != "SSH 1" ||
        rows[0].number != 2 || rows[1].number != 1 || rows[2].number != 3)
        return 163;
    const QString key = "safety";
    projects.append(Obj{{"id", key}, {"name", "Test"}, {"host", "example.invalid"},
                        {"folder", "/remote-only"}, {"autoConnect", true},
                        {"qtIndex", 1},
                        {"qtTabs", Arr{Obj{{"name", "Server"}, {"local", false}}, "Legacy"}}});
    cards = Arr{Obj{{"id", "test"}, {"pid", key}, {"name", "Test"}, {"code", "echo test"}}};
    activate(key);
    auto changed = current();
    changed["port"] = "2222";
    if (service->sync(projects) || !service->sync(Arr{changed}) ||
        service->sync(Arr{changed}) || !service->sync({}) || !service->sync(projects))
        return 159;
    for (bool left : {false, true}) {
        auto fixture = current();
        fixture["remoteLeft"] = left;
        fixture["localFolder"] = "/local-only";
        Explorer explorer(service, fixture, {});
        auto panels = explorer.view()["panels"].toArray();
        if (panels.at(left ? 0 : 1)["local"].toBool() ||
            panels.at(left ? 0 : 1)["folder"] != "/remote-only" ||
            !panels.at(left ? 1 : 0)["local"].toBool() ||
            panels.at(left ? 1 : 0)["folder"] != "/local-only")
            return 157;
    }
    auto tabs = terminals[key];
    auto page = static_cast<QStackedWidget *>(tabs->currentWidget());
    if (page->property("local").isValid() || page->count() != 1 || !plug->isHidden())
        return 31;
    if (session::autoTarget(tabs) != -1 || !invalidCommand("echo\x1b[31m") ||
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
    if (session::autoTarget(tabs) != 0 || !localInRemoteProject(current(), page) ||
        localInRemoteProject(Obj{}, page) || localInRemoteProject(current(), tabs->widget(0)))
        return 42;
    auto remote = static_cast<QStackedWidget *>(tabs->widget(0));
    remote->setProperty("pending", true);
    if (session::autoTarget(tabs) != -1)
        return 43;
    remote->setProperty("pending", false);
    auto running = new QWidget;
    remote->addWidget(running);
    remote->setCurrentWidget(running);
    if (session::autoTarget(tabs) != -1)
        return 44;
    running->setProperty("closed", true);
    if (session::autoTarget(tabs) != 0)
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
    const auto common = id(), own = id();
    auto localProject = Obj{{"credentialId", own}};
    auto sshProject = Obj{{"host", "example.invalid"}, {"credentialId", own}};
    auto keyButton = tabs->cornerWidget()->findChild<QPushButton *>("insertSudo");
    if (!keyButton || !keyButton->isHidden() ||
        passwordKey(sshProject, false, common) != own ||
        !passwordKey(Obj{{"host", "example.invalid"}}, false, common).isEmpty())
        return 149;
#ifndef Q_OS_WIN
    if (passwordKey(localProject, false, common) != common ||
        passwordKey(Obj{}, false, common) != common ||
        passwordKey(sshProject, true, common) != common ||
        !passwordKey(sshProject, true, {}).isEmpty())
        return 150;
    db["localCredentialId"] = common;
    updatePasswordButton();
    QApplication::processEvents();
    if (auto shot = qEnvironmentVariable("TL_SHOT"); !shot.isEmpty())
        keyButton->parentWidget()->grab().save(shot + ".key.png");
    if (keyButton->isHidden())
        return 151;
    term->waiting = "test";
    updatePasswordButton();
    if (!keyButton->isHidden())
        return 154;
    term->waiting.clear();
    db.remove("localCredentialId");
    updatePasswordButton();
#endif
    issue("sudo id", true, {});
    if (input != "sudo id\r")
        return 155;
    input.clear();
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
    term->clearSelection();
    const QPointF bottom(30, term->contentsRect().bottom());
    const QPointF top(30, term->contentsRect().top());
    auto dragEvent = [&](QEvent::Type type, QPointF pos) {
        QMouseEvent event(type, pos, pos, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(term, &event);
    };
    auto scroll = [&](int delta) {
        QWheelEvent event(top, top, {}, QPoint(0, delta), Qt::LeftButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(term, &event);
    };
    dragEvent(QEvent::MouseButtonPress, bottom);
    const int origin = term->anchor;
    dragEvent(QEvent::MouseMove, top);
    if (!term->edgeTimer.isActive()) return 154;
    QMetaObject::invokeMethod(&term->edgeTimer, "timeout");
    if (term->offset != 1) return 155;
    scroll(120);
    const auto extended = term->selectedText();
    if (term->anchor != origin || extended.count('\n') != term->rows + 3) return 156;
    scroll(-120);
    if (term->offset != 1 || term->selectedText().count('\n') != term->rows) return 157;
    scroll(120);
    dragEvent(QEvent::MouseButtonRelease, top);
    scroll(-120);
    if (term->edgeTimer.isActive() || term->selectedText() != extended) return 158;
    term->offset = 0;
    term->clearSelection();
    session::setTabName(tabs, 1, "SSH 1");
    remember();
    const auto original = file;
    file = QFileInfo(file).absolutePath();
    QCloseEvent closing;
    if (!dialog(QMessageBox::Cancel, [&] { closeEvent(&closing); }) || closing.isAccepted() ||
        !service->sync({}) || !service->sync(projects))
        return 160;
    db["unknownField"] = "preserved";
    if (!dialog(QMessageBox::Retry, [&] {
            QTimer::singleShot(0, this, [&] { file = original; });
            save(true);
        }) || readProfile(original)["unknownField"] != "preserved")
        return 161;
    file = QFileInfo(original).absolutePath();
    if (!dialog(QMessageBox::Discard, [&] { close(); }) || !service->isStopping())
        return 162;
    // A second close must neither ask again nor free the profile before the worker exits.
    if (close() || !QFile::exists(QFileInfo(original).absolutePath() + "/transfers.lock"))
        return 172;
    QElapsedTimer closingTime;
    closingTime.start();
    while (isVisible() && closingTime.elapsed() < 5000)
        QApplication::processEvents();
    if (isVisible())
        return 173;
    file = original;
    Workspace restored(QFileInfo(file).absolutePath(), true);
    auto saved = restored.terminals.value(key);
    if (!saved || saved->count() != 2 || saved->currentIndex() != 1 ||
        saved->tabText(1) != "SSH 1" || !saved->widget(1)->property("local").toBool() ||
        !saved->widget(0)->property("local").isValid() || saved->widget(0)->property("local").toBool() ||
        !restored.plug->isHidden())
        return 39;
#ifndef Q_OS_WIN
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
        if (prompt.insertSecret("bad\n") || !prompt.insertSecret("good"))
            return 156;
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
    // A first failed login must not retry. A lost session gets at most three retries.
    if (session::handleSshExit(sshTerm, sshPage, true))
        return 164;
    sshTerm->connected.start();
    if (session::handleSshExit(sshTerm, sshPage, false))
        return 165;
    for (int delay : {3, 6, 12, 0}) {
        sshPage->setProperty("pending", false);
        if (session::handleSshExit(sshTerm, sshPage, true) != delay ||
            sshPage->property("pending").toBool() != (delay != 0))
            return 166;
    }
#endif
    return 0;
}
