#pragma once

inline int ui::Workspace::check() {
    auto pump = [] {
        for (int i = 0; i < 10; i++)
            QApplication::processEvents();
    };
    pump();
    if (!terminals.contains(active) || !scroll->widget())
        return 1;
    auto t = terminals[active];
    auto page = static_cast<QStackedWidget *>(t->currentWidget());
    auto terminal = dynamic_cast<Terminal *>(page->currentWidget());
    if (!terminal)
        return 11;
    terminal->history.append(QList<VTermScreenCell>{VTermScreenCell{}});
    auto blank=terminal->bufferCell(terminal->history.size()-1,terminal->cols-1);
    terminal->history.removeLast();
    if (!VTERM_COLOR_IS_DEFAULT_FG(&blank.fg) || !VTERM_COLOR_IS_DEFAULT_BG(&blank.bg))
        return 90;
    VTermColor fg, bg;
    vterm_state_get_default_colors(vterm_obtain_state(terminal->vt),&fg,&bg);
    if (terminal->color(bg)!=terminal->bgDefault || bg.rgb.red!=terminal->bgDefault.red() ||
        bg.rgb.green!=terminal->bgDefault.green() || bg.rgb.blue!=terminal->bgDefault.blue())
        return 91;
    auto waitForTerminal = [&](const QString &marker) {
        QElapsedTimer wait;
        wait.start();
        while (wait.elapsed() < 6000) {
            QApplication::processEvents();
            if (terminal->text().contains(marker))
                return true;
            if (terminal->property("closed").toBool())
                break;
            QThread::msleep(15);
        }
        qWarning() << "--ui-check: missing terminal marker" << marker
                   << "after" << wait.elapsed() << "ms, closed:" << terminal->property("closed").toBool();
        return false;
    };
#ifdef Q_OS_MACOS
    if (!waitForTerminal(session::checkPrompt))
        return 182;
#endif
#ifdef Q_OS_WIN
    issue("Write-Output ('TL-UI-' + '73429')", true, active);
#else
    issue("echo TL-UI-''73429", true, active);
#endif
    if (!waitForTerminal("TL-UI-73429"))
        return 12;
    auto release = [](QString prefix) {
        QString name = prefix + "99.0.0-" + nativeSuffix();
        auto url = "https://github.com/sseekkiirr/t-launcher/releases/download/v99.0.0/" + name;
        Arr assets{Obj{{"name",name},{"browser_download_url",url},{"size",3},
            {"digest","sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}}};
        return nativeRelease({Obj{{"tag_name", "v99.0.0"}, {"assets", assets}}});
    };
    if (!release("t-launcher-").url.isEmpty() || release("t-launcher-qt-").version != "99.0.0")
        return 33;
#ifdef Q_OS_MACOS
    if (macInstallProblem("/tmp/AppTranslocation/id/d/t-launcher.app").isEmpty() ||
        !macInstallProblem(QDir::tempPath() + "/t-launcher.app").isEmpty())
        return 143;
#endif
    bool russianButtons = false;
    QTimer::singleShot(0, this, [&] {
        auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box)
            return;
        russianButtons = box->buttons().size() == 2 && box->defaultButton() &&
                         box->defaultButton()->text() == "Отмена";
        for (auto b : box->buttons())
            if (b->text() == "Установить и перезапустить") {
                b->click();
                return;
            }
        box->reject();
    });
    if (!confirmUpdate(this, "Проверка обновления") || !russianButtons)
        return 144;
    auto package=release("t-launcher-qt-");
    auto digest=QCryptographicHash::hash("abc",QCryptographicHash::Sha256);
    if(!package.verified(3,digest)||package.verified(4,digest)||package.verified(3,QByteArray(32,0))||
       downloadSite(QUrl("https://github.com.invalid/test"))||downloadSite(QUrl("http://github.com/test")))return 34;
    const QByteArray locks = "1: POSIX  ADVISORY  WRITE 77610 08:0a:12345 0 EOF\n"
                             "2: -> POSIX ADVISORY WRITE 99 08:0a:999 0 EOF\n";
    if (!hasPackageLock(locks, 8, 10, 12345) || hasPackageLock(locks, 8, 10, 999) ||
        hasPackageLock(locks, 8, 11, 12345) || hasPackageLock({}, 8, 10, 12345))
        return 164;
    const auto fileName = package.package.fileName();
    const auto line = digest.toHex() + "  " + fileName.toUtf8() + "\n";
    if (packageHash(line, fileName) != digest || !packageHash(line + line, fileName).isEmpty() ||
        !packageHash(line, fileName + ".other").isEmpty() ||
        !packageHash("z" + line.mid(1), fileName).isEmpty())
        return 145;
    auto shotSettings = qEnvironmentVariable("TL_SHOT");
    bool checked = false;
    QTimer::singleShot(0, this, [&] {
        auto dialog = dynamic_cast<Preferences *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto combo = dialog->findChild<QComboBox *>("syntaxTheme");
        auto capture = dynamic_cast<Capture *>(dialog->findChild<QPushButton *>("newTab"));
        auto tree = dialog->findChild<QTreeWidget *>("settingsTree");
        if (combo && capture && tree && tree->topLevelItemCount() >= 2) {
            auto first = tree->topLevelItem(0);
            tree->setCurrentItem(first->child(0));
            if (!combo->isVisible()) { dialog->reject(); return; }
            tree->setCurrentItem(tree->topLevelItem(tree->topLevelItemCount() - 1));
            if (!capture->isVisible()) { dialog->reject(); return; }
            tree->setCurrentItem(first);
            combo->setCurrentIndex(combo->findData("paper"));
            auto swatches = dialog->findChildren<QPushButton *>("swatch");
            if (swatches.size() > 1)
                swatches[1]->click();
            checked = syntax == "paper" && accent == "#62dbc8" &&
                      !capture->assign(QKeySequence("Ctrl+C")) &&
                      !capture->assign(QKeySequence("Ctrl+1")) &&
                      capture->assign(QKeySequence("F8"));
            if (!shotSettings.isEmpty())
                dialog->grab().save(shotSettings + ".settings.png");
        }
        dialog->accept();
    });
    preferences();
    if (!checked || str(keys, "newTab") != "F8" || syntax != "paper")
        return 21;
    if (!t->cornerWidget()->findChildren<QPushButton *>().first()->toolTip().contains(
            native("F8")))
        return 27;
    invoke("expand");
    invoke("showExplorer");
    if (exploring.value(active) || mode != "full")
        return 28;
    invoke("expand");
    invoke("projects");
    invoke("projects");
    invoke("newTab");
    if (t->count() != 2)
        return 29;
    invoke("previousTab");
    if (t->currentIndex() != 0)
        return 30;
    invoke("nextTab");
    invoke("closeTab");
    if (t->count() != 1)
        return 31;
    QTimer::singleShot(0, this, [&] {
        auto d = static_cast<QDialog *>(QApplication::activeModalWidget());
        d->findChild<QComboBox *>("syntaxTheme")->setCurrentIndex(2);
        d->reject();
    });
    preferences();
    if (syntax != "paper")
        return 22;
    QTimer::singleShot(0, this, [&] {
        auto d = static_cast<QDialog *>(QApplication::activeModalWidget());
        auto combo = d->findChild<QComboBox *>("terminalTheme");
        combo->setCurrentIndex(combo->findData("forest"));
        if (!shotSettings.isEmpty())
            d->grab().save(shotSettings + ".project.png");
        d->accept();
    });
    edit("projects", current());
    if (t != terminals.value(active) ||
        terminal->property("terminalTheme").toString() != "forest" ||
        !terminal->text().contains("TL-UI-73429"))
        return 23;
    if (palettes("syntax").size() != 5 || palettes("terminal").size() != 6)
        return 24;
    QPlainTextEdit editor;
    editor.setPlainText("git status --short && echo \"$HOME\" # note");
    ShellHighlight high(editor.document());
    if (editor.document()->firstBlock().layout()->formats().size() < 6)
        return 25;
    addTab(t, "Test");
    t->tabBar()->moveTab(1, 0);
    if (t->tabText(0) != "Test")
        return 2;
    auto session = t->currentWidget();
    auto original = active;
    projects.append(Obj{{"id", "two"}, {"name", "Other"}, {"folder", "~"}});
    auto bindingsForTest = keys;
    bindingsForTest["project:two"] = "F9";
    db["shortcuts"] = bindingsForTest;
    bindKeys();
    invoke("project:two");
    if (terminals[active] == t || str(keys, "project:two") != "F9")
        return 6;
    invoke("previousProject");
    if (active != original)
        return 32;
    if (t->currentWidget() != session)
        return 7;
    auto uid = id();
    setGroups(
        "cards",
        Arr{Obj{
            {"group", "Build"}, {"groupId", uid}, {"groupColor", "#a5dc83"}, {"pid", active}}});
    auto item = cards.first().toObject();
    item["color"] = "#ff99bd";
    item["comment"] = "line one\nline two";
    item["groupId"] = uid;
    item["group"] = "Build";
    item["code"] =
        QString("cd /home/sekir/docker/") + QString(400, 'x') + "\nline2\nline3\nline4";
    item["desc"] =
        QString("Проверить рабочую папку и подготовить окружение перед запуском команды");
    cards[0] = item;
    auto second = cards.at(1).toObject();
    second.remove("desc");
    second["name"] = "Показать содержимое рабочей папки проекта";
    cards[1] = second;
    refresh();
    pump();
    auto first = scroll->widget()->findChild<QFrame *>("card");
    if (!first || first->findChild<QLabel *>("commandComment") || first->property("tint").toString() != "#ff99bd")
        return 3;
    auto rowCards = scroll->widget()->findChildren<QFrame *>("card");
    if (columns > 1 && (first->height() != rowCards[1]->height() ||
                        first->findChild<QFrame *>("code")->y() !=
                            rowCards[1]->findChild<QFrame *>("code")->y()))
        return 13;
    auto shot = qEnvironmentVariable("TL_SHOT");
    if (!shot.isEmpty())
        grab().save(shot + ".compact.png");
    int before = first->height();
    expanded = str(item, "id");
    render();
    pump();
    first = scroll->widget()->findChild<QFrame *>("card");
    auto comment = first->findChild<QLabel *>("commandComment");
    if (!comment || comment->text() != str(item, "comment"))
        return 153;
    if (first->height() <= before || scroll->horizontalScrollBar()->maximum())
        return 4;
    if (auto shot = qEnvironmentVariable("TL_SHOT"); !shot.isEmpty())
        grab().save(shot);
    dragKind = "cards";
    dragType = "item";
    dragged = str(item, "id");
    moveItem("", "", false);
    if (!groupId(find(cards, dragged)).isEmpty())
        return 8;
    moveItem("", uid, false);
    if (str(find(cards, dragged), "color") != "#ff99bd" || groupId(find(cards, dragged)) != uid)
        return 9;
    remember();
    save();
    if (current()["qtTabs"].toArray().at(0).toObject()["name"].toString() != "Test")
        return 5;
    // Exercise real Qt panes and the same private worker used in packaged builds.
    auto root = QFileInfo(file).absolutePath();
    QDir dir(root);
    dir.mkpath("left/nested");
    dir.mkpath("right");
    QFile source(root + "/left/nested/sample.txt");
    if (!source.open(QFile::WriteOnly) || source.write("sample") != 6)
        return 14;
    source.close();
    auto fixture = current();
    fixture["rememberLayout"] = true;
    fixture["folder"] = root + "/left";
    put(projects, fixture);
    showFiles(true);
    auto browser = explorers[active];
    if (browser->view()["two"].toBool())
        return 36;
    dualButton->click();
    if (!browser->view()["two"].toBool())
        return 37;
    browser->load(1, root + "/right");
    auto until = [&](auto ready) {
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < 10000) {
            QApplication::processEvents();
            if (ready())
                return true;
            QThread::msleep(15);
        }
        return false;
    };
    auto lists = browser->findChildren<QTreeWidget *>();
    if (lists.size() != 2)
        return 15;
    FileList *left = nullptr, *right = nullptr;
    if (!until([&] {
            for (auto list : lists) {
                auto pane = static_cast<FileList *>(list);
                if (pane->directory.endsWith("/left"))
                    left = pane;
                if (pane->directory.endsWith("/right"))
                    right = pane;
            }
            return left && right && left->findItems("nested", Qt::MatchExactly).size() == 1 &&
                   left->topLevelItem(0)->data(0, Qt::UserRole).toJsonObject()["up"].toBool();
        }))
        return 16;
    auto nested = left->findItems("nested", Qt::MatchExactly).first();
    right->copy(true, {nested->data(0, Qt::UserRole).toJsonObject()}, right->directory);
    if (!until([&] {
            return right->findItems("nested", Qt::MatchExactly).size() == 1 &&
                   QFile::exists(root + "/right/nested/sample.txt");
        }))
        return 17;
    if (!shot.isEmpty())
        grab().save(shot + ".files.png");
    browser->openPath(left->directory, true);
    if (t->count() != 3 || !t->currentWidget()->property("local").toBool())
        return 18;
    t->setCurrentIndex(0);
    remember();
    save();
    service->shutdown();
    Workspace reopened(QFileInfo(file).absolutePath(), true);
    if (str(reopened.keys, "newTab") != "F8" || accent != "#62dbc8" || syntax != "paper" ||
        str(reopened.current(), "terminalTheme") != "forest")
        return 26;
    if (!reopened.exploring.value(active) || !reopened.explorers.contains(active) ||
        !reopened.explorers[active]->view()["two"].toBool())
        return 19;
    if (reopened.active != active || reopened.terminals[active]->currentWidget() == nullptr ||
        reopened.terminals[active]->tabText(reopened.terminals[active]->currentIndex()) !=
            "Test")
        return 10;
    return 0;
}
