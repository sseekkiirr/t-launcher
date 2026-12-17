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
    // Synthetic UI events only. No transfer is submitted to the file worker.
    auto progress = [&](int done, QString phase = "copying") {
        service->update("transfer-progress", {{"job", "sample"}, {"phase", phase},
            {"name", "sample.txt"}, {"route", "test"}, {"done", done}, {"total", 1000000}});
    };
    auto text = [&] {
        auto row = list->topLevelItem(0);
        return row ? row->text(3) : QString();
    };
    progress(0);
    if (!wait([&] { return text().startsWith("0 Б/с"); }))
        return 104;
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
    remember();
    save();
    service->shutdown();
    Workspace restored(QFileInfo(file).absolutePath(), true);
    auto saved = restored.explorers.value(active);
    if (!saved || !saved->view()["two"].toBool())
        return 111;
    saved->findChild<QPushButton *>("dualPane")->click();
    restored.remember();
    auto view = restored.current()["qtExplorer"].toObject();
    Explorer single(restored.service, restored.current(), view);
    if (single.view()["two"].toBool() || !single.findChild<QSplitter *>()->widget(1)->isHidden())
        return 114;
    return 0;
}
