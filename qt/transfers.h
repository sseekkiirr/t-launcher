#pragma once
#include "file-bridge.h"
#include <cmath>
namespace ui {
class JobList : public QTreeWidget {
  public:
    std::function<void(QString, QString, QString)> reorder;
    bool dragging = false;
    void startDrag(Qt::DropActions actions) override {
        dragging = true;
        QTreeWidget::startDrag(actions);
        dragging = false;
    }
    void dropEvent(QDropEvent *e) override {
        auto src = currentItem(), dest = itemAt(e->position().toPoint());
        if (e->source() != this || !src || !dest || src == dest || src->parent() != dest->parent())
            return;
        auto key = [](QTreeWidgetItem *n) { return n->data(0, Qt::UserRole).toString(); };
        reorder(src->parent() ? key(src->parent()) : QString(), key(src), key(dest));
        e->ignore(); // Model updates arrive from the queue, never remove the source locally.
    }
};

class TransferPage : public QWidget {
    FileBridge *service;
    JobList *list = new JobList;
    QPushButton *global;
    QLabel *summary = label("", "muted");
    int conflicts = 0;
    QComboBox *limit = new QComboBox;
    QHash<QString, Obj> jobs;
    QSet<QString> expanded;
    Obj queue;
    QTimer timer;
    bool dirty = false;
    QElapsedTimer clock;
    static constexpr qint64 windowMs = 4000;
    struct Sample {
        qint64 time;
        double bytes;
    };
    QHash<QString, QList<Sample>> samples;
    static QString size(double n) {
        QStringList units{"Б", "КБ", "МБ", "ГБ", "ТБ"};
        int i = 0;
        while (n >= 1024 && i < 4) {
            n /= 1024;
            ++i;
        }
        return QString::number(n, 'f', i ? 1 : 0) + " " + units[i];
    }
    void recordProgress(const QString &job, double done) {
        auto &history = samples[job];
        const auto now = clock.elapsed();
        if (!history.isEmpty() && done < history.last().bytes)
            history.clear();
        while (!history.isEmpty() && now - history.first().time > windowMs)
            history.removeFirst();
        // A folder can emit many updates in the same millisecond.
        if (history.isEmpty() || now - history.last().time >= 100)
            history.append({now, done});
    }
    QString estimate(const QString &job, const Obj &entry, qint64 now) const {
        auto it = samples.constFind(job);
        if (it == samples.cend())
            return {};
        double done = entry["done"].toDouble(), total = entry["total"].toDouble();
        for (const auto &sample : it.value()) {
            auto elapsed = now - sample.time;
            if (elapsed > windowMs)
                continue;
            if (elapsed < 250)
                return "— Б/с · осталось —";
            double rate = 1000.0 * (done - sample.bytes) / elapsed;
            if (rate <= 0)
                break;
            auto eta = total > 0 ? "≈ " + QString::number(std::ceil(qMax(0., total - done) / rate),
                                                         'f', 0) + " с"
                                 : QString("осталось —");
            return size(rate) + "/с · " + eta;
        }
        return "0 Б/с · осталось —";
    }
    void refreshEstimates() {
        if (!list->isVisible() || samples.isEmpty())
            return;
        auto now = clock.elapsed();
        for (int i = 0; i < list->topLevelItemCount(); ++i) {
            auto row = list->topLevelItem(i);
            auto job = row->data(0, Qt::UserRole).toString();
            if (!samples.contains(job))
                continue;
            row->setText(3, estimate(job, jobs.value(job), now));
        }
    }
    static QString status(QString phase) {
        static const QHash<QString, QString> labels{
            {"pending", "В очереди"},    {"queued", "В очереди"},      {"planning", "Проверка"},
            {"copying", "Копирование"},  {"paused", "Пауза"},          {"pausing", "Приостановка…"},
            {"interrupted", "Прервано"}, {"committing", "Сохранение"}, {"cancelling", "Отмена…"},
            {"cancelled", "Отменено"},   {"complete", "Готово"},       {"failed", "Ошибка"},
            {"done", "Готово"},          {"skipped", "Пропущено"}};
        return labels.value(phase, phase);
    }
    void clear(QString job) {
        jobs.remove(job);
        samples.remove(job);
        expanded.remove(job);
        dirty = true;
    }
    void controls(QTreeWidgetItem *row, QString job, QString phase, QStringList order,
                  QString child = {}) {
        auto wrap = new QWidget;
        auto tools = new QHBoxLayout(wrap);
        tools->setContentsMargins(0, 0, 0, 0);
        tools->setSpacing(1);
        auto add = [&](QString glyph, QString tip, std::function<void()> run) {
            auto b = button(glyph, tip, run);
            b->setFixedSize(29, 29);
            tools->addWidget(b);
            return b;
        };
        bool closed = phase == "complete" || phase == "failed" || phase == "cancelled";
        auto id = child.isEmpty() ? job : child;
        int i = order.indexOf(id);
        if (closed && child.isEmpty())
            add("X", "Скрыть", [=] { clear(job); });
        else if (!closed && i >= 0) {
            for (int step : {-1, 1}) {
                auto target = order.value(i + step);
                add(step < 0 ? "ArrowUp" : "ArrowDown", step < 0 ? "Выше" : "Ниже", [=] {
                    list->reorder(child.isEmpty() ? QString() : job, id, target);
                })->setEnabled(!target.isEmpty());
            }
            auto send = [=](QString verb) {
                if (child.isEmpty())
                    service->call(verb + "Transfer", {job});
                else
                    service->call("editChild", {job, verb, child});
            };
            bool held = phase == "paused" || phase == "interrupted";
            bool enabled = held || phase == "queued" || phase == "copying" || phase == "planning" ||
                           phase == "pending";
            add(held ? "Play" : "Pause", held ? "Продолжить" : "Пауза", [=] {
                send(held ? "resume" : "pause");
            })->setEnabled(enabled);
            add("X", "Отменить", [=] { send("cancel"); })->setEnabled(enabled);
        }
        row->setSizeHint(4, wrap->sizeHint().expandedTo(QSize(120, 40)));
        list->setItemWidget(row, 4, wrap);
    }
    void redraw() {
        dirty = false;
        auto order = queue["order"].toVariant().toStringList();
        bool paused = queue["paused"].toBool();
        global->setText(paused ? "Продолжить очередь" : "Пауза очереди");
        global->setIcon(icon(paused ? "Play" : "Pause"));
        limit->setCurrentIndex(queue["limit"].toInt(2) - 1);
        int running = 0, attention = conflicts, held = 0;
        for (const auto &entry : std::as_const(jobs)) {
            auto phase = str(entry, "phase");
            if (phase == "failed" || phase == "interrupted" ||
                (phase == "paused" && entry["restored"].toBool()))
                ++attention;
            else if (phase == "copying" || phase == "committing" || phase == "planning")
                ++running;
            else if (phase == "paused" || (paused && phase == "queued"))
                ++held;
        }
        summary->setText(jobs.isEmpty() ? "Очередь пуста" :
                         QString("Заданий %1 · Активно %2").arg(jobs.size()).arg(running));
        if (indicator)
            indicator(running, attention, held);
        if (!isVisible())
            return;
        auto y = list->verticalScrollBar()->value();
        QSignalBlocker blocker(list);
        list->clear();
        auto ids = order;
        for (auto job : jobs.keys())
            if (!ids.contains(job))
                ids << job;
        for (auto job : ids) {
            auto entry = jobs.value(job);
            if (entry.isEmpty())
                continue;
            auto phase = str(entry, "phase");
            auto name = str(entry, "name");
            auto file = str(entry, "file");
            double done = entry["done"].toDouble(), total = entry["total"].toDouble();
            QString amount = total ? size(done) + " / " + size(total) : "";
            auto row = new QTreeWidgetItem(list, {file.isEmpty() ? name : file, status(phase), amount});
            row->setData(0, Qt::UserRole, job);
            row->setIcon(0, icon(entry["directory"].toBool() ? "Folder" : "File"));
            auto detail =
                (str(entry, "project") + " · " + str(entry, "route") + "\n" + str(entry, "source") +
                 " → " + str(entry, "destination") + "\n" + str(entry, "reason"))
                    .toHtmlEscaped();
            for (int col = 0; col < 4; col++)
                row->setToolTip(col, detail);
            if (phase == "copying" || phase == "paused" || phase == "complete") {
                auto bar = new QProgressBar;
                bar->setRange(0, 100);
                bar->setValue(phase == "complete" ? 100 : total ? int(done * 100 / total) : 0);
                bar->setFormat(status(phase) + " %p%");
                list->setItemWidget(row, 1, bar);
            }
            if (phase == "copying")
                row->setText(3, estimate(job, entry, clock.elapsed()));
            else
                row->setText(3, str(entry, "reason").isEmpty() ? str(entry, "route")
                                                               : str(entry, "reason"));
            controls(row, job, phase, order);
            if (!entry["directory"].toBool())
                continue;
            row->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
            if (!expanded.contains(job))
                continue;
            const auto children = entry["children"].toArray();
            QStringList movable;
            if (order.contains(job) && phase != "committing" && phase != "cancelling")
                for (QJsonValue c : children)
                    if (c["state"] == "pending" || c["state"] == "paused")
                        movable << c["path"].toString();
            for (QJsonValue c : children) {
                auto path = c["path"].toString(), state = c["state"].toString();
                auto item = new QTreeWidgetItem(row, {path, status(state), size(c["size"].toDouble())});
                item->setData(0, Qt::UserRole, path);
                if (file == name + "/" + path && phase == "copying")
                    item->setForeground(0, QColor("#88c7ff"));
                if (movable.contains(path))
                    controls(item, job, state, movable, path);
            }
            if (children.isEmpty())
                new QTreeWidgetItem(row, {entry.contains("children") ? "Пустая папка" : "Загрузка…"});
            row->setExpanded(true);
        }
        list->verticalScrollBar()->setValue(y);
    }

  public:
    std::function<void(QString)> refresh;
    std::function<void(int, int, int)> indicator;
    void showEvent(QShowEvent *event) override {
        QWidget::showEvent(event);
        redraw();
    }
    explicit TransferPage(FileBridge *bridge) : service(bridge) {
        auto box = new QVBoxLayout(this);
        box->setContentsMargins(10, 3, 10, 3);
        box->setSpacing(0);
        auto tools = row(box);
        tools->addWidget(summary);
        tools->addStretch();
        tools->addWidget(label("Одновременно", "muted"));
        for (int n = 1; n <= 8; n++)
            limit->addItem(QString::number(n));
        connect(limit, &QComboBox::activated, this,
                [this](int i) { service->call("configureQueue", {"limit", i + 1}); });
        tools->addWidget(limit);
        global = button(
            "Pause", "Приостановить или продолжить очередь",
            [this] { service->call("configureQueue", {queue["paused"].toBool() ? "run" : "pause"}); },
            "Пауза очереди");
        tools->addWidget(global);
        auto resume = button(
            "Play", "Возобновить после перезапуска",
            [this] { service->call("configureQueue", {"run"}); }, "Восстановить");
        tools->addWidget(resume);
        resume->hide();
        list->setObjectName("transferList");
        list->setHeaderLabels({"Файл", "Состояние", "Объём", "Скорость и время", "Управление"});
        list->header()->setStretchLastSection(false);
        list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        list->setColumnWidth(1, 150);
        list->setColumnWidth(2, 155);
        list->setColumnWidth(3, 184);
        list->setColumnWidth(4, 150);
        list->setDragDropMode(QAbstractItemView::InternalMove);
        list->header()->setMinimumSectionSize(100);
        box->addWidget(list, 1);
        list->reorder = [this](QString job, QString from, QString to) {
            if (job.isEmpty())
                service->call("configureQueue", {"move", from, to});
            else
                service->call("editChild", {job, "move", from, to});
        };
        connect(list, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *n) {
            auto key = n->data(0, Qt::UserRole).toString();
            expanded.insert(key);
            if (!jobs[key].contains("children"))
                service->call("folderFiles", {key});
            dirty = true;
        });
        connect(list, &QTreeWidget::itemCollapsed, this,
                [this](QTreeWidgetItem *n) { expanded.remove(n->data(0, Qt::UserRole).toString()); });
        service->update = [this, resume](QString event, Obj data) {
            dirty = true;
            if (event == "conflicts") {
                conflicts = data["count"].toInt();
                return;
            }
            if (event == "queue-state") {
                queue = data;
                return;
            }
            auto key = str(data, "job"), phase = str(data, "phase");
            auto &entry = jobs[key];
            for (auto it = data.begin(); it != data.end(); ++it)
                entry[it.key()] = it.value();
            if (phase == "copying")
                recordProgress(key, entry["done"].toDouble());
            else
                samples.remove(key);
            if (phase == "complete" || phase == "cancelled" || phase == "failed") {
                if (refresh)
                    refresh(str(entry, "projectId"));
                if (phase != "failed")
                    QTimer::singleShot(5000, this, [this, key] { clear(key); });
            }
            bool restored = false;
            for (auto item : jobs)
                if (item["restored"].toBool() && item["phase"] == "paused")
                    restored = true;
            resume->setVisible(restored);
        };
        clock.start();
        connect(&timer, &QTimer::timeout, this, [this] {
            if (dirty && !list->dragging && QApplication::mouseButtons() == Qt::NoButton)
                redraw();
            else
                refreshEstimates();
        });
        timer.start(220);
        dirty = true;
    }
};
} // namespace ui
