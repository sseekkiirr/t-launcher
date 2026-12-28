#pragma once

inline int ui::Workspace::checkGroups() {
    if (const int result = checkProjectChanges())
        return result;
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
            // Let the warning's nested event loop finish before closing its parent.
            if (auto dialog = qobject_cast<QDialog *>(box->parentWidget()))
                QTimer::singleShot(0, dialog, &QDialog::reject);
        }
    });
    guard.start(20);
    for (int type : {0, 1, 2}) {
        ItemEditor dialog(this, type == 0, type == 2, Obj{{"id", "existing"}}, {}, active,
                          active, Arr{Obj{{"groupId", "existing-group"}, {"group", "Taken"},
                                          {"pid", active}}}, false);
        bool fieldsOk = false;
        QTimer::singleShot(0, &dialog, [&] {
            dialog.name->setText(type == 2 ? "Taken" : "Test");
            if (type == 0) {
                fieldsOk = dialog.host && dialog.path && !dialog.code &&
                           !dialog.findChild<QPushButton *>("danger")->isEnabled();
                dialog.options.connection->setCurrentIndex(1);
                dialog.host->setText("-invalid");
            } else if (type == 1) {
                fieldsOk = dialog.code && dialog.desc && !dialog.host;
                dialog.code->setPlainText("echo\x1b[31m");
            } else {
                fieldsOk = !dialog.host && !dialog.code && !dialog.createGroup;
            }
            dialog.findChild<QPushButton *>("primary")->click();
        });
        if (dialog.exec() || !fieldsOk || !warning ||
            !message.contains(type == 0 ? "хост" : type == 1 ? "управляющие" : "занято"))
            return 174;
        warning = false;
    }
    {
        ItemEditor dialog(this, false, false, {}, {}, active, active,
                          Arr{Obj{{"groupId", "shared"}, {"group", "Shared"}},
                              Obj{{"groupId", "own"}, {"group", "Own"}, {"pid", active}}}, true);
        bool selectorOk = false;
        QTimer::singleShot(0, &dialog, [&] {
            dialog.name->setText("Test");
            dialog.code->setPlainText("echo test");
            dialog.common->click();
            selectorOk = dialog.scope.isEmpty() && dialog.combo->findData("own") == -1 &&
                         dialog.combo->findData("shared") > 0;
            dialog.createGroup->click();
            dialog.newName->setText("Nested");
            dialog.findChild<QPushButton *>("primary")->click();
        });
        if (!dialog.exec() || !selectorOk || warning)
            return 175;
    }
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
        bool paletteOk = false;
        QTimer::singleShot(0, [&] {
            auto d = QApplication::activeModalWidget();
            auto dots = d->findChildren<QPushButton *>("colorPreset");
            auto custom = d->findChild<QPushButton *>("customColor");
            auto automatic = d->findChild<QPushButton *>("autoColor");
            if (dots.size() != 9 || !custom || !automatic) {
                d->close();
                return;
            }
            auto area = d->findChild<QScrollArea *>();
            auto save = d->findChild<QPushButton *>("primary");
            auto del = d->findChild<QPushButton *>("danger");
            if (auto shot = qEnvironmentVariable("TL_GROUP_SCREENSHOT"); !shot.isEmpty())
                d->grab().save(shot);
            paletteOk = area && area->horizontalScrollBar()->maximum() == 0 &&
                        save && del && save->x() < del->x() &&
                        save->y() - area->geometry().bottom() >= 11 &&
                        automatic->width() <= 60 && automatic->isChecked();
            for (int i = 1; i < dots.size(); ++i)
                paletteOk &= dots[i]->x() - dots[i-1]->geometry().right() >= 7;
            dots.first()->click();
            QTimer::singleShot(0, [] {
                if (auto picker = qobject_cast<QColorDialog *>(QApplication::activeModalWidget()))
                    picker->reject();
            });
            custom->click();
            paletteOk &= dots.first()->isChecked();
            automatic->click();
            QTimer::singleShot(0, [] {
                if (auto picker = qobject_cast<QColorDialog *>(QApplication::activeModalWidget())) {
                    picker->setCurrentColor(QColor("#37c495"));
                    picker->accept();
                }
            });
            custom->click();
            paletteOk &= custom->isChecked();
            d->findChild<QLineEdit *>("itemName")->setText("Renamed");
            d->findChild<QPushButton *>("primary")->click();
        });
        edit(kind, a, {}, true);
        if (!paletteOk || definitions(kind).first()["groupColor"] != "#37c495")
            return 120;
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
    // The indent, title and counter must share the same selected-row background.
    for (auto tree : {side, groups}) {
        auto view = tree->viewport();
        QRect row = tree->visualItemRect(tree->currentItem());
        if (!row.isValid())
            return 121;
        auto pixels = view->grab(QRect(0, row.top(), view->width(), row.height())).toImage();
        auto fill = pixels.pixelColor(3, 4);
        if (fill == QColor("#12141a") || fill != pixels.pixelColor(pixels.width() / 2, 4) ||
            fill != pixels.pixelColor(pixels.width() - 4, 4))
            return 122;
    }
    // Deliberately insert a parent project after its nested child in storage.
    auto nestedId = active;
    auto rootId = str(projects.first().toObject(), "id");
    projects.append(Obj{{"id", "parent"}, {"name", "Parent"}, {"folder", "~"},
                        {"group", "Renamed"}, {"groupId", "a"}});
    db["fold-a"] = true;
    refresh();
    auto order = orderedProjects();
    if (order.size() != 3 || order.at(0)["id"] != rootId || order.at(1)["id"] != "parent" ||
        order.at(2)["name"] != "Renamed › Nested › Created")
        return 66;
    filters->button(1)->click();
    search->setText("Created");
    auto chosenGroup = selected;
    auto opened = str(cards.first().toObject(), "id");
    expanded = opened;
    invoke("nextProject");
    if (active != rootId || !search->text().isEmpty() || filters->checkedId() != 1)
        return 67;
    filters->button(2)->click();
    search->setText("Separate");
    invoke("nextProject");
    if (active != "parent")
        return 68;
    invoke("nextProject");
    auto shown = scroll->widget()->findChild<QFrame *>("card");
    if (active != nestedId || search->text() != "Created" || filters->checkedId() != 1 ||
        selected != chosenGroup || expanded != opened || !shown || !shown->property("large").toBool())
        return 69;
    invoke("previousProject");
    invoke("previousProject");
    if (active != rootId || search->text() != "Separate" || filters->checkedId() != 2)
        return 70;
    invoke("previousProject");
    if (active != nestedId)
        return 71;
    search->clear();
    expanded.clear();
    projects.removeLast();
    refresh();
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
    filters->button(1)->click();
    if (scroll->widget()->layout()->contentsMargins().left() != 12)
        return 146;
    toggleGroups->click();
    if (scroll->widget()->layout()->contentsMargins().left() != 0)
        return 147;
    toggleGroups->click();
    if (scroll->widget()->layout()->contentsMargins().left() != 12)
        return 148;
    filters->button(2)->click();
    groups->itemClicked(groups->topLevelItem(1), 0);
    if (selected != ungrouped || scroll->widget()->findChildren<QFrame *>("card").size() != 1)
        return 58;
    search->setText("Created");
    filters->button(1)->click();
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
    auto hasColor = [](QTextBlock block, QString token, int role) {
        int index = block.text().indexOf(token);
        for (const auto &span : block.layout()->formats())
            if (index >= span.start && index < span.start + span.length)
                return span.format.foreground().color() == QColor(ink[role]);
        return false;
    };
    QPlainTextEdit editor;
    editor.setPlainText(R"bash(#!/bin/bash
for arg in "$@"; do
  OUT="$(git log --format="%s" | head -n 2)" # current
  echo "start
$HOME \$literal # text" '${literal}'
  cat <<'END'
$HOME # literal
END
  printf '%s' "${OUT:-$(pwd)}"
done)bash");
    auto doc = editor.document();
    ShellHighlight highlight(doc);
    auto line = [&](int n) { return doc->findBlockByNumber(n); };
    if (!hasColor(line(0), "#!", 8) || !hasColor(line(1), "for", 5) ||
        !hasColor(line(1), "arg", 6) || !hasColor(line(1), "$@", 6) ||
        !hasColor(line(2), "OUT", 6) || !hasColor(line(2), "git", 2) ||
        !hasColor(line(2), "--format", 3) || !hasColor(line(2), "head", 2) ||
        !hasColor(line(2), "2", 7) || !hasColor(line(2), "# current", 8))
        return 72;
    if (!hasColor(line(4), "$HOME", 6) || !hasColor(line(4), "$literal", 4) ||
        !hasColor(line(4), "# text", 4) || !hasColor(line(4), "${literal}", 4) ||
        !hasColor(line(6), "$HOME", 4) || !hasColor(line(8), "pwd", 2) ||
        !hasColor(line(9), "done", 5))
        return 73;
    editor.setPlainText("echo \"open\n# tail");
    highlight.rehighlight();
    if (!hasColor(line(1), "# tail", 4))
        return 74;
    QTextCursor editLine(line(0));
    editLine.movePosition(QTextCursor::EndOfBlock);
    editLine.insertText("\"");
    if (!hasColor(line(1), "# tail", 8))
        return 75;
    QString compact = "# note\ngit status --short";
    QTextDocument preview(QString(compact).replace('\n', ' '));
    ShellHighlight mini(&preview, compact);
    if (!hasColor(preview.firstBlock(), "git", 2) || !hasColor(preview.firstBlock(), "--short", 3))
        return 76;
    auto savedInk = ink;
    for (auto theme : palettes("syntax")) {
        ink = colors("syntax", theme.toObject()["id"].toString(), "colors");
        mini.rehighlight();
        if (!hasColor(preview.firstBlock(), "# note", 8) ||
            !hasColor(preview.firstBlock(), "git", 2) ||
            !hasColor(preview.firstBlock(), "--short", 3))
            return 77;
    }
    ink = savedInk;
    editor.setPlainText("echo test");
    highlight.rehighlight();
    QTextCursor tail(doc);
    tail.movePosition(QTextCursor::End);
    tail.insertText("\n" + QString(32768, 'x'));
    if (!hasColor(line(0), "echo", 1))
        return 78;
    tail.setPosition(9, QTextCursor::KeepAnchor);
    tail.removeSelectedText();
    if (!hasColor(line(0), "echo", 2))
        return 79;
    return warning ? 60 : 0;
}
