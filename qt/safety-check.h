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
    tabs->setTabText(1, "SSH 1");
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
    return 0;
}
