#pragma once

inline int ui::Workspace::checkProjectChanges() {
    const Obj project{{"host", "example.invalid"}, {"port", 22}, {"key", "key"},
                      {"folder", "/remote"}, {"localFolder", "~"}, {"rememberLayout", true}};
    struct Change {
        QString field;
        QJsonValue value;
        bool connection, sessions, explorer, layout;
    };
    for (const auto &test : QList<Change>{
             {"name", "Renamed", false, false, false, false},
             {"port", "22", false, false, false, false},
             {"port", "2222", true, true, true, true},
             {"host", "other.invalid", true, true, true, true},
             {"key", "other-key", true, true, true, true},
             {"folder", "/other", false, true, true, true},
             {"localFolder", "/local", false, false, true, false},
             {"remoteLeft", true, false, false, true, false},
             {"rememberLayout", false, false, false, false, true}}) {
        auto edited = project;
        edited[test.field] = test.value;
        const ProjectChanges changes(project, edited, false);
        if (changes.connectionChanged != test.connection || changes.resetSessions != test.sessions ||
            changes.resetExplorer != test.explorer || changes.resetLayout != test.layout)
            return 176;
    }
    const ProjectChanges removed(project, project, true);
    if (!removed.resetSessions || !removed.resetExplorer || !removed.resetLayout)
        return 177;

    QTemporaryDir root;
    if (!root.isValid())
        return 178;
    Workspace window(root.path(), true);
    auto original = window.current();
    const auto key = str(original, "id");
    original["rememberLayout"] = true;
    put(window.projects, original);
    window.activate(key);
    window.showFiles(true);
    original = window.current();
    auto tabs = window.terminals.value(key);
    auto explorer = window.explorers.value(key);
    const auto projectsBefore = window.projects;
    const auto groupsBefore = window.definitions("projects");
    const auto profileBefore = readProfile(window.file);
    ItemEditor dialog(&window, true, false, original, {}, {}, key, groupsBefore, false);
    const Obj newGroup{{"groupId", "new-group"}, {"group", "New"}};
    bool seen = false;
    auto answer = QMessageBox::No;
    QTimer guard;
    connect(&guard, &QTimer::timeout, &window, [&] {
        if (auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            seen = true;
            if (auto button = box->button(answer))
                button->click();
            else
                box->reject();
        }
    });
    guard.start(10);
    auto edited = original;
    edited["folder"] = root.filePath("other");
    if (window.applyProject(original, edited, false, dialog.options, newGroup) || !seen ||
        window.projects != projectsBefore || window.definitions("projects") != groupsBefore ||
        window.terminals.value(key) != tabs || window.explorers.value(key) != explorer ||
        readProfile(window.file) != profileBefore)
        return 179;

    // An invalid token fails before any operating-system credential store is accessed.
    edited = original;
    edited["credentialId"] = "invalid-token";
    dialog.options.clear->setChecked(true);
    answer = QMessageBox::Ok;
    seen = false;
    if (window.applyProject(original, edited, false, dialog.options, newGroup) || !seen ||
        window.projects != projectsBefore || window.definitions("projects") != groupsBefore ||
        window.terminals.value(key) != tabs || window.explorers.value(key) != explorer ||
        readProfile(window.file) != profileBefore)
        return 180;
    dialog.options.clear->setChecked(false);
    guard.stop();

    edited = original;
    edited["localFolder"] = root.path();
    if (!window.applyProject(original, edited, false, dialog.options, {}) ||
        window.terminals.value(key) != tabs || window.explorers.value(key) == explorer ||
        window.current()["localFolder"] != root.path())
        return 181;
    int retries = 0;
    auto arm = [&](int delay) {
        auto page = static_cast<QStackedWidget *>(tabs->currentWidget());
        auto terminal = dynamic_cast<Terminal *>(page->currentWidget());
        if (!terminal)
            return false;
        page->setProperty("attempts", 2);
        page->setProperty("pending", true);
        session::scheduleReconnect(terminal, page, delay, [&] { ++retries; });
        return true;
    };
    if (!arm(0))
        return 184;
    QElapsedTimer retryTime;
    retryTime.start();
    while (!retries && retryTime.elapsed() < 1000)
        QApplication::processEvents();
    if (retries != 1 || tabs->currentWidget()->property("pending").toBool())
        return 185;
    if (!arm(1))
        return 186;
    window.toggleConnection();
    if (tabs->currentWidget()->property("pending").toBool() ||
        tabs->currentWidget()->property("attempts").toInt() != 0 || !arm(2))
        return 187;
    retryTime.restart();
    while (retryTime.elapsed() < 1200)
        QApplication::processEvents();
    if (retries != 1 || !tabs->currentWidget()->property("pending").toBool())
        return 191;
    original = window.current();
    original["autoReconnect"] = true;
    put(window.projects, original);
    if (!window.applyProject(original, original, false, dialog.options, {}) ||
        tabs->currentWidget()->property("pending").toBool() ||
        tabs->currentWidget()->property("attempts").toInt() != 0)
        return 188;
    retryTime.restart();
    while (retryTime.elapsed() < 1100)
        QApplication::processEvents();
    if (retries != 1 || !arm(1))
        return 192;
    tabs->tabCloseRequested(tabs->currentIndex());
    if (!arm(1))
        return 189;
    original = window.current();
    edited = original;
    edited["host"] = "changed.invalid";
    edited["autoConnect"] = false;
    edited["groupId"] = groupId(newGroup);
    edited["group"] = str(newGroup, "group");
    answer = QMessageBox::Yes;
    seen = false;
    guard.start(10);
    if (!window.applyProject(original, edited, false, dialog.options, newGroup) || !seen ||
        window.terminals.value(key) == tabs || window.current()["host"] != "changed.invalid" ||
        window.definitions("projects").last()["groupId"] != groupId(newGroup))
        return 183;
    guard.stop();
    retryTime.restart();
    while (retryTime.elapsed() < 1200)
        QApplication::processEvents();
    if (retries != 1)
        return 190;
    window.projects.append(Obj{{"id", "keep"}, {"name", "Keep"}, {"folder", root.path()}});
    window.cards = Arr{Obj{{"id", "owned"}, {"pid", key}}, Obj{{"id", "keep"}, {"pid", "keep"}}};
    window.setGroups("cards", Arr{Obj{{"groupId", "owned"}, {"pid", key}},
                                 Obj{{"groupId", "keep"}, {"pid", "keep"}}});
    window.descriptionViews.insert(key);
    window.descriptions.insert(key, new QWidget(&window));
    original = window.current();
    if (!window.applyProject(original, original, true, dialog.options, {}) ||
        !find(window.projects, key).isEmpty() || window.terminals.contains(key) ||
        window.explorers.contains(key) || window.descriptionViews.contains(key) ||
        window.descriptions.contains(key) || window.active != "keep" || window.cards.size() != 1 ||
        window.cards.first()["id"] != "keep" || window.definitions("cards").size() != 1 ||
        window.definitions("cards").first()["groupId"] != "keep")
        return 182;
    return 0;
}
