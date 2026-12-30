#pragma once
#include "file-bridge.h"
#include <cmath>
namespace ui {
class JobNameDelegate : public QStyledItemDelegate {
    QTreeWidget *tree;
  public:
    explicit JobNameDelegate(QTreeWidget *view) : QStyledItemDelegate(view), tree(view) {}
    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        auto cell = option;
        // Only expandable folders need the tree's disclosure gutter.
        if (!index.parent().isValid() && !index.model()->hasChildren(index))
            cell.rect.setLeft(tree->columnViewportPosition(0));
        QStyledItemDelegate::paint(painter, cell, index);
    }
};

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
    QTabWidget *tabs = new QTabWidget;
    QComboBox *projects = new QComboBox;
    QTreeWidget *table = new QTreeWidget;
    QLabel *historySummary = label("", "muted");
    QTimer historyRefresh;

    void filterHistory() {
        for (int n = 0; n < table->topLevelItemCount(); ++n) {
            auto item = table->topLevelItem(n);
            item->setHidden(projects->currentIndex() > 0 &&
                            item->data(0, Qt::UserRole) != projects->currentData());
        }
    }
    void renderHistory(const Arr &entries) {
        QSignalBlocker blocker(projects);
        auto selected = projects->currentData();
        auto scroll = table->verticalScrollBar()->value();
        projects->clear();
        projects->addItem("Все проекты");
        table->clear();
        for (auto it = entries.constEnd(); it != entries.constBegin();) {
            auto f = (*--it).toObject();
            if (f["phase"] == "cancelled")
                continue;
            auto id = str(f, "projectId");
            if (projects->findData(id) < 0)
                projects->addItem(str(f, "project"), id);
            auto path = [&](QString key, QString local) {
                return (f[local].toBool() ? QString() : QString("SSH · ")) + str(f, key);
            };
            auto date = QDateTime::fromMSecsSinceEpoch(f["time"].toInteger());
            auto item = new QTreeWidgetItem(table, {date.toString("dd.MM.yyyy HH:mm"),
                str(f, "project"), f["move"].toBool() ? "Перемещение" : "Копирование",
                status(str(f, "phase")), path("source", "fromLocal"), path("destination", "toLocal")});
            item->setData(0, Qt::UserRole, id);
            item->setData(4, Qt::UserRole, str(f, "source"));
            item->setData(5, Qt::UserRole, str(f, "destination"));
            for (int col = 0; col < 6; ++col)
                item->setToolTip(col, (col == 3 ? str(f, "reason") : item->text(col)).toHtmlEscaped());
        }
        projects->setCurrentIndex(qMax(0, projects->findData(selected)));
        projects->setVisible(projects->count() > 2);
        filterHistory();
        table->verticalScrollBar()->setValue(scroll);
        if (table->topLevelItemCount())
            historySummary->setText(QString("Записей в истории: %1").arg(table->topLevelItemCount()));
        else
            historySummary->setText(historyDays() ? "Передач пока нет" :
                "Хранение отключено в настройках приложения.");
    }
    void loadHistory() {
        if (!isVisible() || tabs->currentIndex() != 1)
            return;
        service->call("history", {}, [self = QPointer<TransferPage>(this)](Obj data, QString error) {
            if (!self)
                return;
            if (error.isEmpty())
                self->renderHistory(data["entries"].toArray());
            else {
                self->historySummary->setText(error);
            }
        });
    }
    static QHBoxLayout *setupTab(QWidget *page, QLabel *caption, QTreeWidget *view) {
        auto box = new QVBoxLayout(page);
        box->setContentsMargins(8, 8, 8, 8);
        box->setSpacing(8);
        auto bar = new QWidget;
        bar->setFixedHeight(qMax(34, page->fontMetrics().height() + 16));
        auto tools = new QHBoxLayout(bar);
        tools->setContentsMargins(4, 0, 4, 0); // Match QTreeWidget padding.
        tools->setSpacing(8);
        tools->addWidget(caption);
        tools->addStretch();
        box->addWidget(bar);
        box->addWidget(view, 1);
        return tools;
    }
    QWidget *historyPage() {
        auto page = new QWidget;
        auto tools = setupTab(page, historySummary, table);
        projects->hide();
        tools->addWidget(projects);
        table->setObjectName("transferHistory");
        table->setRootIsDecorated(false);
        table->setHeaderLabels({"Дата", "Проект", "Операция", "Статус", "Источник", "Назначение"});
        table->setColumnWidth(0, 148);
        table->setColumnWidth(2, 135);
        table->header()->setMinimumSectionSize(96);
        table->header()->setStretchLastSection(false);
        table->header()->setSectionResizeMode(4, QHeaderView::Stretch);
        table->header()->setSectionResizeMode(5, QHeaderView::Stretch);
        connect(projects, &QComboBox::currentIndexChanged, this, &TransferPage::filterHistory);
        table->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(table, &QWidget::customContextMenuRequested, this, [this](QPoint pos) {
            auto item = table->itemAt(pos);
            if (!item)
                return;
            table->setCurrentItem(item);
            auto source = item->data(4, Qt::UserRole).toString();
            auto destination = item->data(5, Qt::UserRole).toString();
            QMenu menu(this);
            menu.setObjectName("fileMenu");
            menu.addAction("Копировать путь к источнику", [source] {
                QApplication::clipboard()->setText(source);
            });
            menu.addAction("Копировать путь назначения", [destination] {
                QApplication::clipboard()->setText(destination);
            });
            menu.exec(table->viewport()->mapToGlobal(pos));
        });
        return page;
    }
  public:
    void showPreferences() {
        QDialog dialog(this);
        dialog.setWindowTitle("Настройки очереди");
        dialog.setMinimumWidth(420);
        auto box = new QVBoxLayout(&dialog);
        box->setSpacing(12);
        auto form = new QFormLayout;
        form->setSpacing(10);
        box->addLayout(form);
        QSpinBox limit, speed;
        limit.setRange(1, 8);
        limit.setValue(queue["limit"].toInt(2));
        speed.setRange(0, 10000000);
        speed.setSuffix(" КиБ/с");
        speed.setSpecialValueText("Без ограничения");
        speed.setValue(queue["speed"].toInt());
        form->addRow("Одновременных передач", &limit);
        form->addRow("Общая скорость", &speed);
        QDialogButtonBox buttons(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
        buttons.button(QDialogButtonBox::Save)->setText("Сохранить");
        buttons.button(QDialogButtonBox::Cancel)->setText("Закрыть");
        connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        box->addWidget(&buttons);
        if (dialog.exec() == QDialog::Accepted)
            service->call("configureQueue", {"preferences", speed.value(), limit.value()});
    }
  private:
    void redraw() {
        dirty = false;
        auto order = queue["order"].toVariant().toStringList();
        bool paused = queue["paused"].toBool();
        global->setText(paused ? "Продолжить очередь" : "Пауза очереди");
        global->setIcon(icon(paused ? "Play" : "Pause"));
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
            if (entry["move"].toBool())
                name = "Перемещение · " + name;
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
        loadHistory();
        redraw();
    }
    int historyDays() const { return queue["days"].toInt(30); }
    explicit TransferPage(FileBridge *bridge) : service(bridge) {
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(10, 3, 10, 3);
        layout->addWidget(tabs);
        tabs->setObjectName("transferTabs");
        auto page = new QWidget;
        tabs->addTab(page, "Очередь");
        tabs->addTab(historyPage(), "История");
        historyRefresh.setSingleShot(true);
        historyRefresh.setInterval(150);
        connect(&historyRefresh, &QTimer::timeout, this, &TransferPage::loadHistory);
        connect(tabs, &QTabWidget::currentChanged, this, &TransferPage::loadHistory);
        auto tools = setupTab(page, summary, list);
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
        list->setItemDelegateForColumn(0, new JobNameDelegate(list));
        list->setHeaderLabels({"Файл", "Состояние", "Объём", "Скорость и время", "Управление"});
        list->header()->setStretchLastSection(false);
        list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        list->setColumnWidth(1, 150);
        list->setColumnWidth(2, 155);
        list->setColumnWidth(3, 184);
        list->setColumnWidth(4, 150);
        list->setDragDropMode(QAbstractItemView::InternalMove);
        list->header()->setMinimumSectionSize(100);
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
                if (queue["days"] != data["days"])
                    historyRefresh.start();
                queue = data;
                return;
            }
            auto key = str(data, "job"), phase = str(data, "phase");
            if ((phase == "complete" || phase == "failed" || phase == "interrupted") &&
                !historyRefresh.isActive())
                historyRefresh.start();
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
        auto cleanup = new QTimer(this);
        connect(cleanup, &QTimer::timeout, this, [this] { service->call("pruneHistory"); });
        connect(cleanup, &QTimer::timeout, this, &TransferPage::loadHistory);
        cleanup->start(60 * 60 * 1000);
        dirty = true;
    }
};
} // namespace ui
