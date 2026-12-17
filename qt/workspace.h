#pragma once
#include "explorer.h"
#include "transfers.h"

namespace ui {
class Workspace : public QWidget {
    FileBridge *service = nullptr;
    QStackedWidget *pages = new QStackedWidget;
    QHash<QString, Explorer *> explorers;
    QHash<QString, bool> exploring;
    QPushButton *filesButton = nullptr, *commandsButton = nullptr;
    void showFiles(bool on) {
        auto p = current();
        exploring[active] = on;
        filesButton->setChecked(on);
        commandsButton->setChecked(!on);
        if (!on) {
            pages->setCurrentIndex(0);
            return;
        }
        auto explorer = explorers.value(active);
        if (!explorer) {
            auto saved = p["rememberLayout"].toBool() ? p["qtExplorer"].toObject() : Obj{};
            explorer = new Explorer(service, p, saved);
            explorer->openPath = [this, key = active](QString path, bool local) {
                if (active != key)
                    return;
                if (mode == "small")
                    layoutMode("");
                addTab(terminals[active], {}, path, local);
            };
            explorers[active] = explorer;
            pages->addWidget(explorer);
        }
        pages->setCurrentWidget(explorer);
        explorer->begin();
    }
    QString file, active, selected, expanded;
    Obj db;
    Arr projects, cards;
    QTreeWidget *side = new QTreeWidget, *groups = new QTreeWidget;
    QLineEdit *search = new QLineEdit;
    QScrollArea *scroll = new QScrollArea;
    QSplitter *outer = new QSplitter, *horizontal = new QSplitter,
              *vertical = new QSplitter(Qt::Vertical);
    QStackedWidget *sessions = new QStackedWidget;
    QHash<QString, QTabWidget *> terminals;
    QLabel *heading = label("", "heading"), *address = label("", "muted");
    QPushButton *plug = nullptr, *toggleGroups = nullptr;
    QButtonGroup *filters = new QButtonGroup(this);
    int columns = 0;
    bool loading = false;
    QString mode;
    static Obj find(Arr items, QString key) {
        for (auto v : items)
            if (str(v.toObject(), "id") == key)
                return v.toObject();
        return {};
    }
    static void put(Arr &items, Obj obj, bool remove = false) {
        for (int i = 0; i < items.size(); ++i)
            if (items.at(i)["id"] == obj["id"]) {
                if (remove)
                    items.removeAt(i);
                else
                    items[i] = obj;
                return;
            }
        if (!remove)
            items.append(obj);
    }
    Obj current() const { return find(projects, active); }
    Arr definitions(QString kind) const { return db["groups"].toObject()[kind].toArray(); }
    Obj group(QString kind, QString key) const {
        for (auto g : definitions(kind))
            if (groupId(g.toObject()) == key)
                return g.toObject();
        return {};
    }
    void setGroups(QString kind, Arr values) {
        auto g = db["groups"].toObject();
        g[kind] = values;
        db["groups"] = g;
    }
    void load(QString path) {
        QFile f(path);
        if (f.open(QFile::ReadOnly)) {
            db = QJsonDocument::fromJson(f.readAll()).object();
            projects = db["projects"].toArray();
            cards = db["cards"].toArray();
            if (projects.isEmpty() || !db["cards"].isArray())
                throw std::runtime_error("Invalid projects.json");
            for (int i = 0; i < projects.size(); ++i) {
                auto p = projects.at(i).toObject();
                p.remove("secret");
                p.remove("password");
                p.remove("auto");
                projects[i] = p;
            }
        } else if (f.exists())
            throw std::runtime_error("Cannot read projects.json");
        else {
            projects.append(Obj{{"id", "mac"}, {"name", "Мой компьютер"}, {"folder", "~"}});
            auto add = [&](QString title, QString desc, QString code, QString glyph, bool local) {
                cards.append(Obj{{"id", id()},
                                 {"name", title},
                                 {"desc", desc},
                                 {"code", code},
                                 {"icon", glyph},
                                 {"pid", local ? "mac" : ""}});
            };
            add("Текущая папка", "Показать полный путь", "pwd", "Folder", true);
#ifdef Q_OS_WIN
            add("Содержимое папки", "Включая скрытые файлы", "Get-ChildItem -Force", "Files", true);
            add("Свободное место", "Проверить место на диске", "Get-PSDrive -PSProvider FileSystem",
                "HardDrive", true);
#else
            add("Содержимое папки", "Включая скрытые файлы", "ls -lah", "Files", true);
            add("Свободное место", "Проверить место на диске", "df -h .", "HardDrive", false);
            add("Система", "Узнать версию ядра", "uname -a", "Monitor", false);
#endif
        }
        for (QString kind : {"projects", "cards"}) {
            auto list = definitions(kind);
            for (auto item : kind == "projects" ? projects : cards) {
                auto g = item.toObject();
                QString key = groupId(g);
                if (key.isEmpty())
                    continue;
                bool exists = false;
                for (auto other : list)
                    if (groupId(other.toObject()) == key)
                        exists = true;
                if (!exists)
                    list.append(Obj{{"group", g["group"]},
                                    {"groupId", key},
                                    {"pid", g["pid"]},
                                    {"groupColor", g["groupColor"]}});
            }
            setGroups(kind, list);
        }
    }
    void save() {
        if (loading || active.isEmpty())
            return;
        service->sync(projects);
        db["active"] = active;
        db["projects"] = projects;
        db["cards"] = cards;
        db["outer"] = QString::fromLatin1(outer->saveState().toBase64());
        db["horizontal"] = QString::fromLatin1(horizontal->saveState().toBase64());
        QSaveFile out(file);
        auto bytes = QJsonDocument(db).toJson();
        if (!out.open(QFile::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit())
            QMessageBox::warning(this, "t-launcher", "Не удалось сохранить настройки в " + file);
    }
    void closeEvent(QCloseEvent *) override {
        remember();
        save();
        service->shutdown();
    }
    void remember() {
        auto p = current();
        if (p.isEmpty() || !terminals.contains(active))
            return;
        auto t = terminals[active];
        Arr names;
        for (int i = 0; i < t->count(); ++i)
            names.append(t->tabText(i));
        p["qtTabs"] = names;
        p["qtIndex"] = t->currentIndex();
        if (p["rememberLayout"].toBool()) {
            p["qtExploring"] = exploring.value(active);
            if (auto e = explorers.value(active))
                p["qtExplorer"] = e->view();
            p["qtGroup"] = selected;
            p["qtMode"] = mode;
            if (mode.isEmpty())
                p["qtHeight"] = sessions->height();
        }
        put(projects, p);
    }
    void layoutMode(QString value) {
        mode = value;
        vertical->widget(0)->setVisible(mode != "full");
        auto tabs = terminals.value(active);
        if (!tabs)
            return;
        sessions->setMinimumHeight(1);
        sessions->setMaximumHeight(mode == "small" ? tabs->tabBar()->sizeHint().height() + 8
                                                   : QWIDGETSIZE_MAX);
        if (mode.isEmpty()) {
            int h = current()["rememberLayout"].toBool() ? current()["qtHeight"].toInt(245) : 245;
            vertical->setSizes({qMax(130, vertical->height() - h), h});
        }
    }
    void launch(QTabWidget *tabs, int i, bool connectRemote = false) {
        if (i < 0 || tabs != sessions->currentWidget() || loading)
            return;
        auto p = current();
        auto page = static_cast<QStackedWidget *>(tabs->widget(i));
        auto host = page->property("local").toBool() ? QString() : str(p, "host");
        plug->setVisible(!host.isEmpty());
        plug->setEnabled(page->count() == 1 || page->currentWidget()->property("closed").toBool());
        if (page->count() > 1 || (!host.isEmpty() && !connectRemote))
            return;
        auto folder = page->property("folder").toString();
        if (folder.isEmpty())
            folder = str(p, "folder");
        QStringList args;
        QString marker;
        if (host.isEmpty()) {
            if (folder.isEmpty() || folder == "~")
                folder = QDir::homePath();
            if (folder.startsWith("~/"))
                folder = QDir::homePath() + folder.mid(1);
            if (!QDir(folder).exists()) {
                QMessageBox::warning(this, "Терминал", "Не найдена папка " + folder);
                return;
            }
#ifdef Q_OS_WIN
            args = {"powershell.exe", "-NoLogo"};
#else
            args = {qEnvironmentVariable("SHELL", "/bin/sh"), "-l"};
#endif
        } else {
            if (host.startsWith('-') || host.contains(QRegularExpression("\\s")))
                return;
            args = {"ssh", "-tt", "-o", "ConnectTimeout=15"};
            auto port = p["port"].toVariant().toString();
            if (!port.isEmpty())
                args << "-p" << port;
            auto key = str(p, "key");
            if (!key.isEmpty())
                args << "-i" << key;
            args << "--" << host;
            marker = "777;" + id();
            QString command;
            if (!folder.isEmpty() && folder != "~") {
                bool home = folder.startsWith("~/");
                if (home)
                    folder = folder.mid(2);
                command = ("cd -- " + QString(home ? "$HOME/" : "") + "'" +
                           folder.replace("'", "'\\''") + "' && ");
            }
            args << (command + "printf '\\033]" + marker + "\\007' && exec \"${SHELL:-/bin/sh}\" -i");
            folder.clear();
        }
        auto terminal = new Terminal(args, folder);
        terminal->waiting = marker.toUtf8();
        terminal->setMinimumSize(1, 1);
        tabs->setTabIcon(i, {});
        page->addWidget(terminal);
        page->setCurrentWidget(terminal);
        if (!host.isEmpty())
            plug->setEnabled(false);
        terminal->exited = [this, tabs, page, terminal] {
            if (tabs == sessions->currentWidget() && tabs->currentWidget() == page)
                plug->setEnabled(true);
            terminal->setProperty("closed", true);
            terminal->setToolTip("Сеанс завершён. Откройте новую вкладку.");
            int i = tabs->indexOf(page);
            if (i >= 0)
                tabs->setTabIcon(i, icon("X", "#ff99bd"));
        };
        terminal->setFocus();
    }
    void addTab(QTabWidget *tabs, QString name = {}, QString folder = {}, bool local = false) {
        auto page = new QStackedWidget;
        page->setProperty("folder", folder);
        page->setProperty("local", local);
        auto hint = label("Нажмите «Подключиться», чтобы начать сеанс SSH.", "muted");
        hint->setAlignment(Qt::AlignCenter);
        page->addWidget(hint);
        if (name.isEmpty())
            name = (local || str(current(), "host").isEmpty() ? "Терминал " : "SSH ") +
                   QString::number(tabs->count() + 1);
        int i = tabs->addTab(page, name);
        auto closeButton = button("X", "Закрыть вкладку", [tabs, page] {
            int n = tabs->indexOf(page);
            if (n >= 0)
                tabs->tabCloseRequested(n);
        });
        closeButton->setObjectName("closeTab");
        closeButton->setIconSize({14, 14});
        tabs->tabBar()->setTabButton(i, QTabBar::RightSide, closeButton);
        tabs->setCurrentIndex(i);
        if (!loading)
            launch(tabs, i, !folder.isEmpty() || current()["autoConnect"].toBool());
    }
    QTabWidget *makeTabs() {
        auto tabs = new QTabWidget;
        tabs->setDocumentMode(true);
        tabs->setMovable(true);

        tabs->setMinimumSize(1, 1);
        tabs->tabBar()->setExpanding(false);
        auto tools = new QWidget;
        tools->setStyleSheet("background:#17191f;");
        auto r = new QHBoxLayout(tools);
        r->setContentsMargins(0, 0, 6, 0);
        r->addWidget(button("Plus", "Новая вкладка", [=] { addTab(tabs); }));
        r->addWidget(button("PanelBottomClose", "Свернуть или восстановить терминал",
                            [this] { layoutMode(mode == "small" ? "" : "small"); }));
        r->addWidget(button("Maximize2", "Развернуть или восстановить терминал",
                            [this] { layoutMode(mode == "full" ? "" : "full"); }));
        tabs->setCornerWidget(tools);
        connect(tabs, &QTabWidget::currentChanged, this, [=](int i) { launch(tabs, i); });
        connect(tabs, &QTabWidget::tabCloseRequested, this, [=](int i) {
            auto page = tabs->widget(i);
            tabs->removeTab(i);
            page->deleteLater();
            if (!tabs->count())
                addTab(tabs);
        });
        auto rename = [=](int i) {
            if (i < 0)
                return;
            auto name = QInputDialog::getText(this, "Вкладка терминала", "Название", QLineEdit::Normal,
                                              tabs->tabText(i))
                            .trimmed();
            if (!name.isEmpty())
                tabs->setTabText(i, name);
        };
        connect(tabs, &QTabWidget::tabBarDoubleClicked, this, rename);
        tabs->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(tabs->tabBar(), &QWidget::customContextMenuRequested, this, [=](QPoint pos) {
            int i = tabs->tabBar()->tabAt(pos);
            if (i < 0)
                return;
            QMenu menu(this);
            menu.addAction("Переименовать", [=] { rename(i); });
            menu.addAction("Закрыть", [=] { tabs->tabCloseRequested(i); });
            menu.exec(QCursor::pos());
        });
        sessions->addWidget(tabs);
        terminals[active] = tabs;
        auto p = current();
        for (auto v : p["qtTabs"].toArray())
            addTab(tabs, v.toString());
        if (!tabs->count())
            addTab(tabs);
        tabs->setCurrentIndex(qBound(0, p["qtIndex"].toInt(), tabs->count() - 1));
        return tabs;
    }
    void activate(QString key) {
        if (find(projects, key).isEmpty())
            return;
        remember();
        loading = true;
        active = key;
        auto p = current();
        heading->setText(str(p, "name"));
        address->setText((str(p, "host").isEmpty() ? "Локальный" : str(p, "host")) + " · " +
                         str(p, "folder"));
        auto t = terminals.value(active);
        if (!t)
            t = makeTabs();
        sessions->setCurrentWidget(t);
        selected = p["rememberLayout"].toBool() ? str(p, "qtGroup") : "";
        expanded.clear();
        filters->button(0)->setChecked(true);
        search->clear();
        loading = false;
        service->sync(projects);
        showFiles(exploring.value(active, p["rememberLayout"].toBool() && p["qtExploring"].toBool()));
        refresh();
        layoutMode(p["rememberLayout"].toBool() ? str(p, "qtMode") : "");
        launch(t, t->currentIndex(), p["autoConnect"].toBool());
        save();
    }
    void issue(QString code, bool run) {
        auto tabs = terminals.value(active);
        auto page = static_cast<QStackedWidget *>(tabs->currentWidget());
        if (mode == "small")
            layoutMode("");
        auto term = dynamic_cast<Terminal *>(page->currentWidget());
        if (!term || !term->waiting.isEmpty() || term->property("closed").toBool()) {
            QMessageBox::information(this, "Терминал", "Сначала откройте активный сеанс терминала.");
            return;
        }
        if (code.contains(QRegularExpression("[\\x00-\\x08\\x0b-\\x1f\\x7f]")))
            return;
        term->pasteCommand(code, run);
    }
    void edit(QString kind, Obj item = {}, QString parent = {}, bool folder = false) {
        bool project = kind == "projects";
        bool fresh = str(item, folder ? "groupId" : "id").isEmpty();
        QDialog d(this);
        d.setWindowTitle(folder ? "Группа" : project ? "Проект" : "Команда");
        d.resize(460, 200);
        QFormLayout form(&d);
        form.setVerticalSpacing(12);
        auto field = [&](QString title, QString value) {
            auto line = new QLineEdit(value);
            form.addRow(title, line);
            return line;
        };
        auto name = field("Название", str(item, folder ? "group" : "name"));
        auto scope = fresh ? (project ? QString() : active) : str(item, "pid");
        QLineEdit *host = nullptr, *path = nullptr, *port = nullptr, *key = nullptr, *desc = nullptr;
        QCheckBox *rememberView = nullptr, *automatic = nullptr, *common = nullptr;
        QComboBox *glyph = nullptr;
        QPlainTextEdit *code = nullptr;
        QString color = str(item, folder ? "groupColor" : "color");
        if (!folder && project) {
            host = field("SSH-хост", str(item, "host"));
            host->setPlaceholderText("Пусто для локального проекта");
            port = field("Порт", item["port"].toVariant().toString());
            port->setValidator(new QIntValidator(1, 65535, port));
            key = field("Ключ SSH", str(item, "key"));
            path = field("Рабочая папка", fresh ? "~" : str(item, "folder"));
            automatic = new QCheckBox("Подключаться при открытии");
            automatic->setChecked(item["autoConnect"].toBool());
            form.addRow(automatic);
            rememberView = new QCheckBox("Запоминать вид проекта");
            rememberView->setChecked(item["rememberLayout"].toBool());
            form.addRow(rememberView);
        } else if (!folder) {
            desc = field("Описание", str(item, "desc"));
            code = new QPlainTextEdit(str(item, "code"));
            code->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
            form.addRow("Команда", code);
            glyph = new QComboBox;
            for (QString g : {"Shell", "Folder", "Files", "HardDrive", "Monitor", "GitBranch", "Box",
                              "Cloud", "Database", "Rocket", "Star", "Server", "Globe"})
                glyph->addItem(icon(g), g);
            glyph->setCurrentText(str(item, "icon"));
            form.addRow("Значок", glyph);
        }
        if (!project) {
            common = new QCheckBox("Показывать во всех проектах");
            common->setChecked(scope.isEmpty());
            common->setEnabled(!folder || fresh);
            form.addRow(common);
        }
        if (!project || folder) {
            auto palette = new QHBoxLayout;
            auto swatches = new QButtonGroup(&d);
            for (QString value : {"#bda6ff", "#88c7ff", "#62dbc8", "#a5dc83", "#f5cf76", "#ffab77",
                                  "#ff99bd", "#b5bdcc", ""}) {
                auto b =
                    button("", value, [&, value] { color = value; }, value.isEmpty() ? "Авто" : "");
                b->setCheckable(true);
                swatches->addButton(b);
                if (!value.isEmpty()) {
                    b->setFixedSize(24, 24);
                    b->setStyleSheet(
                        "QPushButton{background:" + value +
                        ";border-radius:12px} QPushButton:checked{border:3px solid white}");
                }
                b->setChecked(value == color);
                palette->addWidget(b);
            }
            form.addRow(folder ? "Цвет группы" : "Цвет команды", palette);
        }
        auto combo = new QComboBox;
        auto populate = [&] {
            combo->clear();
            combo->addItem("Без группы", "");
            for (auto v : definitions(kind)) {
                auto g = v.toObject();
                if (str(g, "pid") != scope)
                    continue;
                QString text = str(g, "group"), ancestor = groupId(g);
                QSet<QString> seen;
                while (!ancestor.isEmpty() && !seen.contains(ancestor)) {
                    seen.insert(ancestor);
                    ancestor = str(group(kind, ancestor), "parent");
                    if (!ancestor.isEmpty())
                        text = str(group(kind, ancestor), "group") + " / " + text;
                }
                if (folder && seen.contains(groupId(item)))
                    continue;
                combo->addItem(text, groupId(g));
            }
            combo->setCurrentIndex(qMax(0, combo->findData(fresh    ? parent
                                                           : folder ? str(item, "parent")
                                                                    : groupId(item))));
        };
        if (!project && fresh && !parent.isEmpty()) {
            scope = str(group(kind, parent), "pid");
            common->setChecked(scope.isEmpty());
        }
        if (common)
            connect(common, &QCheckBox::toggled, &d, [&](bool global) {
                scope = global ? QString() : active;
                populate();
            });
        populate();
        form.addRow(folder ? "Родитель" : "Группа", combo);
        auto actions = new QHBoxLayout;
        bool remove = false;
        if (!fresh) {
            auto del = button(
                "Trash2", "Удалить",
                [&] {
                    if (QMessageBox::question(&d, "Удаление",
                                              folder ? "Удалить группу, сохранив содержимое?"
                                              : project
                                                  ? "Закрыть вкладки и удалить проект с его командами?"
                                                  : "Удалить команду?") == QMessageBox::Yes) {
                        remove = true;
                        d.accept();
                    }
                },
                "Удалить");
            del->setObjectName("danger");
            del->setEnabled(!project || folder || projects.size() > 1);
            actions->addWidget(del);
        }
        actions->addStretch();
        actions->addWidget(button("", "Отмена", [&] { d.reject(); }, "Отмена"));
        auto ok = button(
            "", "Сохранить",
            [&] {
                if (name->text().trimmed().isEmpty() ||
                    (code && code->toPlainText().trimmed().isEmpty())) {
                    QMessageBox::warning(&d, "t-launcher", "Заполните название и команду.");
                    return;
                }
                if (host && (host->text().trimmed().startsWith('-') ||
                             (!port->text().isEmpty() && !port->hasAcceptableInput()))) {
                    QMessageBox::warning(&d, "SSH", "Проверьте хост и порт.");
                    return;
                }
                if (folder)
                    for (auto v : definitions(kind)) {
                        auto g = v.toObject();
                        if (groupId(g) != groupId(item) && str(g, "pid") == scope &&
                            str(g, "parent") == combo->currentData().toString() &&
                            str(g, "group") == name->text().trimmed()) {
                            QMessageBox::warning(&d, "Группа", "Имя уже занято.");
                            return;
                        }
                    }
                d.accept();
            },
            "Сохранить");
        ok->setDefault(true);
        ok->setObjectName("primary");
        actions->addWidget(ok);
        form.addRow(actions);
        if (!d.exec())
            return;
        auto gid = combo->currentData().toString();
        auto &items = project ? projects : cards;
        auto title = name->text().trimmed();
        if (folder) {
            auto uid = fresh ? id() : groupId(item);
            Arr list;
            for (auto v : definitions(kind)) {
                auto g = v.toObject();
                if (groupId(g) == uid)
                    continue;
                if (remove && str(g, "parent") == uid)
                    g["parent"] = str(item, "parent");
                list.append(g);
            }
            if (!remove)
                list.append(Obj{{"group", title},
                                {"groupId", uid},
                                {"groupColor", color},
                                {"pid", scope},
                                {"parent", gid}});
            setGroups(kind, list);
            for (int i = 0; i < items.size(); ++i) {
                auto o = items.at(i).toObject();
                if (groupId(o) != uid)
                    continue;
                o["group"] = remove ? "" : title;
                o["groupId"] = remove ? "" : uid;
                o["groupColor"] = remove ? "" : color;
                items[i] = o;
            }
            if (!project)
                selected = remove ? "" : uid;
        } else {
            if (fresh)
                item["id"] = id();
            auto uid = str(item, "id");
            item["name"] = title;
            item["groupId"] = gid;
            item["group"] = str(group(kind, gid), "group");
            item["groupColor"] = str(group(kind, gid), "groupColor");
            if (project) {
                auto before = item;
                item["host"] = host->text().trimmed();
                item["folder"] = path->text();
                item["port"] = port->text();
                item["key"] = key->text();
                item["autoConnect"] = automatic->isChecked() && !str(item, "host").isEmpty();
                item["rememberLayout"] = rememberView->isChecked();
                bool reset = remove;
                for (QString k : {"host", "folder", "key", "port"})
                    if (str(before, k) != str(item, k))
                        reset = true;
                if (reset && terminals.contains(uid)) {
                    if (!remove &&
                        QMessageBox::question(this, "Проект",
                                              "Закрыть сеансы проекта для смены подключения?") !=
                            QMessageBox::Yes)
                        return;
                    auto old = terminals.take(uid);
                    sessions->removeWidget(old);
                    old->deleteLater();
                }
                if (reset || !rememberView->isChecked()) {
                    item.remove("qtExplorer");
                    item.remove("qtExploring");
                }
                if (reset) {
                    exploring.remove(uid);
                    if (auto e = explorers.take(uid)) {
                        pages->removeWidget(e);
                        e->deleteLater();
                    }
                }
                if (remove) {
                    for (int i = cards.size() - 1; i >= 0; --i)
                        if (cards.at(i)["pid"].toString() == uid)
                            cards.removeAt(i);
                    Arr keep;
                    for (auto g : definitions("cards"))
                        if (g.toObject()["pid"].toString() != uid)
                            keep.append(g);
                    setGroups("cards", keep);
                }
                put(projects, item, remove);
                activate(remove ? projects.first()["id"].toString() : uid);
                return;
            }
            item["code"] = code->toPlainText();
            item["desc"] = desc->text();
            item["icon"] = glyph->currentText();
            item["pid"] = scope;
            item["color"] = color;
            put(cards, item, remove);
            selected = gid;
            filters->button(0)->setChecked(true);
        }
        refresh();
        save();
    }
    void tree(QTreeWidget *view, QString kind) {
        QSignalBlocker guard(view);
        view->clear();
        bool project = kind == "projects";
        QHash<QString, QTreeWidgetItem *> nodes;
        auto root = view->invisibleRootItem();
        nodes[""] = root;
        if (!project) {
            auto all = new QTreeWidgetItem(root, {"Все команды"});
            all->setData(0, Qt::UserRole, "");
            if (selected.isEmpty())
                view->setCurrentItem(all);
        }
        auto list = definitions(kind);
        for (auto v : list) {
            auto g = v.toObject();
            QString pid = str(g, "pid");
            if (!project && !pid.isEmpty() && pid != active)
                continue;
            auto key = groupId(g);
            auto node = new QTreeWidgetItem(root, {str(g, "group")});
            nodes[key] = node;
            node->setData(0, Qt::UserRole, key);
            auto color = tint({}, str(g, "groupColor"));
            node->setIcon(0, icon(!project && pid.isEmpty() ? "Globe" : "Folder", color));
            node->setForeground(0, QColor(color));
            if (!project && selected == key)
                view->setCurrentItem(node);
        }
        for (auto v : list) {
            auto g = v.toObject();
            auto node = nodes.value(groupId(g)), parent = nodes.value(str(g, "parent"));
            if (!node || !parent || parent == root)
                continue;
            bool cycle = false;
            for (auto n = parent; n; n = n->parent())
                if (n == node)
                    cycle = true;
            if (!cycle) {
                root->removeChild(node);
                parent->addChild(node);
            }
        }
        if (project) {
            for (auto v : projects) {
                auto p = v.toObject();
                auto item = new QTreeWidgetItem(nodes.value(groupId(p), root), {str(p, "name")});
                item->setData(0, Qt::UserRole + 1, str(p, "id"));
                item->setIcon(0, icon(str(p, "host").isEmpty() ? "Monitor" : "Server"));
                if (str(p, "id") == active)
                    view->setCurrentItem(item);
            }
        } else {
            if (!nodes.contains(selected)) {
                selected.clear();
                view->setCurrentItem(root->child(0));
            }
            toggleGroups->setVisible(nodes.size() > 1);
            groups->setVisible(nodes.size() > 1 && !db["hideGroups"].toBool());
        }
        for (auto key : nodes.keys())
            if (!key.isEmpty())
                nodes[key]->setExpanded(!db["fold-" + key].toBool());
    }
    void refresh() {
        tree(side, "projects");
        tree(groups, "cards");
        render();
    }
    void bindTree(QTreeWidget *view, QString kind) {
        view->viewport()->setAcceptDrops(true);
        view->viewport()->installEventFilter(this);
        view->setHeaderHidden(true);
        view->setIndentation(12);
        view->setTextElideMode(Qt::ElideRight);
        view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        view->setMinimumWidth(132);
        view->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(view, &QTreeWidget::itemClicked, this, [=](QTreeWidgetItem *n) {
            auto key = n->data(0, Qt::UserRole + 1).toString();
            if (!key.isEmpty()) {
                if (key != active)
                    activate(key);
            } else if (kind == "cards") {
                selected = n->data(0, Qt::UserRole).toString();
                expanded.clear();
                render();
            } else
                n->setExpanded(!n->isExpanded());
        });
        auto fold = [this](QTreeWidgetItem *n) {
            db["fold-" + n->data(0, Qt::UserRole).toString()] = !n->isExpanded();
        };
        connect(view, &QTreeWidget::itemExpanded, this, fold);
        connect(view, &QTreeWidget::itemCollapsed, this, fold);
        connect(view, &QWidget::customContextMenuRequested, this, [=](QPoint point) {
            auto node = view->itemAt(point);
            auto key = node ? node->data(0, Qt::UserRole).toString() : QString();
            auto pid = node ? node->data(0, Qt::UserRole + 1).toString() : QString();
            QMenu menu(this);
            if (!pid.isEmpty())
                menu.addAction("Настройки проекта", [=] { edit(kind, find(projects, pid)); });
            else {
                menu.addAction(kind == "projects" ? "Новый проект" : "Новая команда",
                               [=] { edit(kind, {}, key); });
                menu.addAction(key.isEmpty() ? "Новая группа" : "Новая подгруппа",
                               [=] { edit(kind, {}, key, true); });
                if (!key.isEmpty())
                    menu.addAction("Изменить группу…", [=] { edit(kind, group(kind, key), {}, true); });
            }
            menu.exec(QCursor::pos());
        });
    }
    QFrame *card(Obj c) {
        QString uid = str(c, "id"), code = str(c, "code");
        bool large = expanded == uid;
        auto color = tint(c, str(group("cards", groupId(c)), "groupColor"));
        auto box = new QFrame;
        box->setObjectName("card");
        box->setProperty("uid", uid);
        box->setAcceptDrops(true);
        box->installEventFilter(this);
        box->setProperty("large", large);
        box->setProperty("tint", color);
        box->setMinimumWidth(0);
        box->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        auto layout = new QVBoxLayout(box);
        layout->setContentsMargins(12, 10, 12, 10);
        layout->setSpacing(7);
        auto top = row(layout);
        auto badge = label("");
        auto symbol = str(c, "icon");
        badge->setPixmap(icon(symbol.isEmpty() ? "Shell" : symbol, color).pixmap(19));
        auto rgb = QColor(color);
        auto style = QString("background:rgba(%1,%2,%3,36);border-radius:8px;")
                         .arg(rgb.red())
                         .arg(rgb.green())
                         .arg(rgb.blue());
        badge->setStyleSheet(style);
        badge->setAlignment(Qt::AlignCenter);
        badge->setFixedSize(31, 31);
        top->addWidget(badge);
        auto title = new CardText(str(c, "name"), true, false);
        top->addWidget(title, 1);
        if (str(c, "pid").isEmpty()) {
            auto global = label("");
            global->setToolTip("Общая команда");
            global->setPixmap(icon("Globe", "#939bae").pixmap(15));
            top->addWidget(global);
        }
        top->addWidget(button(large ? "Minimize2" : "Maximize2",
                              large ? "Свернуть карточку" : "Развернуть карточку", [=] {
                                  expanded = large ? "" : uid;
                                  render();
                                  QTimer::singleShot(0, this, [this] {
                                      for (auto frame :
                                           scroll->widget()->findChildren<QFrame *>("card"))
                                          if (frame->property("large").toBool())
                                              scroll->ensureVisible(0, frame->y(), 0, 25);
                                  });
                              }));
        top->addWidget(button("Pencil", "Редактировать", [=] { edit("cards", c); }));
        layout->addStretch();
        if (!large || !str(c, "desc").isEmpty())
            layout->addWidget(new CardText(str(c, "desc"), false, !large));
        auto line = new QFrame;
        line->setObjectName("code");
        auto actions = new QHBoxLayout(line);
        actions->setContentsMargins(10, 5, 5, 5);
        actions->setSpacing(3);
        actions->addWidget(new Preview(code, large), 1);
        actions->addWidget(button("ClipboardPaste", "Вставить", [=] { issue(code, false); }), 0,
                           Qt::AlignTop);
        auto play = button("Play", "Выполнить", [=] { issue(code, true); });
        play->setIcon(icon("Play", color));
        play->setStyleSheet(style);
        actions->addWidget(play, 0, Qt::AlignTop);
        layout->addWidget(line);
        return box;
    }
    QPoint pressed;
    QString dragged, dragKind, dragType;
    void moveItem(QString target, QString parent, bool after) {
        bool project = dragKind == "projects";
        auto list = definitions(dragKind);
        auto &items = project ? projects : cards;
        auto g = group(dragKind, parent);
        bool folder = dragType == "folder";
        Obj item = folder ? group(dragKind, dragged) : find(items, dragged);
        if (item.isEmpty() || dragged == target)
            return;
        if (!parent.isEmpty() && str(g, "pid") != str(item, "pid"))
            return;
        if (folder) {
            QSet<QString> seen{dragged};
            for (auto k = parent; !k.isEmpty(); k = str(group(dragKind, k), "parent")) {
                if (seen.contains(k))
                    return;
                seen.insert(k);
            }
            for (auto v : list) {
                auto o = v.toObject();
                if (groupId(o) != dragged && str(o, "parent") == parent &&
                    str(o, "pid") == str(item, "pid") && str(o, "group") == str(item, "group"))
                    return;
            }
            item["parent"] = parent;
        } else {
            item["groupId"] = parent;
            item["group"] = str(g, "group");
            item["groupColor"] = str(g, "groupColor");
        }
        Arr result;
        bool added = false;
        for (auto v : folder ? list : items) {
            auto other = v.toObject();
            auto uid = folder ? groupId(other) : str(other, "id");
            if (uid == dragged)
                continue;
            if (uid == target && !after)
                result.append(item);
            result.append(other);
            if (uid == target && after)
                result.append(item);
            if (uid == target)
                added = true;
        }
        if (!added)
            result.append(item);
        if (folder)
            setGroups(dragKind, result);
        else
            items = result;
        refresh();
        save();
    }
    bool dragEvent(QObject *obj, QEvent *e) {
        auto w = qobject_cast<QWidget *>(obj);
        auto tree = w == side->viewport() ? side : w == groups->viewport() ? groups : nullptr;
        if (e->type() == QEvent::MouseButtonPress) {
            auto m = static_cast<QMouseEvent *>(e);
            dragged.clear();
            if (m->button() != Qt::LeftButton)
                return false;
            pressed = m->pos();
            dragType = "item";
            dragKind = tree == side ? "projects" : "cards";
            if (tree) {
                if (auto n = tree->itemAt(pressed)) {
                    dragged = n->data(0, Qt::UserRole + 1).toString();
                    if (dragged.isEmpty()) {
                        dragType = "folder";
                        dragged = n->data(0, Qt::UserRole).toString();
                    }
                }
            } else
                dragged = w->property("uid").toString();
        }
        if (e->type() == QEvent::MouseMove && !dragged.isEmpty()) {
            auto m = static_cast<QMouseEvent *>(e);
            if (m->buttons() != Qt::LeftButton ||
                (m->pos() - pressed).manhattanLength() < QApplication::startDragDistance())
                return false;
            QDrag drag(this);
            auto data = new QMimeData;
            data->setData("application/x-t-launcher", dragged.toUtf8());
            drag.setMimeData(data);
            drag.exec(Qt::MoveAction);
            dragged.clear();
            return true;
        }
        if (e->type() != QEvent::DragEnter && e->type() != QEvent::DragMove &&
            e->type() != QEvent::Drop)
            return false;
        auto drop = static_cast<QDropEvent *>(e);
        if (drop->source() != this || dragged.isEmpty() || (tree == side) != (dragKind == "projects") ||
            (!tree && dragType == "folder"))
            return false;
        drop->acceptProposedAction();
        if (e->type() != QEvent::Drop)
            return true;
        QPoint pos = drop->position().toPoint();
        QString target, parent;
        bool after = false;
        if (tree) {
            if (auto n = tree->itemAt(pos)) {
                auto area = tree->visualItemRect(n);
                target = n->data(0, Qt::UserRole + 1).toString();
                parent = n->data(0, Qt::UserRole).toString();
                after = pos.y() > area.center().y();
                if (!target.isEmpty()) {
                    if (dragType == "folder")
                        return true;
                    parent = groupId(find(projects, target));
                } else if (dragType == "folder" &&
                           qAbs(pos.y() - area.center().y()) > area.height() / 4) {
                    target = parent;
                    parent = str(group(dragKind, target), "parent");
                }
            }
        } else {
            target = w->property("uid").toString();
            auto other = find(cards, target);
            if (str(other, "pid") != str(find(cards, dragged), "pid"))
                return true;
            parent = groupId(other);
            after = pos.x() > w->width() / 2;
        }
        moveItem(target, parent, after);
        return true;
    }
    int columnCount() const { return qMax(1, (scroll->viewport()->width() + 13) / 315); }
    bool eventFilter(QObject *obj, QEvent *e) override {
        if (obj != scroll->viewport() && dragEvent(obj, e))
            return true;
        if (obj == scroll->viewport() && e->type() == QEvent::Resize && columns != columnCount())
            QTimer::singleShot(0, this, [this] {
                if (columns != columnCount())
                    render();
            });
        return QWidget::eventFilter(obj, e);
    }
    void render() {
        if (loading)
            return;
        int y = scroll->verticalScrollBar()->value();
        auto content = new QWidget;
        auto grid = new QGridLayout(content);
        grid->setContentsMargins(0, 0, 6, 12);
        grid->setSpacing(12);
        columns = columnCount();
        for (int i = 0; i < columns; ++i)
            grid->setColumnStretch(i, 1);
        int r = 0, col = 0;
        for (auto v : cards) {
            auto c = v.toObject();
            QString pid = str(c, "pid");
            if (!pid.isEmpty() && pid != active)
                continue;
            if (!selected.isEmpty() && groupId(c) != selected)
                continue;
            if (filters->checkedId() == 1 && pid.isEmpty())
                continue;
            if (filters->checkedId() == 2 && !pid.isEmpty())
                continue;
            auto haystack =
                str(c, "name") + " " + str(c, "desc") + " " + str(c, "code") + " " + str(c, "group");
            if (!haystack.contains(search->text(), Qt::CaseInsensitive))
                continue;
            if (str(c, "id") == expanded) {
                if (col) {
                    ++r;
                    col = 0;
                }
                grid->addWidget(card(c), r++, 0, 1, columns);
            } else {
                grid->addWidget(card(c), r, col++);
                if (col == columns) {
                    ++r;
                    col = 0;
                }
            }
        }
        if (!r && !col)
            grid->addWidget(label("Нет команд", "muted"), 0, 0);
        grid->setRowStretch(r + 1, 1);
        if (auto old = scroll->takeWidget())
            old->deleteLater();
        scroll->setWidget(content);
        scroll->verticalScrollBar()->setValue(y);
    }

  public:
    ~Workspace() override {
        if (service)
            service->shutdown();
    }
    Workspace(QString dir, bool test) : file(dir + "/projects.json") {
        setObjectName("window");
        setWindowTitle("t-launcher");
        setWindowIcon(QIcon(":/rocket.png"));
        setStyleSheet(QString::fromUtf8(resource("workspace.qss")));
        setMinimumSize(850, 520);
        resize(1320, 820);
        QDir().mkpath(dir);
        QString source = file;
        if (!test && !QFile::exists(file)) {
#ifdef Q_OS_MACOS
            auto existing = QDir::homePath() + "/Library/Application Support/t-launcher/projects.json";
#elif defined(Q_OS_WIN)
            auto existing = qEnvironmentVariable("APPDATA") + "/t-launcher/projects.json";
#else
            auto existing = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
                            "/t-launcher/projects.json";
#endif
            if (QFile::exists(existing) &&
                QMessageBox::question(nullptr, "t-launcher Qt",
                                      "Скопировать проекты и команды из Electron? Пароли и "
                                      "автоматическое подключение по SSH переноситься не будут.") ==
                    QMessageBox::Yes)
                source = existing;
        }
        load(source);
        if (source != file)
            for (int i = 0; i < projects.size(); ++i) {
                auto p = projects.at(i).toObject();
                p["autoConnect"] = false;
                projects[i] = p;
            }
        auto base = new QVBoxLayout(this);
        base->setContentsMargins(0, 0, 0, 0);
        base->setSpacing(0);
        base->addWidget(outer, 1);
        service = new FileBridge(this, dir);
        auto transfers = new TransferBar(service);
        transfers->refresh = [this](QString projectId) {
            if (auto e = explorers.value(projectId))
                e->refresh();
        };
        base->addWidget(transfers);
        for (auto split : {outer, horizontal, vertical}) {
            split->setHandleWidth(2);
            split->setChildrenCollapsible(false);
        }
        auto left = new QWidget;
        left->setObjectName("sidebar");
        auto leftBox = new QVBoxLayout(left);
        leftBox->setContentsMargins(9, 18, 9, 8);
        auto brand = row(leftBox);
        auto rocket = label("");
        rocket->setPixmap(icon("Rocket", "#91caff").pixmap(32));
        brand->addSpacing(9);
        brand->addWidget(rocket);
        brand->addSpacing(4);
        brand->addWidget(label("t-launcher", "heading"), 1);
        leftBox->addSpacing(16);
        auto projectsBar = row(leftBox);
        projectsBar->addSpacing(9);
        projectsBar->addWidget(label("ПРОЕКТЫ", "muted"), 1);
        projectsBar->addWidget(
            button("FolderPlus", "Новая группа проектов", [this] { edit("projects", {}, {}, true); }));
        projectsBar->addWidget(button("Plus", "Новый проект", [this] { edit("projects"); }));
        leftBox->addWidget(side, 1);
        bindTree(side, "projects");
        bindTree(groups, "cards");
        outer->addWidget(left);
        auto right = new QWidget;
        auto rightBox = new QVBoxLayout(right);
        rightBox->setContentsMargins(0, 0, 0, 0);
        auto header = row(rightBox);
        header->setContentsMargins(12, 12, 16, 9);
        header->addWidget(button("PanelLeft", "Проекты", [=] {
            db["hideSide"] = !left->isHidden();
            left->setVisible(left->isHidden());
        }));
        auto info = new QVBoxLayout;
        info->setSpacing(2);
        for (auto line : {heading, address}) {
            line->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
            info->addWidget(line);
        }
        header->addLayout(info, 1);
        plug = button(
            "Plug", "Подключиться",
            [this] {
                auto tabs = terminals.value(active);
                auto page = static_cast<QStackedWidget *>(tabs->currentWidget());
                if (page->currentWidget()->property("closed").toBool()) {
                    auto old = page->currentWidget();
                    page->removeWidget(old);
                    old->deleteLater();
                }
                if (mode == "small")
                    layoutMode("");
                launch(tabs, tabs->currentIndex(), true);
            },
            "Подключиться");
        header->addWidget(plug);
        header->addWidget(
            button("Settings", "Настройки проекта", [this] { edit("projects", current()); }));
        auto workspace = new QWidget;
        auto stack = new QVBoxLayout(workspace);
        stack->setContentsMargins(0, 0, 0, 0);
        auto switcher = row(stack);
        switcher->setContentsMargins(18, 0, 18, 0);
        commandsButton = button("Shell", "Команды", [this] { showFiles(false); }, "Команды");
        filesButton = button("Folder", "Проводник", [this] { showFiles(true); }, "Проводник");
        for (auto b : {commandsButton, filesButton}) {
            b->setCheckable(true);
            switcher->addWidget(b);
        }
        switcher->addStretch();
        stack->addWidget(pages, 1);
        rightBox->addWidget(vertical, 1);
        auto area = new QWidget;
        auto commands = new QVBoxLayout(area);
        commands->setContentsMargins(18, 8, 14, 6);
        auto tools = row(commands);
        toggleGroups = button("PanelLeft", "Группы команд", [this] {
            db["hideGroups"] = !groups->isHidden();
            groups->setVisible(groups->isHidden());
        });
        tools->addWidget(toggleGroups);
        tools->addWidget(label("Команды", "heading"));
        tools->addStretch();
        search->setPlaceholderText("Поиск команд");
        search->addAction(icon("Search"), QLineEdit::LeadingPosition);
        search->setClearButtonEnabled(true);
        search->setMaximumWidth(260);
        tools->addWidget(search);
        tools->addWidget(
            button("FolderPlus", "Новая группа команд", [this] { edit("cards", {}, selected, true); }));
        auto add = button("", "Новая команда", [this] { edit("cards", {}, selected); }, "＋ Команда");
        add->setObjectName("primary");
        tools->addWidget(add);
        auto filter = row(commands);
        for (QString text : {"Все", "Проект", "Общие"}) {
            auto btn = button("", text, [this] { render(); }, text);
            btn->setCheckable(true);
            filters->addButton(btn, filters->buttons().size());
            filter->addWidget(btn);
        }
        filter->addStretch();
        connect(search, &QLineEdit::textChanged, this, [this] { render(); });
        commands->addWidget(horizontal, 1);
        horizontal->addWidget(groups);
        horizontal->addWidget(scroll);
        scroll->setMinimumWidth(280);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->viewport()->installEventFilter(this);
        pages->addWidget(area);
        vertical->addWidget(workspace);
        vertical->addWidget(sessions);
        outer->addWidget(right);
        outer->setStretchFactor(1, 1);
        horizontal->setStretchFactor(1, 1);
        outer->setSizes({235, 1085});
        horizontal->setSizes({198, 840});
        outer->restoreState(QByteArray::fromBase64(str(db, "outer").toLatin1()));
        horizontal->restoreState(QByteArray::fromBase64(str(db, "horizontal").toLatin1()));
        left->setVisible(!db["hideSide"].toBool());
        auto shortcut = [this](QString key, std::function<void()> action) {
            new QShortcut(QKeySequence(key), this, action);
        };
#ifdef Q_OS_MACOS
        shortcut("Ctrl+T", [this] { addTab(terminals[active]); });
        shortcut("Ctrl+W", [this] {
            auto t = terminals[active];
            t->tabCloseRequested(t->currentIndex());
        });
#else
        shortcut("Ctrl+Shift+T", [this] { addTab(terminals[active]); });
        shortcut("Ctrl+Shift+W", [this] {
            auto t = terminals[active];
            t->tabCloseRequested(t->currentIndex());
        });
#endif
        shortcut("Ctrl+Tab", [this] {
            auto t = terminals[active];
            t->setCurrentIndex((t->currentIndex() + 1) % t->count());
        });
        shortcut("Ctrl+1", [this] {
            if (mode != "full")
                showFiles(false);
        });
        shortcut("Ctrl+2", [this] {
            if (mode != "full")
                showFiles(true);
        });
        auto last = str(db, "active");
        activate(find(projects, last).isEmpty() ? projects.first()["id"].toString() : last);
    }
    int check() {
        auto pump = [] {
            for (int i = 0; i < 10; i++)
                QApplication::processEvents();
        };
        pump();
        if (!terminals.contains(active) || !scroll->widget())
            return 1;
        auto t = terminals[active];
        auto page = static_cast<QStackedWidget *>(t->currentWidget());
        auto terminal = dynamic_cast<Terminal *>(page->currentWidget());
        if (!terminal)
            return 11;
        QElapsedTimer wait;
        wait.start();
#ifdef Q_OS_WIN
        issue("Write-Output ('TL-UI-' + '73429')", true);
#else
        issue("echo TL-UI-''73429", true);
#endif
        while (wait.elapsed() < 6000 && !terminal->text().contains("TL-UI-73429")) {
            QApplication::processEvents();
            QThread::msleep(15);
        }
        if (!terminal->text().contains("TL-UI-73429"))
            return 12;
        addTab(t, "Test");
        t->tabBar()->moveTab(1, 0);
        if (t->tabText(0) != "Test")
            return 2;
        auto session = t->currentWidget();
        auto original = active;
        projects.append(Obj{{"id", "two"}, {"name", "Other"}, {"folder", "~"}});
        activate("two");
        if (terminals[active] == t)
            return 6;
        activate(original);
        if (t->currentWidget() != session)
            return 7;
        auto uid = id();
        setGroups(
            "cards",
            Arr{Obj{{"group", "Build"}, {"groupId", uid}, {"groupColor", "#a5dc83"}, {"pid", active}}});
        auto item = cards.first().toObject();
        item["color"] = "#ff99bd";
        item["groupId"] = uid;
        item["group"] = "Build";
        item["code"] = QString("cd /home/sekir/docker/") + QString(400, 'x') + "\nline2\nline3\nline4";
        item["desc"] =
            QString("Проверить рабочую папку и подготовить окружение перед запуском команды");
        cards[0] = item;
        auto second = cards.at(1).toObject();
        second.remove("desc");
        second["name"] = "Показать содержимое рабочей папки проекта";
        cards[1] = second;
        refresh();
        pump();
        auto first = scroll->widget()->findChild<QFrame *>("card");
        if (!first || first->property("tint").toString() != "#ff99bd")
            return 3;
        auto rowCards = scroll->widget()->findChildren<QFrame *>("card");
        if (columns > 1 &&
            (first->height() != rowCards[1]->height() ||
             first->findChild<QFrame *>("code")->y() != rowCards[1]->findChild<QFrame *>("code")->y()))
            return 13;
        auto shot = qEnvironmentVariable("TL_SHOT");
        if (!shot.isEmpty())
            grab().save(shot + ".compact.png");
        int before = first->height();
        expanded = str(item, "id");
        render();
        pump();
        first = scroll->widget()->findChild<QFrame *>("card");
        if (first->height() <= before || scroll->horizontalScrollBar()->maximum())
            return 4;
        if (auto shot = qEnvironmentVariable("TL_SHOT"); !shot.isEmpty())
            grab().save(shot);
        dragKind = "cards";
        dragType = "item";
        dragged = str(item, "id");
        moveItem("", "", false);
        if (!groupId(find(cards, dragged)).isEmpty())
            return 8;
        moveItem("", uid, false);
        if (str(find(cards, dragged), "color") != "#ff99bd" || groupId(find(cards, dragged)) != uid)
            return 9;
        remember();
        save();
        if (current()["qtTabs"].toArray().at(0).toString() != "Test")
            return 5;
        // Exercise real Qt panes and the same private worker used in packaged builds.
        auto root = QFileInfo(file).absolutePath();
        QDir dir(root);
        dir.mkpath("left/nested");
        dir.mkpath("right");
        QFile source(root + "/left/nested/sample.txt");
        if (!source.open(QFile::WriteOnly) || source.write("sample") != 6)
            return 14;
        source.close();
        auto fixture = current();
        fixture["rememberLayout"] = true;
        fixture["folder"] = root + "/left";
        put(projects, fixture);
        showFiles(true);
        auto browser = explorers[active];
        browser->load(1, root + "/right");
        auto until = [&](auto ready) {
            QElapsedTimer clock;
            clock.start();
            while (clock.elapsed() < 10000) {
                QApplication::processEvents();
                if (ready())
                    return true;
                QThread::msleep(15);
            }
            return false;
        };
        auto lists = browser->findChildren<QListWidget *>();
        if (lists.size() != 2)
            return 15;
        FileList *left = nullptr, *right = nullptr;
        if (!until([&] {
                for (auto list : lists) {
                    auto pane = static_cast<FileList *>(list);
                    if (pane->directory.endsWith("/left"))
                        left = pane;
                    if (pane->directory.endsWith("/right"))
                        right = pane;
                }
                return left && right && left->count() == 1;
            }))
            return 16;
        right->copy(true, {left->item(0)->data(Qt::UserRole).toJsonObject()}, right->directory);
        if (!until([&] {
                return right->count() == 1 && QFile::exists(root + "/right/nested/sample.txt");
            }))
            return 17;
        if (!shot.isEmpty())
            grab().save(shot + ".files.png");
        browser->openPath(left->directory, true);
        if (t->count() != 3 || !t->currentWidget()->property("local").toBool())
            return 18;
        t->setCurrentIndex(0);
        remember();
        save();
        service->shutdown();
        Workspace reopened(QFileInfo(file).absolutePath(), true);
        if (!reopened.exploring.value(active) || !reopened.explorers.contains(active))
            return 19;
        if (reopened.active != active || reopened.terminals[active]->currentWidget() == nullptr ||
            reopened.terminals[active]->tabText(reopened.terminals[active]->currentIndex()) != "Test")
            return 10;
        return 0;
    }
};
} // namespace ui
using ui::Workspace;
