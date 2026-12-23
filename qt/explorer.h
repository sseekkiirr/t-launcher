#pragma once
#include "file-bridge.h"

namespace ui {
class FileRow : public QTreeWidgetItem {
    static QString date(qint64 millis) {
        return millis == -1 ? QString("—") :
            QDateTime::fromMSecsSinceEpoch(millis).toString("dd.MM.yyyy HH:mm");
    }
  public:
    FileRow(QTreeWidget *tree, const Obj &f, QIcon symbol = {}) {
        const auto name = str(f, "name");
        const auto suffix = QFileInfo(name).suffix().toUpper();
        const bool dir = f["dir"].toBool();
        setData(0, Qt::UserRole, f);
        setIcon(0, symbol);
        setText(0, name);
        setText(1, dir ? "Папка" : f["link"].toBool() ? "Ссылка" :
                   suffix.isEmpty() ? QString("Файл") : suffix);
        const auto bytes = f["size"].toInteger(-1);
        setText(2, dir || bytes < 0 ? QString("—") : bytes < 1024 ? QString::number(bytes) + " Б" :
                   QLocale(QLocale::Russian).formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat));
        setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        setText(3, date(f["modified"].toInteger(-1)));
        setText(4, date(f["created"].toInteger(-1)));
        setToolTip(0, str(f, "path").toHtmlEscaped());
        for (int i = 1; i < 5; ++i) {
            setForeground(i, QColor("#aeb7ca"));
            setToolTip(i, text(i).toHtmlEscaped());
        }
        if (dir)
            setToolTip(2, "Размер содержимого папки не вычисляется");
        if (text(4) == "—")
            setToolTip(4, "Дата создания недоступна");
        tree->addTopLevelItem(this);
    }
    bool operator<(const QTreeWidgetItem &other) const override {
        auto a = data(0, Qt::UserRole).toJsonObject(), b = other.data(0, Qt::UserRole).toJsonObject();
        bool desc = treeWidget()->header()->sortIndicatorOrder() == Qt::DescendingOrder;
        if (a["dir"].toBool() != b["dir"].toBool())
            return a["dir"].toBool() != desc;
        const int column = treeWidget()->sortColumn();
        if (column == 1 && text(1) != other.text(1))
            return QString::localeAwareCompare(text(1), other.text(1)) < 0;
        if (column >= 2) {
            QString key = column == 2 ? "size" : column == 3 ? "modified" : "created";
            auto x = a[key].toInteger(-1), y = b[key].toInteger(-1);
            if ((x == -1) != (y == -1))
                return (x == -1) == desc;
            if (x != y)
                return x < y;
        }
        return QString::localeAwareCompare(text(0), other.text(0)) < 0;
    }
};
class FileDetailsDelegate : public QStyledItemDelegate {
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override {
        QStyledItemDelegate::initStyleOption(option, index);
        if (index.column() >= 3 && option->rect.width() < 124)
            option->text = option->text.section(' ', 0, 0);
    }
  public:
    using QStyledItemDelegate::QStyledItemDelegate;
};

class FileList : public QTreeWidget {
    bool compact = false;
    void resizeEvent(QResizeEvent *event) override {
        QTreeWidget::resizeEvent(event);
        if (compact != (viewport()->width() < 596)) {
            compact = !compact;
            setColumnWidth(1, compact ? 64 : 78);
            setColumnWidth(2, compact ? 84 : 96);
            setColumnWidth(3, compact ? 96 : 140);
            setColumnWidth(4, compact ? 96 : 140);
        }
        setColumnWidth(0, qMax(116, viewport()->width() - columnWidth(1) - columnWidth(2)
                                      - columnWidth(3) - columnWidth(4)));
    }
    static constexpr auto mime = "application/x-t-launcher-files";
    bool accepts(QDropEvent *e) const {
        auto src = dynamic_cast<FileList *>(e->source());
        return src && src->scope == scope && src->isVisible() && !directory.isEmpty() &&
               e->mimeData()->hasFormat(mime);
    }
    void dragEnterEvent(QDragEnterEvent *e) override {
        if (accepts(e))
            e->acceptProposedAction();
    }
    void dragMoveEvent(QDragMoveEvent *e) override {
        if (!accepts(e))
            return;
        auto pos = e->position().toPoint();
        if (pos.y() < 22)
            verticalScrollBar()->triggerAction(QAbstractSlider::SliderSingleStepSub);
        if (pos.y() > viewport()->height() - 22)
            verticalScrollBar()->triggerAction(QAbstractSlider::SliderSingleStepAdd);
        e->acceptProposedAction();
    }
    void startDrag(Qt::DropActions) override {
        Arr files;
        for (auto item : selectedItems())
            if (!item->isHidden())
                files.append(item->data(0, Qt::UserRole).toJsonObject());
        if (files.isEmpty())
            return;
        QDrag drag(this);
        auto data = new QMimeData;
        data->setData(
            mime,
            QJsonDocument(Obj{{"local", local}, {"files", files}}).toJson(QJsonDocument::Compact));
        drag.setMimeData(data);
        drag.exec(Qt::CopyAction);
    }
    void dropEvent(QDropEvent *e) override {
        if (!accepts(e))
            return;
        auto data = QJsonDocument::fromJson(e->mimeData()->data(mime)).object();
        QString dest = directory;
        auto target = itemAt(e->position().toPoint());
        if (target) {
            auto item = target->data(0, Qt::UserRole).toJsonObject();
            if (item["dir"].toBool())
                dest = str(item, "path");
        }
        copy(data["local"].toBool(), data["files"].toArray(), dest);
        e->acceptProposedAction();
    }

  public:
    QObject *scope = nullptr;
    QString directory;
    bool local = true;
    std::function<void(bool, Arr, QString)> copy;
    FileList() {
        setItemDelegate(new FileDetailsDelegate(this));
        setSelectionMode(ExtendedSelection);
        setDragDropMode(DragDrop);
        setDefaultDropAction(Qt::CopyAction);
        setRootIsDecorated(false);
        setItemsExpandable(false);
        setUniformRowHeights(true);
        setHorizontalScrollMode(ScrollPerPixel);
        setHeaderLabels({"Имя", "Тип", "Размер", "Изменён", "Создан"});
        header()->setStretchLastSection(false);
        header()->setSectionsMovable(false);
        header()->setSectionsClickable(true);
        header()->setSortIndicatorShown(true);
        header()->setMinimumSectionSize(64);
        setColumnWidth(1, 78);
        setColumnWidth(2, 96);
        setColumnWidth(3, 140);
        setColumnWidth(4, 140);
        setTextElideMode(Qt::ElideMiddle);
        setContextMenuPolicy(Qt::CustomContextMenu);
    }
};

class Explorer : public QWidget {
    FileBridge *service;
    Obj project;
    QSplitter *split = new QSplitter;
    QPushButton *two = nullptr;
    struct Pane {
        FileList *list = new FileList;
        QWidget *container = new QWidget;
        QLabel *message = label("", "muted");
        QPushButton *location = nullptr, *up = nullptr, *open = nullptr;
        QLineEdit *address = new QLineEdit;
        QLineEdit *filter = new QLineEdit;
        QComboBox *kind = new QComboBox;
        QCheckBox *hidden = new QCheckBox("Скрытые");
        void applyFilter() {
            const QString query = filter->text().trimmed();
            for (int i = 0; i < list->topLevelItemCount(); ++i) {
                auto item = list->topLevelItem(i);
                const auto name = item->text(0);
                const bool dir = item->data(0, Qt::UserRole).toJsonObject()["dir"].toBool();
                bool show = (hidden->isChecked() || !name.startsWith('.')) &&
                            (kind->currentIndex() == 0 || kind->currentIndex() == (dir ? 2 : 1)) &&
                            name.contains(query, Qt::CaseInsensitive);
                if (!show)
                    item->setSelected(false);
                item->setHidden(!show);
            }
        }
        QString parent;
        int serial = 0;
        bool deferred = false;
        QString folder() const { return list->directory.isEmpty() ? address->text() : list->directory; }
    } panes[2];
    bool started = false;
    QString endpoint(Pane &p) { return p.list->local ? QString() : str(project, "id"); }
    void context(int i, Obj item) {
        auto &p = panes[i];
        auto name = str(item, "name"), path = str(item, "path");
        if (path.isEmpty())
            return;
        auto serial = p.serial;
        QMenu menu(this);
        if (item["dir"].toBool())
            menu.addAction(icon("Shell"), "Открыть путь в терминале", [=] {
                if (serial == panes[i].serial)
                    openPath(path, panes[i].list->local);
            });
        if (!name.isEmpty())
            menu.addAction(icon("Trash2", "#ff99bd"), "Удалить", [=] {
                auto &pane = panes[i];
                auto dir = pane.list->directory;
                auto id = endpoint(pane);
                if (serial != pane.serial || dir.isEmpty())
                    return;
                QMessageBox confirm(QMessageBox::Warning, "Удаление", "",
                                    QMessageBox::Yes | QMessageBox::Cancel, this);
                confirm.setTextFormat(Qt::PlainText);
                confirm.setText("Удалить навсегда" +
                                QString(item["dir"].toBool() ? " вместе с содержимым" : "") + "?\n" +
                                (pane.list->local ? "Локально" : str(project, "host")) + " · " + path);
                confirm.setDefaultButton(QMessageBox::Cancel);
                if (confirm.exec() != QMessageBox::Yes || serial != pane.serial)
                    return;
                service->call("files", {id, "delete", dir, "", name},
                              [self = QPointer<Explorer>(this)](Obj, QString error) {
                                  if (!self)
                                      return;
                                  if (!error.isEmpty())
                                      QMessageBox::warning(self, "Удаление", error);
                                  self->refresh();
                              });
            });
        menu.exec(QCursor::pos());
    }
    void location(int i, bool local, QString folder, bool defer) {
        auto &p = panes[i];
        ++p.serial;
        p.list->local = local;
        p.list->directory.clear();
        p.list->clear();
        p.address->setText(folder);
        p.location->setText(local ? "Локально" : "SSH");
        p.location->setVisible(!str(project, "host").isEmpty());
        p.deferred = defer;
        p.up->setEnabled(false);
        p.message->hide();
        p.open->setVisible(defer);
    }
    QString projectFolder(bool local) const {
        auto path = str(project, local && !str(project, "host").isEmpty() ? "localFolder" : "folder");
        return path.isEmpty() ? "~" : path;
    }
    void build(int i, Obj saved) {
        auto &p = panes[i];
        auto layout = new QVBoxLayout(p.container);
        layout->setContentsMargins(8, 5, 8, 0);
        auto bar = row(layout);
        p.location = button("", "Переключить расположение", [this, i] {
            auto local = !panes[i].list->local;
            location(i, local, projectFolder(local), false);
            load(i);
        });
        bar->addWidget(p.location);
        p.up = button("ArrowUp", "На уровень выше", [this, i] { load(i, panes[i].parent); });
        bar->addWidget(p.up);
        bar->addWidget(button("", "Домашняя папка пользователя", [this, i] { load(i, "~"); }, "~"));
        bar->addWidget(button("House", "Папка проекта", [this, i] {
            load(i, projectFolder(panes[i].list->local));
        }));
        p.address->setMinimumWidth(60);
        p.address->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(p.address, &QLineEdit::returnPressed, this, [this, i] { load(i); });
        connect(p.address, &QWidget::customContextMenuRequested, this,
                [this, i] { context(i, {{"path", panes[i].address->text()}, {"dir", true}}); });
        bar->addWidget(p.address, 1);
        bar->addWidget(button("RefreshCw", "Обновить", [this, i] { load(i); }));
        auto filters = row(layout);
        p.filter->setObjectName("nameFilter");
        p.filter->setPlaceholderText("Имя или расширение");
        p.filter->setClearButtonEnabled(true);
        p.filter->setMinimumWidth(45);
        p.kind->addItems({"Все типы", "Файлы", "Папки"});
        p.hidden->setToolTip("Показывать скрытые файлы и папки");
        p.hidden->setAccessibleName(p.hidden->toolTip());
        p.hidden->setChecked(saved["showHidden"].toBool());
        filters->addWidget(p.filter, 1);
        filters->addWidget(p.kind);
        filters->addWidget(p.hidden);
        auto filter = [this, i] { panes[i].applyFilter(); };
        connect(p.filter, &QLineEdit::textChanged, this, filter);
        connect(p.kind, &QComboBox::currentIndexChanged, this, filter);
        connect(p.hidden, &QCheckBox::toggled, this, filter);
        p.list->header()->setSortIndicator(qBound(0, saved["sortColumn"].toInt(), 4),
            saved["descending"].toBool() ? Qt::DescendingOrder : Qt::AscendingOrder);
        p.list->setSortingEnabled(true);
        p.open = button(
            "Plug", "Открыть файлы по SSH", [this, i] { load(i); },
            "Открыть файлы по SSH · " + str(project, "host"));
        layout->addWidget(p.open);
        p.message->setWordWrap(true);
        layout->addWidget(p.message);
        layout->addWidget(p.list, 1);
        p.list->scope = this;
        p.list->copy = [this, i](bool from, Arr files, QString dir) {
            for (auto v : files) {
                auto f = v.toObject();
                service->call("transfer", {str(project, "id"), from, f["path"], dir, f["name"],
                                           panes[i].list->local, f["dir"]});
            }
        };
        connect(p.list, &QTreeWidget::itemDoubleClicked, this, [this, i](QTreeWidgetItem *item) {
            auto f = item->data(0, Qt::UserRole).toJsonObject();
            if (f["dir"].toBool())
                load(i, str(f, "path"));
        });
        connect(p.list, &QWidget::customContextMenuRequested, this, [this, i](QPoint pos) {
            if (auto item = panes[i].list->itemAt(pos))
                context(i, item->data(0, Qt::UserRole).toJsonObject());
        });
        bool remoteProject = !str(project, "host").isEmpty();
        bool local = !remoteProject || saved["local"].toBool(i == int(project["remoteLeft"].toBool()));
        QString folder = str(saved, "folder");
        if (folder.isEmpty())
            folder = projectFolder(local);
        location(i, local, folder.isEmpty() ? "~" : folder, !local && !saved.isEmpty());
        split->addWidget(p.container);
    }

  public:
    std::function<void(QString, bool)> openPath;
    Explorer(FileBridge *bridge, Obj p, Obj saved) : service(bridge), project(p) {
        auto box = new QVBoxLayout(this);
        box->setContentsMargins(10, 0, 10, 5);
        auto tools = row(box);
        tools->addStretch();
        two = button(
            "Columns2", "Две панели",
            [this] {
                panes[1].container->setVisible(two->isChecked());
                auto &right = panes[1];
                if (two->isChecked() && !right.deferred &&
                    (right.list->directory.isEmpty() || right.address->text() == right.list->directory))
                    load(1);
            },
            "Две панели");
        two->setObjectName("dualPane");
        two->setCheckable(true);
        two->setChecked(saved["two"].toBool(!str(project, "host").isEmpty()));
        tools->addWidget(two);
        split->setChildrenCollapsible(false);
        split->setHandleWidth(3);
        auto panels = saved["panels"].toArray();
        for (int i = 0; i < 2; i++)
            build(i, i < panels.size() ? panels.at(i).toObject() : Obj{});
        box->addWidget(split, 1);
        int first = qBound(1, qRound(1000 * saved["ratio"].toDouble(0.5)), 999);
        split->setSizes({first, 1000 - first});
        split->restoreState(QByteArray::fromBase64(str(saved, "split").toLatin1()));
        panes[1].container->setVisible(two->isChecked());
    }
    void openDirectory(int i, bool local, QString path) {
        if (i == 1 && !two->isChecked()) {
            two->setChecked(true);
            panes[1].container->show();
        }
        location(i, local, path, false);
        load(i);
    }
    Obj view() const {
        Arr panels;
        for (auto &p : panes)
            panels.append(Obj{{"local", p.list->local}, {"folder", p.folder()}, {"showHidden", p.hidden->isChecked()},
                              {"sortColumn", p.list->sortColumn()},
                              {"descending", p.list->header()->sortIndicatorOrder() == Qt::DescendingOrder}});
        return {{"two", two->isChecked()},
                {"panels", panels},
                {"split", QString::fromLatin1(split->saveState().toBase64())}};
    }
    void begin() {
        if (started)
            return;
        started = true;
        if (!panes[0].deferred)
            load(0);
        if (two->isChecked() && !panes[1].deferred)
            load(1);
    }
    void refresh() {
        for (int i = 0; i < (two->isChecked() ? 2 : 1); i++) {
            auto &p = panes[i];
            if (!p.deferred && !p.list->directory.isEmpty() && p.address->text() == p.list->directory)
                load(i);
        }
    }
    void load(int i, QString path = {}) {
        auto &p = panes[i];
        if (path.isEmpty())
            path = p.address->text();
        int serial = ++p.serial;
        p.open->hide();
        p.deferred = false;
        p.message->setText("Загрузка…");
        p.message->show();
        p.address->setText(path);
        p.list->clear();
        p.list->directory.clear();
        p.up->setEnabled(false);
        service->call("files", {endpoint(p), "list", path},
                      [self = QPointer<Explorer>(this), i, serial](Obj result, QString error) {
                          if (!self)
                              return;
                          auto &p = self->panes[i];
                          if (serial != p.serial)
                              return;
                          if (!error.isEmpty()) {
                              p.message->setText(error);
                              return;
                          }
                          p.message->hide();
                          p.list->directory = str(result, "path");
                          p.address->setText(p.list->directory);
                          p.address->setCursorPosition(p.address->text().size());
                          p.parent = str(result, "parent");
                          p.up->setEnabled(!p.parent.isEmpty() && p.parent != p.list->directory);
                          auto folder = icon("Folder", "#88c7ff"), file = icon("File");
                          for (auto value : result["items"].toArray()) {
                              auto f = value.toObject();
                              new FileRow(p.list, f, f["dir"].toBool() ? folder : file);
                          }
                          p.applyFilter();
                      });
    }
};
} // namespace ui
