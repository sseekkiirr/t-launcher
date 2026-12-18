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
    auto first = active;
    auto project = current();
    project["rememberLayout"] = true;
    put(projects, project);
    projects.append(Obj{{"id", "other"}, {"name", "Other"}, {"host", "example.invalid"},
                        {"qtTabs", Arr{Obj{{"local", false}, {"name", "SSH 3"}},
                                       Obj{{"local", false}, {"name", "SSH 3"}}}}});
    setGroups("cards", {Obj{{"group", "Shared"}, {"groupId", "shared"}}});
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
    if (mode != "full")
        return 90;
    invoke("expand");
    pump();
    if (groups->width() != 216 || sessions->height() != 311)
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
    normal.activate("legacy");
    auto legacy = normal.terminals["legacy"];
    rename(legacy, 0, "");
    if (legacy->tabText(0) != "SSH 2" || legacy->tabText(1) != "SSH 1")
        return 98;
    return 0;
}
