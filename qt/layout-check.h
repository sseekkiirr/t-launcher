#pragma once

inline int ui::Workspace::checkLayout() {
    auto pump = [] {
        for (int i = 0; i < 5; ++i)
            QApplication::processEvents();
    };
    auto resizePanel = [&](QSplitter *split, int first) {
        int span = split->orientation() == Qt::Horizontal ? split->width() : split->height();
        split->setSizes({first, span - split->handleWidth() - first});
        pump();
    };
    auto rename = [&](QTabWidget *tabs, int index, QString name, bool accept = true) {
        QTimer::singleShot(0, [=] {
            if (auto dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
                dialog->setTextValue(name);
                dialog->done(accept ? QDialog::Accepted : QDialog::Rejected);
            }
        });
        tabs->tabBarDoubleClicked(index);
    };
    pump();
    auto testTabs = terminals.value(active);
    auto page = static_cast<QStackedWidget *>(testTabs->currentWidget());
    auto terminal = dynamic_cast<Terminal *>(page->currentWidget());
    if (!terminal)
        return 123;
    auto controls = testTabs->cornerWidget()->findChildren<QPushButton *>();
    auto key = testTabs->cornerWidget()->findChild<QPushButton *>("insertSudo");
    if (!key || !key->isHidden())
        return 124;
    controls.removeOne(key);
    for (QString name : {"openLeft", "openRight"}) {
        auto open = testTabs->cornerWidget()->findChild<QPushButton *>(name);
        if (!open || open->icon().isNull())
            return 149;
        controls.removeOne(open);
        open->click();
        int i = name == "openLeft" ? 0 : 1;
        auto view = explorers.value(active)->view();
        if (!view["panels"].toArray().at(i)["local"].toBool() || (i && !view["two"].toBool()))
            return 150;
    }
    QMessageBox question(QMessageBox::Question, "SSH", "Закрыть SSH-сеанс в этой вкладке?",
                          QMessageBox::Yes | QMessageBox::No, this);
    question.show();
    pump();
    auto buttons = question.findChild<QDialogButtonBox *>();
    if (auto shot = qEnvironmentVariable("TL_DIALOG_SCREENSHOT"); !shot.isEmpty())
        question.grab().save(shot);
    if (question.icon() != QMessageBox::NoIcon || !buttons || !buttons->centerButtons() ||
        question.button(QMessageBox::Yes)->x() >= question.button(QMessageBox::No)->x() ||
        question.button(QMessageBox::Yes)->property("tone") != "positive" ||
        question.button(QMessageBox::No)->property("tone") != "negative")
        return 156;
    question.close();
    QMenu menu(this);
    menu.setObjectName("fileMenu");
    QTemporaryDir sample;
    QFile source(sample.filePath("example.php"));
    if (!sample.isValid() || !source.open(QIODevice::WriteOnly))
        return 161;
    source.close();
    openWith(menu, source.fileName());
    menu.addAction(icon("Trash2", "#ff99bd"), "Удалить");
    auto choices = menu.actions().first()->menu();
    choices->aboutToShow();
    if (choices->actions().size() < 3 || choices->actions().last()->text() != "Другое приложение…")
        return 157;
    auto items = choices->actions();
    if (!items[1]->isSeparator() || !items[items.size() - 2]->isSeparator())
        return 159;
    for (auto action : items)
        if (!action->isSeparator() && (!action->isIconVisibleInMenu() || action->icon().isNull()))
            return 160;
    if (auto shot = qEnvironmentVariable("TL_MENU_SCREENSHOT"); !shot.isEmpty()) {
        menu.resize(menu.sizeHint());
        menu.setActiveAction(menu.actions().first());
        menu.grab().save(shot + ".parent.png");
        choices->resize(choices->sizeHint());
        choices->setActiveAction(items.first());
        choices->grab().save(shot);
    }
    bool buttonsFit = false;
    QTimer::singleShot(0, this, [&] {
        auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog)
            return;
        auto actions = dialog->findChildren<QPushButton *>();
        for (auto action : actions)
            action->show();
        dialog->layout()->activate();
        pump();
        buttonsFit = actions.size() == 4;
        for (auto action : actions)
            buttonsFit &= action->width() >= action->fontMetrics().horizontalAdvance(action->text()) + 30;
        if (auto shot = qEnvironmentVariable("TL_ABOUT_SHOT"); !shot.isEmpty())
            dialog->grab().save(shot);
        dialog->reject();
    });
    about(this);
    if (!buttonsFit)
        return 167;
    descriptionButton->click();
    auto description = pages->currentWidget();
    description->findChild<QPushButton *>("addDescription")->click();
    auto editor = description->findChild<QPlainTextEdit *>();
    if (editor->isReadOnly())
        return 151;
    auto preview = description->findChild<QTextEdit *>("markdownView");
    auto toolbar = description->findChild<QToolBar *>("markdownTools");
    editor->setPlainText("one");
    editor->selectAll();
    toolbar->actions().first()->trigger();
    if (editor->toPlainText() != "**one**" || !preview->isVisible() ||
        preview->toPlainText() != "one" || preview->document()->begin().begin().fragment().charFormat().fontWeight() < QFont::Bold)
        return 153;
    pump();
    if (editor->width() < 60 || preview->width() < 60)
        return 158;
    auto divider = toolbar->findChild<QAction *>("insertDivider");
    auto checkDivider = [&](QString source, int position, QString expected) {
        editor->setPlainText(source);
        auto cursor = editor->textCursor();
        cursor.setPosition(position);
        editor->setTextCursor(cursor);
        divider->trigger();
        if (editor->toPlainText() != expected)
            return false;
        int rules = 0;
        for (auto block = preview->document()->begin(); block.isValid(); block = block.next()) {
            if (block.blockFormat().headingLevel())
                return false;
            if (block.blockFormat().hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth))
                ++rules;
        }
        editor->undo();
        return rules == 1 && editor->toPlainText() == source;
    };
    if (!divider || !checkDivider("", 0, "***") || !checkDivider("ab", 0, "***\nab") ||
        !checkDivider("ab", 1, "a\n***\nb") || !checkDivider("ab", 2, "ab\n***") ||
        !checkDivider("a\n\nb", 2, "a\n***\nb") ||
        !checkDivider("a\n\n\n\nb", 3, "a\n\n***\n\nb"))
        return 166;
    editor->setPlainText("[Документация](https://example.org/docs) и https://example.org/test");
    auto browser = description->findChild<QTextBrowser *>("markdownView");
    if (!browser || browser->openLinks() || browser->extraSelections().size() != 2 ||
        MarkdownView::webLink(QUrl("file:///example")) || MarkdownView::webLink(QUrl("ssh://example.org")))
        return 168;
    pump();
    const auto firstLink = browser->extraSelections().first();
    auto point = browser->cursorRect(browser->document()->find("Доку")).center();
    if (browser->anchorAt(point) != "https://example.org/docs" ||
        browser->extraSelections().last().format.anchorHref() != "https://example.org/test")
        return 169;
    QMouseEvent hover(QEvent::MouseMove, point, browser->viewport()->mapToGlobal(point),
                      Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(browser->viewport(), &hover);
    if (!browser->extraSelections().first().format.fontUnderline() ||
        browser->viewport()->toolTip() != firstLink.format.anchorHref())
        return 170;
    if (auto shot = qEnvironmentVariable("TL_LINK_SHOT"); !shot.isEmpty())
        browser->grab().save(shot);
    const QString breaks = "\none\ntwo\n\nthree\n\n\nfour\n";
    editor->setPlainText(breaks);
    if (preview->toPlainText() != breaks) {
        qWarning() << preview->toPlainText();
        return 162;
    }
    editor->setPlainText("| A | B |\n| --- | --- |\n| 1 | 2 |");
    if (!preview->document()->find("A").currentTable())
        return 163;
    const QString note = "# Описание проекта\nСборка и запуск\nЛокальное окружение\n\n"
                         "## Подготовка\n- Установить зависимости\n- Проверить настройки\n"
                         "- Запустить **сервер**\n\n> Используйте тестовый профиль.\n\n"
                         "```sh\necho hello\n\necho done\n```";
    editor->setPlainText(note);
    pump();
    const auto rendered = preview->toPlainText();
    if (!preview->document()->find("Установить").currentList() ||
        !rendered.contains("echo hello\n\necho done")) {
        qWarning() << rendered;
        return 165;
    }
    if (auto shot = qEnvironmentVariable("TL_MD_SHOT"); !shot.isEmpty())
        description->grab().save(shot + ".edit.png");
    description->findChild<QPushButton *>("saveDescription")->click();
    if (!editor->isReadOnly() || str(current(), "description") != note || preview->toPlainText() != rendered)
        return 152;
    pump();
    if (auto shot = qEnvironmentVariable("TL_MD_SHOT"); !shot.isEmpty())
        description->grab().save(shot + ".png");
    if (editor->isVisible() || !preview->isVisible() || toolbar->isVisible())
        return 154;
    if (fileSymbol("a.PDF").cacheKey() != fileSymbol("b.pdf").cacheKey() ||
        fileSymbol("a.PDF").cacheKey() == fileSymbol("a.unknown").cacheKey() ||
        fileSymbol("README.md").cacheKey() == fileSymbol("doc.md").cacheKey())
        return 155;
    showFiles(false);
    pump();
    if (controls.size() != 3)
        return 124;
    auto body = terminal->contentsRect();
    auto start = body.topLeft();
    QFontMetricsF font(terminal->terminalFont);
    if (start.x() < 8 || start.y() < 6 || terminal->cw < font.horizontalAdvance('M') ||
        terminal->ch < font.height() || terminal->cols != body.width() / terminal->cw ||
        terminal->rows != body.height() / terminal->ch ||
        terminal->index(start + QPoint(terminal->cw, terminal->ch)) != terminal->cols + 1 ||
        terminal->index({0, 0}) != 0)
        return 125;
    auto initial = size();
    auto initialHeight = sessions->height();
    for (bool full : {false, true}) {
        if (full) {
            controls[2]->click();
            pump();
        }
        auto grid = QSize(terminal->cols, terminal->rows);
        controls[1]->click();
        pump();
        for (auto windowSize : {initial, initial - QSize(80, 60), initial}) {
            resize(windowSize);
            pump();
            if (terminal->isVisible() || mode != "small" || !testTabs->tabBar()->isVisible() ||
                !vertical->widget(0)->isVisible() || sessions->height() >= 80 ||
                sessions->geometry().bottom() != vertical->contentsRect().bottom() ||
                vertical->widget(0)->height() + vertical->handleWidth() + sessions->height() != vertical->height() ||
                grid != QSize(terminal->cols, terminal->rows))
                return 126;
        }
        controls[1]->click();
        pump();
        if (!terminal->isVisible() || sessions->height() != initialHeight)
            return 127;
    }
    auto first = active;
    auto project = current();
    project["rememberLayout"] = true;
    put(projects, project);
    setGroups("projects", {Obj{{"group", "Servers"}, {"groupId", "servers"}, {"groupColor", "#de4254"}}});
    projects.append(Obj{{"group", "Servers"}, {"groupId", "servers"},
                        {"id", "other"}, {"name", "Other"}, {"host", "example.invalid"},
                        {"qtTabs", Arr{Obj{{"local", false}, {"name", "SSH 3"}},
                                       Obj{{"local", false}, {"name", "SSH 3"}}}}});
    setGroups("cards", {Obj{{"group", "First"}, {"groupId", "a"}, {"pid", first}},
                        Obj{{"group", "Other"}, {"groupId", "b"}, {"pid", "other"}}});
    refresh();
    pump();
    resizePanel(outer, 252);
    resizePanel(horizontal, 284);
    auto tabs = terminals[first];
    addTab(tabs);
    addTab(tabs);
    tabs->tabCloseRequested(1);
    addTab(tabs);
    if (tabs->tabText(2) != "Терминал 2" || tabs->tabText(1) != "Терминал 3")
        return 80;
    rename(tabs, 2, "Build");
    rename(tabs, 2, "", false);
    if (tabs->tabText(2) != "Build")
        return 81;
    tabs->tabBar()->moveTab(2, 0);
    resizePanel(vertical, vertical->height() - vertical->handleWidth() - 332);
    auto height = sessions->height();
    if (height != 332)
        return 82;
    for (QString action : {"collapse", "expand"}) {
        int before = vertical->widget(0)->height();
        invoke(action);
        pump();
        if (action == "collapse" && (sessions->height() >= 80 ||
            vertical->widget(0)->height() <= before || !tabs->tabBar()->isVisible() ||
            tabs->currentWidget()->isVisible()))
            return 97;
        invoke(action);
        pump();
        if (sessions->height() != height || !tabs->currentWidget()->isVisible())
            return 83;
    }
    toggleGroups->click();
    invoke("collapse");
    pump();
    activate("other");
    pump();
    auto other = terminals["other"];
    auto status = dynamic_cast<ConnectionButton *>(side->itemWidget(side->currentItem(), 1));
    if (!status || status->icon().isNull() || !status->isVisible())
        return 160;
    if (!side->viewport()->rect().contains(status->geometry()))
        return 163;
    if (auto shot = qEnvironmentVariable("TL_SHOT"); !shot.isEmpty()) {
        status->setAttribute(Qt::WA_UnderMouse, true);
        QPoint center = status->rect().center();
        QMouseEvent move(QEvent::MouseMove, center, status->mapToGlobal(center),
                         Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(status, &move);
        side->grab().save(shot + ".ssh.png");
        status->setAttribute(Qt::WA_UnderMouse, false);
    }
    auto pending = other->currentWidget();
    pending->setProperty("pending", true);
    updateStatus(other);
    if (!status->icon().isNull())
        return 161;
    status->click();
    if (pending->property("pending").toBool() || status->icon().isNull())
        return 162;
    if (other->tabText(0) != "SSH 3" || other->tabText(1) != "SSH 1" ||
        groups->isHidden() || outer->sizes().first() != 252)
        return 84;
    addTab(other);
    if (other->tabText(2) != "SSH 2")
        return 85;
    rename(other, 2, "Remote");
    other->tabCloseRequested(0);
    other->tabCloseRequested(0);
    if (other->tabText(0) != "Remote")
        return 86;
    rename(other, 0, "  ");
    if (other->tabText(0) != "SSH 1")
        return 87;
    resizePanel(horizontal, 216);
    resizePanel(vertical, vertical->height() - vertical->handleWidth() - 311);
    invoke("expand");
    pump();
    activate(first);
    pump();
    if (!groups->isHidden() || mode != "small" || sessions->height() >= 130)
        return 88;
    toggleGroups->click();
    pump();
    if (groups->width() != 284)
        return 89;
    toggleGroups->click();
    activate("other");
    pump();
    auto expandButton = other->cornerWidget()->findChild<QPushButton *>("expandTerminal");
    auto showsIcon = [expandButton](QString key) {
        return expandButton && expandButton->icon().pixmap(17).toImage() == icon(key).pixmap(17).toImage();
    };
    if (mode != "full" || !showsIcon("Minimize2"))
        return 90;
    invoke("expand");
    pump();
    if (groups->width() != 216 || sessions->height() != 311 || !showsIcon("Maximize2"))
        return 91;
    activate(first);
    pump();
    remember();
    save();
    service->shutdown();
    Workspace restored(QFileInfo(file).absolutePath(), true);
    restored.show();
    pump();
    auto saved = restored.terminals[first];
    if (!saved || saved->currentIndex() != 0 || saved->tabText(0) != "Build" ||
        restored.mode != "small" || !restored.groups->isHidden())
        return 92;
    rename(saved, 0, "");
    if (saved->tabText(0) != "Терминал 2" || saved->tabText(2) != "Терминал 3")
        return 93;
    restored.toggleGroups->click();
    restored.invoke("collapse");
    pump();
    if (restored.groups->width() != 284 || restored.sessions->height() != height)
        return 94;
    restored.activate("other");
    pump();
    if (restored.groups->isHidden() || restored.groups->width() != 216 ||
        restored.outer->sizes().first() != 252 || restored.sessions->height() != 260)
        return 95;
    restored.activate(first);
    pump();
    if (restored.sessions->height() != height)
        return 96;
    restored.remember();
    restored.save();
    restored.service->shutdown();
    Workspace normal(QFileInfo(file).absolutePath(), true);
    normal.show();
    pump();
    if (normal.sessions->height() != height || normal.groups->width() != 284)
        return 97;
    normal.projects.append(Obj{{"id", "legacy"}, {"name", "Legacy"}, {"host", "example.invalid"},
                              {"qtTabs", Arr{Obj{{"local", false}, {"name", "Build"}},
                                             Obj{{"local", false}, {"name", "SSH 1"}}}}});
    normal.search->setText("first query");
    normal.filters->button(1)->setChecked(true);
    normal.activate("legacy");
    auto legacy = normal.terminals["legacy"];
    rename(legacy, 0, "");
    if (legacy->tabText(0) != "SSH 2" || legacy->tabText(1) != "SSH 1")
        return 98;
    normal.search->setText("legacy query");
    normal.filters->button(2)->setChecked(true);
    normal.activate(first);
    if (normal.search->text() != "first query" || normal.filters->checkedId() != 1)
        return 164;
    normal.activate("legacy");
    if (normal.search->text() != "legacy query" || normal.filters->checkedId() != 2)
        return 165;
    return 0;
}
