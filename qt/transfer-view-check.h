#pragma once

inline int ui::Workspace::checkTransferView() {
    auto project = current();
    project["folder"] = QFileInfo(file).absolutePath();
    project["rememberLayout"] = true;
    put(projects, project);
    showFiles(true);
    auto browser = explorers[active];
    auto split = browser->findChild<QSplitter *>();
    if (!split || browser->view()["two"].toBool() || !split->widget(1)->isHidden())
        return 101;
    browser->findChild<QPushButton *>("dualPane")->click();
    showFiles(false);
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
    auto files = panel->findChild<QListWidget *>();
    auto hidden = panel->findChild<QCheckBox *>();
    auto kind = panel->findChild<QComboBox *>();
    auto filter = panel->findChild<QLineEdit *>("nameFilter");
    if (!files || !hidden || !kind || !filter ||
        !wait([&] { return !static_cast<FileList *>(files)->directory.isEmpty(); }))
        return 115;
    auto sort = panel->findChildren<QPushButton *>("fileSort");
    auto rightSort = split->widget(1)->findChildren<QPushButton *>("fileSort");
    if (sort.size() != 4 || rightSort.size() != 4)
        return 128;
    files->clear();
    auto add = [&](QString name, int size, int time) {
        auto item = new FileRow(name, files);
        item->setData(Qt::UserRole, Obj{{"name", name}, {"dir", false}, {"size", size}, {"modified", time}});
        return item;
    };
    auto a = add("A.txt", 5, 10);
    auto b = add("B.log", 2, 20);
    auto folder = new FileRow("Demo", files);
    folder->setData(Qt::UserRole, Obj{{"dir", true}});
    a->setSelected(true);
    for (int col : {1, 0, 3, 2}) {
        sort[col]->click();
        auto first = col == 1 || col == 2 ? b : a;
        if (files->item(0) != folder || files->item(1) != first)
            return 129;
        sort[col]->click();
        if (files->item(0) != folder || files->item(2) != first ||
            !a->isSelected() || !rightSort.first()->isChecked())
            return 130;
    }
    auto dot = new FileRow(".demo.txt", files);
    dot->setSelected(true);
    filter->setText("DEMO");
    if (!dot->isHidden() || dot->isSelected() || folder->isHidden())
        return 116;
    hidden->setChecked(true);
    kind->setCurrentIndex(1);
    if (dot->isHidden() || !folder->isHidden() || split->widget(1)->findChild<QCheckBox *>()->isChecked())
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
    if (!list->isVisible() || browser->isVisible() || filesButton->isChecked())
        return 132;
    if (!wait([&] { return text().startsWith("0 Б/с"); }))
        return 104;
    if (!shot.isEmpty())
        grab().save(shot + ".queue.png");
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
    if (settings["sortColumn"] != 2 || !settings["descending"].toBool())
        return 136;
    saved->findChild<QPushButton *>("dualPane")->click();
    restored.remember();
    auto view = restored.current()["qtExplorer"].toObject();
    Explorer single(restored.service, restored.current(), view);
    if (single.view()["two"].toBool() || !single.findChild<QSplitter *>()->widget(1)->isHidden())
        return 114;
    return 0;
}
