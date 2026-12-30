#pragma once

inline int ui::Workspace::checkTransferView() {
    auto project = current();
    project["folder"] = QFileInfo(file).absolutePath();
    project["rememberLayout"] = true;
    QFile fixture(QDir(str(project, "folder")).filePath("sample.txt"));
    if (!fixture.open(QIODevice::NewOnly | QIODevice::WriteOnly) || fixture.write("hello") != 5)
        return 138;
    fixture.close();
    put(projects, project);
    showFiles(true);
    auto browser = explorers[active];
    auto split = browser->findChild<QSplitter *>();
    auto queueSettings = contextBar->findChild<QPushButton *>("queueSettings");
    if (!queueSettings || !queueSettings->isHidden() || dualButton->isHidden())
        return 175;
    if (contextBar->isHidden() || dualButton->isChecked() || !split || browser->view()["two"].toBool() || !split->widget(1)->isHidden())
        return 101;
    dualButton->click();
    showFiles(false);
    if (!contextBar->isHidden())
        return 151;
    showFiles(true);
    if (split->widget(1)->isHidden() || !browser->view()["two"].toBool())
        return 102;
    auto list = findChild<QTreeWidget *>("transferList");
    if (!list)
        return 103;
    auto wait = [](auto condition, int timeout = 2000) {
        QElapsedTimer timer;
        timer.start();
        do {
            QApplication::processEvents();
            if (condition())
                return true;
            QThread::msleep(15);
        } while (timer.elapsed() < timeout);
        return false;
    };
    auto panel = split->widget(0);
    auto files = panel->findChild<QTreeWidget *>();
    auto hidden = panel->findChild<QPushButton *>("showHidden");
    auto kind = panel->findChild<QComboBox *>();
    auto filter = panel->findChild<QLineEdit *>("nameFilter");
    if (!files || !hidden || !kind || !filter ||
        !wait([&] { return !static_cast<FileList *>(files)->directory.isEmpty(); }))
        return 115;
    auto sort = files->header();
    auto rightSort = split->widget(1)->findChild<QTreeWidget *>()->header();
    if (sort->count() != 5 || rightSort->count() != 5)
        return 128;
    auto rows = files->findItems("sample.txt", Qt::MatchExactly);
    QFileInfo info(fixture);
    if (rows.size() != 1 || rows.first()->text(1) != "TXT" || !rows.first()->text(2).startsWith("5") ||
        rows.first()->text(3) != info.lastModified().toString("dd.MM.yyyy HH:mm") ||
        (info.birthTime().isValid() && rows.first()->text(4) != info.birthTime().toString("dd.MM.yyyy HH:mm")))
        return 139;
    if (auto capture = qEnvironmentVariable("TL_SHOT"); !capture.isEmpty()) {
        auto toggle = dualButton;
        QApplication::processEvents();
        browser->grab().save(capture + ".both.png");
        toggle->click();
        QApplication::processEvents();
        browser->grab().save(capture + ".single.png");
        toggle->click();
        QApplication::processEvents();
    }
    files->setColumnWidth(0, 237);
    files->setColumnWidth(2, 109);
    browser->refresh();
    if (!wait([&] { return !files->findItems("sample.txt", Qt::MatchExactly).isEmpty(); }))
        return 180;
    QApplication::processEvents();
    if (files->columnWidth(0) != 237 || files->columnWidth(2) != 109)
        return 181;
    files->clear();
    auto add = [&](QString name, int size, int time) {
        return new FileRow(files, Obj{{"name", name}, {"dir", false}, {"size", size},
                                      {"modified", time}, {"created", 30 - time}});
    };
    auto a = add("A.txt", 5, 10);
    auto b = add("B.log", 2, 20);
    auto folder = new FileRow(files, Obj{{"name", "Demo"}, {"dir", true}});
    if (folder->text(1) != "Папка" || folder->text(4) != "—")
        return 140;
    a->setSelected(true);
    for (int col : {1, 0, 3, 2, 4}) {
        sort->setSortIndicator(col, Qt::AscendingOrder);
        auto first = col == 1 || col == 2 || col == 4 ? b : a;
        if (files->topLevelItem(0) != folder || files->topLevelItem(1) != first)
            return 129;
        sort->setSortIndicator(col, Qt::DescendingOrder);
        if (files->topLevelItem(0) != folder || files->topLevelItem(2) != first ||
            !a->isSelected() || rightSort->sortIndicatorSection() != 0)
            return 130;
    }
    auto dot = add(".demo.txt", 0, 10);
    dot->setSelected(true);
    filter->setText("DEMO");
    if (!dot->isHidden() || dot->isSelected() || folder->isHidden())
        return 116;
    hidden->setChecked(true);
    kind->setCurrentIndex(1);
    if (dot->isHidden() || !folder->isHidden() || split->widget(1)->findChild<QPushButton *>("showHidden")->isChecked())
        return 117;
    kind->setCurrentIndex(2);
    if (!dot->isHidden() || folder->isHidden())
        return 118;
    // Synthetic UI events only. No transfer is submitted to the file worker.
    auto progress = [&](int done, QString phase = "copying") {
        service->update("transfer-progress", {{"job", "sample"}, {"phase", phase},
            {"name", "sample.txt"}, {"route", "test"}, {"done", done}, {"total", 1000000}});
    };
    auto text = [&] {
        auto row = list->topLevelItem(0);
        return row ? row->text(3) : QString();
    };
    service->update("queue-state", {{"order", Arr{"sample"}}, {"limit", 2}});
    progress(0);
    if (!wait([&] { return queueButton->text().contains("⇅ 1"); }) || !browser->isVisible())
        return 131;
    auto shot = qEnvironmentVariable("TL_SHOT");
    if (!shot.isEmpty())
        grab().save(shot + ".sorting.png");
    queueButton->click();
    if (!queueSettings->isVisible() || !dualButton->isHidden())
        return 176;
    if (!list->isVisible() || browser->isVisible() || filesButton->isChecked())
        return 132;
    auto transferTabs = transfers->findChild<QTabWidget *>("transferTabs");
    auto history = transfers->findChild<QTreeWidget *>("transferHistory");
    if (!transferTabs || !history || transferTabs->count() != 2 || history->isVisible())
        return 177;
    auto headerOrigin = [transferTabs](QTreeWidget *view) {
        return view->header()->mapTo(transferTabs, QPoint());
    };
    auto queueOrigin = headerOrigin(list);
    transferTabs->setCurrentIndex(1);
    if (!history->isVisible() || list->isVisible())
        return 178;
    if (headerOrigin(history) != queueOrigin)
        return 179;
    transferTabs->setCurrentIndex(0);
    if (!wait([&] { return text().startsWith("0 Б/с"); }))
        return 104;
    if (!shot.isEmpty())
        grab().save(shot + ".queue.png");
    auto controls = list->itemWidget(list->topLevelItem(0), 4);
    if (!controls || controls->findChildren<QPushButton *>().size() != 4)
        return 141;
    for (auto button : controls->findChildren<QPushButton *>()) {
        if (!controls->rect().contains(button->geometry()) ||
            button->contentsRect().height() < button->iconSize().height() ||
            button->contentsRect().width() < button->iconSize().width())
            return 142;
    }
    QElapsedTimer gap;
    gap.start();
    progress(10000);
    if (!wait([&] { return text().contains("≈"); }))
        return 105;
    const auto first = text();
    QPointer<QWidget> bar = list->itemWidget(list->topLevelItem(0), 1);
    if (!wait([&] { return text() != first && text().contains("≈"); }) || !bar)
        return 106;
    if (!wait([&] { return text() == "0 Б/с · осталось —"; }, 5000) || !bar)
        return 107;
    if (!wait([&] { return gap.elapsed() > 4100; }))
        return 112;
    progress(15000);
    gap.restart();
    if (!wait([&] { return gap.elapsed() >= 350; }) || text().contains("≈"))
        return 113;
    progress(20000);
    if (!wait([&] { return text().contains("≈"); }))
        return 108;
    progress(20000, "paused");
    if (!wait([&] { return text() == "test"; }))
        return 109;
    progress(30000);
    if (!wait([&] { return text() != "test"; }) || text().contains("≈"))
        return 110;
    filesButton->click();
    progress(30000, "interrupted");
    if (!wait([&] { return queueButton->text().contains("⚠ 1"); }) || list->isVisible())
        return 133;
    progress(30000, "complete");
    service->update("queue-state", {{"order", Arr{}}, {"limit", 2}});
    if (!wait([&] { return queueButton->text() == "Очередь передач"; }))
        return 134;
    service->update("conflicts", {{"count", 1}});
    if (!wait([&] { return queueButton->text().contains("⚠ 1"); }))
        return 137;
    service->update("conflicts", {{"count", 0}});
    queueButton->click();
    remember();
    save();
    service->shutdown();
    Workspace restored(QFileInfo(file).absolutePath(), true);
    if (!restored.queueButton->isChecked())
        return 135;
    restored.filesButton->click();
    auto saved = restored.explorers.value(active);
    if (!saved || !saved->view()["two"].toBool() ||
        !saved->view()["panels"].toArray().first()["showHidden"].toBool())
        return 111;
    auto settings = saved->view()["panels"].toArray().first().toObject();
    if (settings["sortColumn"] != 4 || !settings["descending"].toBool())
        return 136;
    restored.dualButton->click();
    restored.remember();
    auto view = restored.current()["qtExplorer"].toObject();
    Explorer single(restored.service, restored.current(), view);
    if (single.view()["two"].toBool() || !single.findChild<QSplitter *>()->widget(1)->isHidden())
        return 114;
    return 0;
}
