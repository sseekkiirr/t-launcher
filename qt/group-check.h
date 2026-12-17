#pragma once

inline int ui::Workspace::checkGroups() {
    // Interact with actual dialogs on an isolated profile. Unexpected warnings fail the test.
    auto fill = [](QString title, QString newGroup = {}, bool cancel = false) {
        QTimer::singleShot(0, [=] {
            auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!d)
                return;
            d->findChild<QLineEdit *>("itemName")->setText(title);
            if (auto code = d->findChild<QPlainTextEdit *>("shell"))
                code->setPlainText("echo test");
            if (!newGroup.isEmpty()) {
                for (auto box : d->findChildren<QCheckBox *>())
                    if (box->text() == "Создать новую группу")
                        box->click();
                d->findChild<QLineEdit *>("newGroupName")->setText(newGroup);
            }
            if (cancel)
                d->reject();
            else
                d->findChild<QPushButton *>("primary")->click();
        });
    };
    bool warning = false;
    bool confirm = false;
    QString message;
    auto erase = [&](QString kind, Obj folder) {
        QTimer::singleShot(0, [] {
            auto d = QApplication::activeModalWidget();
            if (d)
                d->findChild<QPushButton *>("danger")->click();
        });
        edit(kind, folder, {}, true);
    };
    QTimer guard;
    connect(&guard, &QTimer::timeout, this, [&] {
        if (auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            message = box->text();
            if (confirm && box->button(QMessageBox::Yes)) {
                box->button(QMessageBox::Yes)->click();
                return;
            }
            warning = true;
            box->reject();
            if (auto dialog = qobject_cast<QDialog *>(box->parentWidget()))
                dialog->reject();
        }
    });
    guard.start(20);
    cards = {};
    for (QString kind : {"projects", "cards"}) {
        QString scope = kind == "projects" ? QString() : active;
        auto folder = [&](QString key, QString name, QString parent = {}) {
            return Obj{{"groupId", key}, {"group", name}, {"parent", parent}, {"pid", scope}};
        };
        auto a = folder("a", "A");
        setGroups(kind, {a, folder("b", "B"), folder("c", "B", "a")});
        if (removalConflict(kind, a) != "B" || !groupNameTaken(kind, scope, "", "B") ||
            groupNameTaken(kind, scope, "b", "B"))
            return 51;
        erase(kind, a);
        if (!warning || !message.contains("«B»") || definitions(kind).size() != 3)
            return 61;
        warning = false;
        fill("Renamed");
        edit(kind, a, {}, true);
        if (warning || definitions(kind).first()["group"].toString() != "Renamed" ||
            definitions(kind).first()["groupId"].toString() != "a")
            return 52;
        fill("Discard", "Cancelled", true);
        edit(kind, {}, "a");
        if (definitions(kind).size() != 3)
            return 53;
        fill("Created", "Nested");
        edit(kind, {}, "a");
        auto group = definitions(kind).last().toObject();
        auto item = (kind == "projects" ? projects : cards).last().toObject();
        if (warning || str(group, "parent") != "a" || str(group, "group") != "Nested" ||
            groupId(item) != groupId(group) || str(group, "pid") != scope)
            return 54;
        if (kind == "cards" && (!groups->currentItem() ||
            groups->currentItem()->data(0, Qt::UserRole).toString() != groupId(group)))
            return 65;
    }
    filters->button(2)->click();
    if (!selected.isEmpty() || !groups->isHidden())
        return 55;
    fill("Shared");
    edit("cards", {}, {}, true);
    auto shared = definitions("cards").last().toObject();
    if (!str(shared, "pid").isEmpty() || selected != groupId(shared))
        return 56;
    fill("Loose");
    edit("cards");
    if (!str(cards.last().toObject(), "pid").isEmpty() || groups->topLevelItemCount() != 3 ||
        groups->topLevelItem(1)->text(1) != "1")
        return 57;
    filters->button(0)->click();
    groups->itemClicked(groups->topLevelItem(1), 0);
    if (selected != ungrouped || scroll->widget()->findChildren<QFrame *>("card").size() != 1)
        return 58;
    search->setText("Created");
    if (groups->topLevelItem(1)->text(1) != "0" || groups->topLevelItem(0)->text(1) != "1")
        return 59;
    search->clear();
    for (QString kind : {"projects", "cards"}) {
        auto before = kind == "projects" ? projects : cards;
        auto parent = group(kind, "a");
        auto nested = definitions(kind).at(3).toObject();
        fill("Unique");
        edit(kind, group(kind, "c"), {}, true);
        confirm = true;
        erase(kind, parent);
        if (!group(kind, "a").isEmpty() || !str(group(kind, "c"), "parent").isEmpty() ||
            !str(group(kind, groupId(nested)), "parent").isEmpty())
            return 62;
        erase(kind, nested);
        confirm = false;
        auto after = kind == "projects" ? projects : cards;
        if (after.size() != before.size() || !groupId(after.at(kind == "projects" ? 1 : 0).toObject()).isEmpty())
            return 63;
    }
    remember();
    save();
    service->shutdown();
    Workspace reopened(QFileInfo(file).absolutePath(), true);
    for (QString kind : {"projects", "cards"})
        if (reopened.definitions(kind) != definitions(kind))
            return 64;
    return warning ? 60 : 0;
}
