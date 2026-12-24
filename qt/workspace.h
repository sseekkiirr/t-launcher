#pragma once
#include "explorer.h"
#include "markdown.h"
#include "electron-import.h"
#include "ssh-errors.h"
#include "project-options.h"
#include "transfers.h"

namespace ui {
class Workspace : public QWidget {
    FileBridge *service = nullptr;
    QStackedWidget *pages = new QStackedWidget;
    QHash<QString, Explorer *> explorers;
    QHash<QString, bool> exploring;
    TransferPage *transfers = nullptr;
    QPushButton *queueButton = nullptr;
    QSet<QString> queueViews;
    QPushButton *filesButton = nullptr, *commandsButton = nullptr;
    QLabel *brandIcon = nullptr;
    QPushButton *sideSwitch = nullptr;
    QList<QShortcut *> shortcuts;
    Obj keys;
    QString tip(QString title, QString key) const {
        auto v = native(str(keys, key));
        return v.isEmpty() ? title : title + " · " + v;
    }
    void hints() {
        static const QMap<QString, QString> names = {
            {"Проекты", "projects"},
            {"Группы команд", "commands"},
            {"Настройки приложения", "settings"},
            {"Свернуть или восстановить терминал", "collapse"},
            {"Развернуть или восстановить терминал", "expand"},
            {"Новая вкладка", "newTab"},
            {"Закрыть вкладку", "closeTab"},
            {"Команды", "showCommands"},
            {"Проводник", "showExplorer"}};
        for (auto b : findChildren<QPushButton *>()) {
            auto label = b->accessibleName();
            if (names.contains(label))
                b->setToolTip(tip(label, names.value(label)));
        }
        for (auto t : terminals)
            for (int i = 0; i < t->count(); ++i)
                t->setTabToolTip(i, tip("Предыдущая вкладка", "previousTab") + "\n" +
                                        tip("Следующая вкладка", "nextTab"));
    }
    Arr orderedProjects() const {
        Arr result;
        // The iterator includes descendants of collapsed groups.
        for (QTreeWidgetItemIterator it(side); *it; ++it) {
            auto uid = (*it)->data(0, Qt::UserRole + 1).toString();
            if (uid.isEmpty())
                continue;
            QStringList path;
            for (auto node = *it; node; node = node->parent())
                path.prepend(node->text(0));
            result.append(Obj{{"id", uid}, {"name", path.join(" › ")}});
        }
        return result;
    }
    void invoke(QString key) {
        auto t = terminals.value(active);
        if (!t)
            return;
        if (key == "settings")
            preferences();
        else if (key.startsWith("project:"))
            activate(key.mid(8));
        else if (key == "previousProject" || key == "nextProject") {
            const auto order = orderedProjects();
            int n = order.size();
            for (int i = 0; i < n; ++i)
                if (order.at(i)["id"] == active) {
                    activate(order.at((i + n + (key == "nextProject" ? 1 : -1)) % n)["id"]
                                 .toString());
                    break;
                }
        } else if (key == "projects")
            sideSwitch->click();
        else if (key == "commands") {
            if (!exploring.value(active) && mode != "full" && toggleGroups->isVisible())
                toggleGroups->click();
        } else if (key == "collapse")
            layoutMode(mode == "small" ? "" : "small");
        else if (key == "expand")
            layoutMode(mode == "full" ? "" : "full");
        else if (key == "showCommands" || key == "showExplorer") {
            if (mode != "full")
                showFiles(key == "showExplorer");
        } else if (key == "closeTab")
            t->tabCloseRequested(t->currentIndex());
        else {
            if (mode == "small")
                layoutMode("");
            if (key == "newTab")
                addTab(t);
            else
                t->setCurrentIndex((t->currentIndex() + t->count() + (key == "nextTab" ? 1 : -1)) %
                                   t->count());
        }
    }
    void bindKeys() {
        for (auto b : shortcuts) {
            b->setEnabled(false);
            b->deleteLater();
        }
        shortcuts.clear();
        keys = bindings(projects, db["shortcuts"].toObject());
        db["shortcuts"] = keys;
        for (auto key : keys.keys()) {
            auto seq = QKeySequence(str(keys, key));
            if (seq.isEmpty())
                continue;
            auto sc = new QShortcut(seq, this, [this, key] {
                if (!QApplication::activeModalWidget())
                    invoke(key);
            });
            sc->setAutoRepeat(false);
            shortcuts << sc;
        }
        hints();
    }
    void themes() {
        for (auto it = terminals.begin(); it != terminals.end(); ++it) {
            auto p = find(projects, it.key());
            for (auto w : it.value()->findChildren<QWidget *>())
                if (auto term = dynamic_cast<Terminal *>(w))
                    term->applyTheme(str(p, "terminalTheme"));
        }
    }
    void apply(QString color, QString style) {
        accent = displayed(color);
        syntax = theme("syntax", style)["id"].toString();
        ink = colors("syntax", syntax, "colors");
        setStyleSheet(sheet(QString::fromUtf8(resource("workspace.qss"))));
        if (brandIcon) {
            brandIcon->setPixmap(icon("Rocket", accent).pixmap(32));
            themes();
            render();
        }
    }
    void about(QWidget *parent, bool check = false) {
        aboutQtBuild(
            parent, db.value("checkOnStartup").toBool(true),
            [this](bool enabled) {
                db["checkOnStartup"] = enabled;
                save();
            },
            check);
    }
    void preferences() {
        if (QApplication::activeModalWidget())
            return;
        Preferences dialog(
            this, db, orderedProjects(), [this](QString a, QString t) { apply(a, t); },
            [this](QWidget *w) { about(w); });
        if (dialog.exec()) {
            db["accent"] = dialog.color;
            db["commandSyntaxTheme"] = dialog.syntaxName;
            db["shortcuts"] = dialog.keys;
            db["localCredentialId"] = dialog.localCredentialId;
            updatePasswordButton();
            bindKeys();
            save();
        }
        apply(str(db, "accent"), str(db, "commandSyntaxTheme"));
        refresh();
    }

    QPushButton *descriptionButton = nullptr;
    QSet<QString> descriptionViews;
    QHash<QString, QWidget *> descriptions;
    void showDescription() {
        queueViews.remove(active);
        descriptionViews.insert(active);
        commandsButton->setChecked(false);
        filesButton->setChecked(false);
        queueButton->setChecked(false);
        descriptionButton->setChecked(true);
        if (!descriptions.contains(active)) {
            auto page = new QWidget;
            auto layout = new QVBoxLayout(page);
            auto text = new QPlainTextEdit(str(current(), "description"));
            auto tools = row(layout);
            auto edit = new QPushButton("Редактировать описание");
            auto commit = new QPushButton("Сохранить");
            commit->setObjectName("saveDescription");
            auto cancel = new QPushButton("Отмена");
            for (auto b : {edit, commit, cancel})
                tools->addWidget(b);
            tools->addStretch();
            auto toggle = new QPushButton("Предпросмотр");
            toggle->setCheckable(true);
            toggle->setChecked(true);
            tools->addWidget(toggle);
            auto toolbar = markdownTools(text);
            layout->addWidget(toolbar);
            auto split = new QSplitter;
            split->setChildrenCollapsible(false);
            auto preview = new MarkdownView;
            split->addWidget(text);
            split->addWidget(preview);
            auto balance = [=] {
                if (split->sizes().contains(0))
                    split->setSizes({400, 400});
            };
            layout->addWidget(split, 1);
            auto refresh = [=] { preview->renderText(text->toPlainText()); };
            connect(text, &QPlainTextEdit::textChanged, page, [=] {
                if (toggle->isChecked())
                    refresh();
            });
            connect(toggle, &QPushButton::toggled, page, [=](bool visible) {
                preview->setVisible(visible);
                if (visible) {
                    balance();
                    refresh();
                }
            });
            auto add = new QPushButton("Добавить описание");
            add->setObjectName("addDescription");
            layout->addWidget(add, 1, Qt::AlignCenter);
            auto display = [=](bool editing) {
                bool empty = text->toPlainText().trimmed().isEmpty();
                add->setVisible(!editing && empty);
                edit->setVisible(!editing && !empty);
                commit->setVisible(editing);
                cancel->setVisible(editing);
                toolbar->setVisible(editing);
                toggle->setVisible(editing);
                split->setVisible(editing || !empty);
                preview->setVisible(!editing || toggle->isChecked());
                text->setVisible(editing);
                if (editing && toggle->isChecked())
                    balance();
                refresh();
                text->setReadOnly(!editing);
                if (editing)
                    text->setFocus();
            };
            for (auto b : {edit, add})
                connect(b, &QPushButton::clicked, page, [=] { display(true); });
            connect(cancel, &QPushButton::clicked, page, [=] {
                text->setPlainText(str(current(), "description"));
                display(false);
            });
            connect(commit, &QPushButton::clicked, page, [=] {
                auto p = current();
                p["description"] = text->toPlainText();
                put(projects, p);
                save();
                display(false);
            });
            display(false);
            descriptions.insert(active, page);
            pages->addWidget(page);
        }
        pages->setCurrentWidget(descriptions.value(active));
    }
    void showQueue() {
        descriptionViews.remove(active);
        descriptionButton->setChecked(false);
        queueViews.insert(active);
        filesButton->setChecked(false);
        commandsButton->setChecked(false);
        queueButton->setChecked(true);
        pages->setCurrentWidget(transfers);
    }
    void showFiles(bool on) {
        descriptionViews.remove(active);
        descriptionButton->setChecked(false);
        queueViews.remove(active);
        queueButton->setChecked(false);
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
    struct CommandView {
        QString query, group, card;
        int filter = 1;
    };
    QHash<QString, CommandView> commandViews;
    Obj db;
    Arr projects, cards;
    QTreeWidget *side = new NavigationTree, *groups = new NavigationTree;
    QLineEdit *search = new QLineEdit;
    QScrollArea *scroll = new QScrollArea;
    QSplitter *outer = new QSplitter, *horizontal = new QSplitter,
              *vertical = new QSplitter(Qt::Vertical);
    QStackedWidget *sessions = new QStackedWidget;
    QHash<QString, QTabWidget *> terminals;
    QLabel *heading = label("", "heading"), *address = label("", "muted");
    QPushButton *dualButton = nullptr;
    QWidget *contextBar = new QWidget, *infoDivider = new QWidget;
    void updateDivider() {
        bool needsDivider = heading->sizeHint().width() + 24 >= heading->width() ||
                    address->sizeHint().width() + 24 >= address->width();
        infoDivider->setStyleSheet(needsDivider ? "background:rgba(181,189,204,55)" : "background:transparent");
    }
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
            for (int i = 0; i < cards.size(); ++i) {
                auto card = cards.at(i).toObject();
                card.remove("validateSudo");
                cards[i] = card;
            }
            if (projects.isEmpty() || !db["cards"].isArray())
                throw std::runtime_error("Invalid projects.json");
            for (int i = 0; i < projects.size(); ++i) {
                auto p = projects.at(i).toObject();
                p.remove("secret");
                p.remove("password");
                p.remove("auto");
                p.remove("useSudo");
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
        Arr rows;
        for (int i = 0; i < t->count(); ++i) {
            auto page = t->widget(i);
            Obj tab{{"name", page->property("customName").toString()},
                    {"number", page->property("tabNumber").toInt()}};
            auto local = t->widget(i)->property("local");
            if (local.isValid())
                tab["local"] = local.toBool();
            rows.append(tab);
        }
        p["qtTabs"] = rows;
        p["qtIndex"] = t->currentIndex();
        p["qtSidebar"] = QString::fromLatin1(horizontal->saveState().toBase64());
        p["qtHideGroups"] = hideGroups;
        if (mode.isEmpty() && sessions->isVisible())
            t->setProperty("normalHeight", sessions->height());
        if (p["rememberLayout"].toBool()) {
            p["qtQueue"] = queueViews.contains(active);
            p["qtExploring"] = exploring.value(active);
            if (auto e = explorers.value(active))
                p["qtExplorer"] = e->view();
            p["qtGroup"] = selected;
            p["qtMode"] = mode;
            p["qtHeight"] = t->property("normalHeight").toInt();
        }
        put(projects, p);
    }
    bool hideGroups = false;
    QByteArray initialSidebar;
    void layoutMode(QString value, bool restoring = false) {
        auto tabs = terminals.value(active);
        if (!tabs)
            return;
        if (!restoring && mode.isEmpty() && sessions->isVisible())
            tabs->setProperty("normalHeight", sessions->height());
        mode = value;
        tabs->setProperty("terminalMode", mode);
        const bool collapsed = mode == "small";
        auto collapse = tabs->cornerWidget()->findChild<QPushButton *>("collapseTerminal");
        collapse->setIcon(icon(collapsed ? "PanelBottomOpen" : "PanelBottomClose"));
        // Hide the actual pages before reducing the pane so the PTY keeps its grid.
        auto stack = tabs->currentWidget() ? tabs->currentWidget()->parentWidget() : nullptr;
        if (collapsed && stack)
            stack->hide();
        vertical->widget(0)->setVisible(mode != "full");
        vertical->handle(1)->setEnabled(!collapsed);
        if (collapsed) {
            int strip = qMax(tabs->tabBar()->sizeHint().height(),
                             tabs->cornerWidget()->sizeHint().height()) + 2;
            sessions->setFixedHeight(strip);
            vertical->setSizes({qMax(1, vertical->height() - vertical->handleWidth() - strip), strip});
        } else {
            sessions->setMaximumHeight(QWIDGETSIZE_MAX);
            sessions->setMinimumHeight(130);
        }
        vertical->refresh();
        if (mode.isEmpty()) {
            int h = qMax(130, tabs->property("normalHeight").toInt());
            vertical->setSizes({qMax(1, vertical->height() - vertical->handleWidth() - h), h});
        }
        if (!collapsed && stack)
            stack->show();
    }
    static QString passwordKey(const Obj &project, bool localTab, const QString &common) {
        const auto own = str(project, "credentialId");
        if (!str(project, "host").isEmpty() && !localTab)
            return own;
#ifdef Q_OS_WIN
        return {};
#else
        return common;
#endif
    }
    Terminal *passwordTarget(QString &token) const {
        auto tabs = terminals.value(active);
        if (!tabs || sessions->currentWidget() != tabs)
            return nullptr;
        auto page = qobject_cast<QStackedWidget *>(tabs->currentWidget());
        if (!page || !page->property("local").isValid())
            return nullptr;
        auto term = dynamic_cast<Terminal *>(page->currentWidget());
        if (!term || term->property("closed").toBool() || !term->waiting.isEmpty())
            return nullptr;
        token = passwordKey(current(), page->property("local").toBool(), str(db, "localCredentialId"));
        return QUuid(token).isNull() ? nullptr : term;
    }
    int passwordRequest = 0;
    void updatePasswordButton() {
        ++passwordRequest;
        auto tabs = terminals.value(active);
        if (!tabs || !tabs->cornerWidget())
            return;
        auto key = tabs->cornerWidget()->findChild<QPushButton *>("insertSudo");
        QString token;
        key->setVisible(passwordTarget(token) != nullptr);
        key->setEnabled(true);
        key->setToolTip(token == str(db, "localCredentialId")
            ? "Вставить локальный пароль sudo и нажать Enter"
            : "Вставить пароль sudo проекта и нажать Enter");
    }
    void insertPassword() {
        QString token;
        auto term = passwordTarget(token);
        if (!term)
            return;
        if (mode == "small")
            layoutMode("");
        const int request = ++passwordRequest;
        terminals.value(active)->cornerWidget()->findChild<QPushButton *>("insertSudo")->setEnabled(false);
        lookupSudo(term, token, [this, request, token, term](QByteArray secret) {
            QString now;
            if (request != passwordRequest || passwordTarget(now) != term || now != token) {
                secret.fill(0);
                return;
            }
            updatePasswordButton();
            const bool missing = secret.isEmpty();
            const bool ok = term->insertSecret(secret);
            secret.fill(0);
            if (!ok)
                QMessageBox::warning(this, "Пароль sudo", missing
                    ? "Не удалось получить пароль. Проверьте системное хранилище или сохраните пароль заново."
                    : "Не удалось вставить пароль. Проверьте вкладку и повторите попытку.");
        });
    }
    // Prefer a connecting session, then a live one, then an idle SSH tab.
    static int sshTarget(QTabWidget *tabs) {
        int best = -1, priority = 0;
        for (int i = 0; tabs && i < tabs->count(); ++i) {
            auto page = static_cast<QStackedWidget *>(tabs->widget(i));
            auto local = page->property("local");
            if (!local.isValid() || local.toBool())
                continue;
            auto term = dynamic_cast<Terminal *>(page->currentWidget());
            int rank = term && !term->property("closed").toBool()
                           ? (term->connected.isValid() ? 3 : 4)
                           : (page->property("pending").toBool() ? 2 : 1);
            if (rank > priority || (rank == priority && i == tabs->currentIndex())) {
                best = i;
                priority = rank;
            }
        }
        return best;
    }
    void connectionStatus(QTreeWidgetItem *item, QTabWidget *tabs) {
        auto control = static_cast<ConnectionButton *>(side->itemWidget(item, 1));
        if (!control) {
            control = new ConnectionButton;
            auto key = item->data(0, Qt::UserRole + 1).toString();
            connect(control, &QPushButton::clicked, this, [this, key] {
                if (active != key)
                    activate(key, false, false);
                auto tabs = terminals.value(key);
                if (!tabs)
                    return;
                int index = sshTarget(tabs);
                if (index < 0)
                    addTab(tabs);
                else
                    tabs->setCurrentIndex(index);
                plug->click();
            });
            side->setItemWidget(item, 1, control);
        }
        int index = sshTarget(tabs);
        auto page = index < 0 ? nullptr : static_cast<QStackedWidget *>(tabs->widget(index));
        auto term = page ? dynamic_cast<Terminal *>(page->currentWidget()) : nullptr;
        bool live = term && !term->property("closed").toBool();
        control->status(live && term->connected.isValid(),
                        (live && !term->connected.isValid()) || (page && page->property("pending").toBool()));
    }
    void updateStatus(QTabWidget *tabs) {
        if (!tabs->property("remote").toBool())
            return;
        auto uid = terminals.key(tabs);
        if (uid.isEmpty())
            return;
        for (QTreeWidgetItemIterator it(side); *it; ++it)
            if ((*it)->data(0, Qt::UserRole + 1).toString() == uid)
                connectionStatus(*it, tabs);
    }
    void plugState(QTabWidget *tabs, QStackedWidget *page) {
        updateStatus(tabs);
        if (sessions->currentWidget() != tabs || tabs->currentWidget() != page)
            return;
        updatePasswordButton();
        auto local = page->property("local");
        plug->setVisible(!str(current(), "host").isEmpty() && local.isValid() && !local.toBool());
        plug->setText(page->property("pending").toBool()                   ? "Отменить повтор"
                      : page->count() == 1                                 ? "Подключиться"
                      : page->currentWidget()->property("closed").toBool() ? "Повторить"
                                                                           : "Отключить");
    }
    void launch(QTabWidget *tabs, int i, bool connectRemote = false, bool retry = false) {
        if (i < 0 || (!retry && (tabs != sessions->currentWidget() || loading)))
            return;
        auto uid = terminals.key(tabs);
        auto p = find(projects, uid);
        if (p.isEmpty())
            return;
        auto page = static_cast<QStackedWidget *>(tabs->widget(i));
        auto host = page->property("local").toBool() ? QString() : str(p, "host");
        plugState(tabs, page);
        if (!page->property("local").isValid() || page->count() > 1 ||
            (!host.isEmpty() && !connectRemote))
            return;
        auto folder = page->property("folder").toString();
        if (folder.isEmpty())
            folder = page->property("local").toBool() && !str(p, "host").isEmpty()
                         ? str(p, "localFolder") : str(p, "folder");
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
            args = {"powershell.exe", "-NoLogo", "-NoExit", "-Command",
                    "$global:tlPrompt = $function:prompt; function global:prompt { "
                    "if ($pwd.Provider.Name -eq 'FileSystem') { "
                    "[Console]::Write(([char]27).ToString() + ']7;' + ([uri]$pwd.Path).AbsoluteUri + [char]7) }; "
                    "& $global:tlPrompt }"};
#else
            args = {qEnvironmentVariable("SHELL", "/bin/sh"), "-l"};
#endif
        } else {
            if (!host.contains(QRegularExpression("\\A(?!-)[a-zA-Z0-9_.@:-]+\\z")))
                return;
            args = {"ssh", "-tt", "-o", "ConnectTimeout=15", "-o", "ServerAliveInterval=20"};
            auto port = p["port"].toVariant().toString();
            if (!port.isEmpty())
                args << "-p" << port;
            auto key = str(p, "key");
            if (!key.isEmpty())
                args << "-i" << key;
            args << "--" << host;
            marker = "777;" + id();
            QString command = "cd -- " + shellDirectory(folder) + " || exit 72; ";
            // Preserve any existing prompt hook. Bash runs this before each prompt.
            command += "if [ -z \"$PROMPT_COMMAND\" ]; then export PROMPT_COMMAND=" +
                       shellQuote("printf '\\033]7;file://t-launcher%s\\007' \"$PWD\"") + "; fi; ";
            args << (command + "printf '\\033]" + marker +
                     "\\007' && exec \"${SHELL:-/bin/sh}\" -i");
            folder.clear();
        }
        auto terminal = new Terminal(args, folder);
        terminal->lastDirectory = host.isEmpty() ? folder : page->property("folder").toString();
        if (terminal->lastDirectory.isEmpty())
            terminal->lastDirectory = str(p, "folder");
        terminal->applyTheme(str(p, "terminalTheme"));
        terminal->waiting = marker.toUtf8();
        terminal->onConnected = [=] { plugState(tabs, page); };
        terminal->setMinimumSize(1, 1);
        tabs->setTabIcon(i, {});
        page->addWidget(terminal);
        page->setCurrentWidget(terminal);
        plugState(tabs, page);
        terminal->exited = [=] {
            terminal->setProperty("closed", true);
            int index = tabs->indexOf(page);
            if (index < 0 || page->currentWidget() != terminal)
                return;
            tabs->setTabIcon(index, icon("X", "#ff99bd"));
            plugState(tabs, page);
            if (host.isEmpty()) {
                terminal->setToolTip("Сеанс завершён. Откройте новую вкладку.");
                return;
            }
            bool lost = terminal->connected.isValid();
            auto status = terminal->exitCode();
            if (lost && status != 255) {
                terminal->message("[SSH завершён]");
                return;
            }
            if (!lost && status == 72) {
                terminal->message("[Не удалось открыть рабочую папку. Проверьте путь и права доступа.]");
                return;
            }
            auto diagnosis = lost ? ssh::Diagnosis{"Связь прервана. Проверьте сеть и VPN.", true}
                                  : ssh::diagnose(QString::fromUtf8(terminal->received));
            if (diagnosis.hint.isEmpty())
                diagnosis.hint = "Не удалось открыть сеанс. Проверьте сообщение SSH выше.";
            terminal->message(QString("[SSH · код %1 · %2]").arg(status).arg(diagnosis.hint));
            int attempts = page->property("attempts").toInt();
            if (lost && terminal->connected.elapsed() >= 30000)
                attempts = 0;
            if (!find(projects, uid)["autoReconnect"].toBool() || attempts >= 3 ||
                status != 255 || !diagnosis.network || (!lost && !attempts))
                return;
            int delay = 3 << attempts;
            page->setProperty("attempts", attempts + 1);
            page->setProperty("pending", true);
            plugState(tabs, page);
            terminal->message(
                QString("[Переподключение через %1 с · %2/3]").arg(delay).arg(attempts + 1));
            QTimer::singleShot(delay * 1000, terminal, [=] {
                if (!page->property("pending").toBool() || tabs->indexOf(page) < 0 ||
                    terminals.value(uid) != tabs || page->currentWidget() != terminal)
                    return;
                page->setProperty("pending", false);
                plugState(tabs, page);
                if (!find(projects, uid)["autoReconnect"].toBool())
                    return;
                page->removeWidget(terminal);
                terminal->deleteLater();
                launch(tabs, tabs->indexOf(page), true, true);
            });
        };
        if (tabs == sessions->currentWidget() && page == tabs->currentWidget() && !retry)
            terminal->setFocus();
    }
    static QString tabPrefix(bool remote, QVariant local) {
        return !local.isValid() ? "Вкладка " : remote && !local.toBool() ? "SSH " : "Терминал ";
    }
    static int nextNumber(QTabWidget *tabs) {
        QSet<int> used;
        for (int i = 0; i < tabs->count(); ++i)
            used.insert(tabs->widget(i)->property("tabNumber").toInt());
        int n = 1;
        while (used.contains(n))
            ++n;
        return n;
    }
    static QString automaticName(QTabWidget *tabs, QWidget *page) {
        return tabPrefix(tabs->property("remote").toBool(), page->property("local")) +
               QString::number(page->property("tabNumber").toInt());
    }
    static void setTabName(QTabWidget *tabs, int index, QString name) {
        auto page = tabs->widget(index);
        if (!page)
            return;
        name = name.trimmed();
        page->setProperty("customName", name);
        tabs->setTabText(index, name.isEmpty() ? automaticName(tabs, page) : name);
    }
    static void normalizeSingleTab(QTabWidget *tabs) {
        if (tabs->count() == 1) {
            auto page = tabs->widget(0);
            page->setProperty("tabNumber", 1);
            setTabName(tabs, 0, page->property("customName").toString());
        }
    }
    void addTab(QTabWidget *tabs, QString name = {}, QString folder = {}, QVariant local = false,
                bool select = true, int number = 0) {
        auto page = new QStackedWidget;
        page->setProperty("folder", folder);
        page->setProperty("local", local);
        page->setProperty("tabNumber", number > 0 ? number : nextNumber(tabs));
        page->setProperty("customName", name);
        auto hint = label("Нажмите «Подключиться», чтобы начать сеанс SSH.", "muted");
        hint->setAlignment(Qt::AlignCenter);
        if (local.isValid()) {
            page->addWidget(hint);
        } else {
            // Older profiles stored names only. A custom title cannot identify the machine.
            auto choice = new QWidget;
            auto box = new QVBoxLayout(choice);
            box->setContentsMargins(0, 0, 0, 0);
            box->addStretch();
            box->addWidget(label("Для этой вкладки не сохранён тип подключения.",
                                 "muted"), 0, Qt::AlignCenter);
            auto actions = row(box);
            actions->addStretch();
            for (bool here : {true, false}) {
                QString text = here ? "Открыть локально" : "Подключиться по SSH";
                actions->addWidget(button("", text, [=] {
                    if (tabs != sessions->currentWidget() || tabs->currentWidget() != page)
                        return;
                    page->setProperty("local", here);
                    setTabName(tabs, tabs->indexOf(page), page->property("customName").toString());
                    page->removeWidget(choice);
                    choice->deleteLater();
                    page->addWidget(hint);
                    remember();
                    save();
                    launch(tabs, tabs->indexOf(page), true);
                }, text));
            }
            actions->addStretch();
            box->addStretch();
            hint->setParent(page);
            hint->hide();
            page->addWidget(choice);
        }
        int i = tabs->addTab(page, name.isEmpty() ? automaticName(tabs, page) : name);
        auto closeButton = button("X", "Закрыть вкладку", [tabs, page] {
            int n = tabs->indexOf(page);
            if (n >= 0)
                tabs->tabCloseRequested(n);
        });
        closeButton->setObjectName("closeTab");
        closeButton->setIconSize({14, 14});
        tabs->tabBar()->setTabButton(i, QTabBar::RightSide, closeButton);
        if (select)
            tabs->setCurrentIndex(i);
        hints();
        if (!loading)
            launch(tabs, i, !folder.isEmpty());
    }
    QTabWidget *makeTabs() {
        auto tabs = new QTabWidget;
        tabs->setDocumentMode(false);
        tabs->tabBar()->setDrawBase(false);
        tabs->setProperty("remote", !str(current(), "host").isEmpty());
        tabs->setMovable(true);

        tabs->setMinimumSize(1, 1);
        tabs->tabBar()->setExpanding(false);
        auto tools = new QWidget;
        tools->setObjectName("terminalTools");
        auto r = new QHBoxLayout(tools);
        r->setContentsMargins(0, 0, 6, 0);
        r->addWidget(button("Plus", "Новая вкладка", [=] { addTab(tabs); }));
        auto key = button("Key", "Вставить пароль sudo и нажать Enter", [this] { insertPassword(); });
        key->setObjectName("insertSudo");
        key->hide();
        r->addWidget(key);
        for (int i : {0, 1}) {
            auto open = button(i ? "OpenRight" : "OpenLeft",
                               i ? "Открыть в правом проводнике" : "Открыть в левом проводнике",
                               [=] {
                auto page = qobject_cast<QStackedWidget *>(tabs->currentWidget());
                auto term = page ? dynamic_cast<Terminal *>(page->currentWidget()) : nullptr;
                if (!term || term->property("closed").toBool() || !term->waiting.isEmpty())
                    return;
                bool local = !tabs->property("remote").toBool() || page->property("local").toBool();
                auto path = local ? term->pty.workingDirectory() : QString();
                if (path.isEmpty())
                    path = term->lastDirectory;
#ifdef Q_OS_WIN
                if (local && path.size() > 2 && path.startsWith('/') && path.at(2) == ':')
                    path.remove(0, 1);
#endif
                if (mode == "full")
                    layoutMode("");
                showFiles(true);
                auto explorer = explorers.value(active);
                explorer->openDirectory(i, local, path.isEmpty() ? "~" : path);
                dualButton->setChecked(explorer->dualPane());
            });
            open->setObjectName(i ? "openRight" : "openLeft");
            r->addWidget(open);
        }
        auto collapse = button("PanelBottomClose", "Свернуть или восстановить терминал",
                            [this] { layoutMode(mode == "small" ? "" : "small"); });
        collapse->setObjectName("collapseTerminal");
        r->addWidget(collapse);
        r->addWidget(button("Maximize2", "Развернуть или восстановить терминал",
                            [this] { layoutMode(mode == "full" ? "" : "full"); }));
        tabs->setCornerWidget(tools);
        connect(tabs, &QTabWidget::currentChanged, this, [=](int i) { launch(tabs, i); });
        connect(tabs, &QTabWidget::tabCloseRequested, this, [=](int i) {
            auto page = tabs->widget(i);
            tabs->removeTab(i);
            updateStatus(tabs);
            page->deleteLater();
            if (!tabs->count())
                addTab(tabs);
            else
                normalizeSingleTab(tabs);
        });
        auto rename = [=](int i) {
            if (i < 0)
                return;
            auto page = tabs->widget(i);
            QInputDialog dialog(this);
            dialog.setWindowTitle("Переименовать вкладку");
            dialog.setLabelText("Оставьте поле пустым для названия «" +
                                automaticName(tabs, page) + "»");
            dialog.setTextValue(page->property("customName").toString());
            dialog.setOkButtonText("Сохранить");
            dialog.setCancelButtonText("Отмена");
            if (dialog.exec() == QDialog::Accepted)
                setTabName(tabs, tabs->indexOf(page), dialog.textValue());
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
        struct SavedTab {
            QString name;
            QVariant local;
            int number;
        };
        QList<SavedTab> rows;
        QSet<int> reserved;
        for (auto v : p["qtTabs"].toArray()) {
            auto tab = v.toObject();
            QVariant local;
            if (tab["local"].isBool())
                local = tab["local"].toBool();
            else if (str(p, "host").isEmpty())
                local = false;
            QString name = v.isString() ? v.toString() : str(tab, "name");
            int number = tab["number"].toInt();
            // Older Qt profiles stored only the displayed title. Never infer the host from it.
            if (number <= 0 && local.isValid()) {
                auto prefix = tabPrefix(tabs->property("remote").toBool(), local);
                int suffix = name.mid(prefix.size()).toInt();
                if (suffix > 0 && name == prefix + QString::number(suffix)) {
                    number = suffix;
                    name.clear();
                }
            }
            if (number <= 0 || reserved.contains(number))
                number = 0;
            else
                reserved.insert(number);
            rows.append({name, local, number});
        }
        // Reserve known numbers before filling gaps left by legacy custom names or duplicates.
        int available = 1;
        for (const auto &row : rows) {
            int number = row.number;
            if (!number) {
                while (reserved.contains(available))
                    ++available;
                number = available++;
            }
            addTab(tabs, row.name, {}, row.local, true, number);
        }
        if (!tabs->count())
            addTab(tabs);
        normalizeSingleTab(tabs);
        tabs->setCurrentIndex(qBound(0, p["qtIndex"].toInt(), tabs->count() - 1));
        return tabs;
    }
    static int autoTarget(QTabWidget *tabs) {
        if (!tabs->currentWidget() || !tabs->currentWidget()->property("local").isValid())
            return -1;
        // An all-local project needs a separate SSH tab. Never reuse an ambiguous legacy tab.
        int target = -1;
        bool onlyLocal = true;
        for (int i = 0; i < tabs->count(); ++i) {
            auto page = static_cast<QStackedWidget *>(tabs->widget(i));
            auto local = page->property("local");
            onlyLocal &= local.toBool();
            if (!local.isValid() || local.toBool())
                continue;
            if (page->property("pending").toBool() ||
                (page->count() > 1 && !page->currentWidget()->property("closed").toBool()))
                return -1;
            if (target < 0 || i == tabs->currentIndex())
                target = i;
        }
        return onlyLocal ? tabs->count() : target;
    }
    void activate(QString key, bool enabled = false, bool autoConnect = true) {
        if (find(projects, key).isEmpty())
            return;
        bool entering = key != active || !terminals.contains(key);
        if (terminals.contains(active))
            commandViews[active] = {search->text(), selected, expanded, filters->checkedId()};
        remember();
        loading = true;
        active = key;
        auto p = current();
        heading->setText(str(p, "name"));
        address->setText((str(p, "host").isEmpty() ? "Локальный" : str(p, "host")) + " · " +
                         str(p, "folder"));
        updateDivider();
        auto t = terminals.value(active);
        if (!t) {
            t = makeTabs();
            const bool restore = p["rememberLayout"].toBool();
            t->setProperty("normalHeight", restore ? p["qtHeight"].toInt(260) : 260);
            t->setProperty("terminalMode", restore ? str(p, "qtMode") : QString());
        }
        sessions->setCurrentWidget(t);
        hideGroups = p["qtHideGroups"].toBool();
        auto sidebar = QByteArray::fromBase64(str(p, "qtSidebar").toLatin1());
        if (sidebar.isEmpty() || !horizontal->restoreState(sidebar)) {
            horizontal->restoreState(initialSidebar);
            int width = p["legacyWidth"].toInt();
            if (width > 0)
                horizontal->setSizes({qBound(132, width, 4096), 840});
        }
        auto view = commandViews.value(key);
        if (!commandViews.contains(key) && p["rememberLayout"].toBool())
            view.group = str(p, "qtGroup");
        selected = view.group;
        expanded = view.card;
        filters->button(view.filter)->setChecked(true);
        search->setText(view.query);
        loading = false;
        service->sync(projects);
        if (descriptionViews.contains(active))
            showDescription();
        else if (queueViews.contains(active) || (!exploring.contains(active) &&
                p["rememberLayout"].toBool() && p["qtQueue"].toBool())) {
            if (!exploring.contains(active))
                exploring[active] = p["qtExploring"].toBool();
            showQueue();
        } else
            showFiles(exploring.value(active, p["rememberLayout"].toBool() && p["qtExploring"].toBool()));
        refresh();
        layoutMode(t->property("terminalMode").toString(), true);
        launch(t, t->currentIndex());
        if (autoConnect && (entering || enabled) && p["autoConnect"].toBool() && !str(p, "host").isEmpty()) {
            int index = autoTarget(t);
            if (index == t->count())
                addTab(t, {}, {}, false, false);
            if (index >= 0) {
                auto page = static_cast<QStackedWidget *>(t->widget(index));
                if (page->currentWidget()->property("closed").toBool()) {
                    auto old = page->currentWidget();
                    page->removeWidget(old);
                    old->deleteLater();
                }
                page->setProperty("attempts", 0);
                launch(t, index, true);
            }
        }
        save();
    }
    static bool localInRemoteProject(const Obj &project, QWidget *page) {
        return !str(project, "host").isEmpty() && page->property("local").toBool();
    }
    static bool invalidCommand(const QString &text) {
        return text.contains(QRegularExpression("[\\x00-\\x08\\x0b-\\x1f\\x7f]"));
    }
    void issue(QString code, bool run, const QString &pid) {
        auto tabs = terminals.value(active);
        auto page = static_cast<QStackedWidget *>(tabs->currentWidget());
        if (mode == "small")
            layoutMode("");
        auto p = current();
        const bool localOverride = localInRemoteProject(p, page);
        if (!pid.isEmpty() && (pid != active || localOverride)) {
            QMessageBox::warning(this, "Команда проекта",
                                 "Эта команда предназначена для другого сеанса. "
                                 "Выберите SSH-вкладку проекта.");
            return;
        }
        auto term = dynamic_cast<Terminal *>(page->currentWidget());
        if (!term || !term->waiting.isEmpty() || term->property("closed").toBool()) {
            QMessageBox::information(this, "Терминал",
                                     "Сначала откройте активный сеанс терминала.");
            return;
        }
        term->pasteCommand(code, run);
    }
    const QString ungrouped = "ungrouped";
    bool groupNameTaken(QString kind, QString scope, QString parent, QString name,
                        QString except = {}) const {
        for (auto v : definitions(kind)) {
            auto g = v.toObject();
            if (groupId(g) != except && str(g, "pid") == scope && str(g, "parent") == parent &&
                str(g, "group") == name)
                return true;
        }
        return false;
    }
    QString removalConflict(QString kind, Obj item) const {
        for (auto v : definitions(kind)) {
            auto child = v.toObject();
            if (str(child, "parent") == groupId(item) &&
                groupNameTaken(kind, str(child, "pid"), str(item, "parent"),
                               str(child, "group"), groupId(item)))
                return str(child, "group");
        }
        return {};
    }
    void edit(QString kind, Obj item = {}, QString parent = {}, bool folder = false) {
        bool project = kind == "projects";
        bool fresh = folder ? groupId(item).isEmpty() : str(item, "id").isEmpty();
        QDialog d(this);
        d.setWindowTitle(folder ? "Группа" : project ? "Проект" : "Команда");
        d.resize(460, 200);
        QVBoxLayout container(&d);
        auto area = new QScrollArea;
        area->setWidgetResizable(true);
        container.addWidget(area);
        container.setSpacing(11);
        auto fields = new QWidget;
        area->setWidget(fields);
        QFormLayout form(fields);
        ProjectOptions options;
        form.setVerticalSpacing(12);
        auto field = [&](QString title, QString value) {
            auto line = new QLineEdit(value);
            form.addRow(title, line);
            return line;
        };
        auto name = field("Название", str(item, folder ? "group" : "name"));
        if (!project && parent == ungrouped)
            parent.clear();
        name->setObjectName("itemName");
        auto scope = fresh ? (project || filters->checkedId() == 2 ? QString() : active)
                           : str(item, "pid");
        QLineEdit *host = nullptr, *path = nullptr, *port = nullptr, *key = nullptr,
                  *desc = nullptr;
        QCheckBox *rememberView = nullptr, *automatic = nullptr, *common = nullptr;
        QComboBox *glyph = nullptr;
        QPlainTextEdit *code = nullptr, *comment = nullptr;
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
            options.build(form, item, host, port, key, path, automatic);
            rememberView = new QCheckBox("Запоминать вид проекта");
            rememberView->setChecked(item["rememberLayout"].toBool());
            rememberView->setToolTip(
                "Размер терминала, команды или проводник, выбранная группа, панели и папки");
            form.addRow(rememberView);
        } else if (!folder) {
            desc = field("Описание", str(item, "desc"));
            code = new QPlainTextEdit(str(item, "code"));
            code->setObjectName("shell");
            new ShellHighlight(code->document());
            code->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
            form.addRow("Команда", code);
            comment = new QPlainTextEdit(str(item, "comment"));
            comment->setPlaceholderText("Необязательно");
            comment->setMaximumHeight(84);
            form.addRow("Комментарий", comment);
            glyph = new QComboBox;
            for (QString g : {"Shell", "Folder", "Files", "HardDrive", "Monitor", "GitBranch",
                              "Box", "Cloud", "Database", "Rocket", "Star", "Server", "Globe"})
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
        if (!project || folder)
            form.addRow(folder ? "Цвет группы" : "Цвет команды", colorPicker(color));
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
        auto groupLabel = new QLabel(folder ? "Родитель" : "Группа");
        form.addRow(groupLabel, combo);
        QCheckBox *createGroup = nullptr;
        QLineEdit *newName = nullptr;
        QString newColor;
        if (!folder) {
            createGroup = new QCheckBox("Создать новую группу");
            form.addRow(createGroup);
            newName = field("Название группы", {});
            newName->setObjectName("newGroupName");
            auto colors = colorPicker(newColor);
            form.addRow("Цвет группы", colors);
            auto showGroup = [=, &form](bool visible) {
                form.setRowVisible(newName, visible);
                form.setRowVisible(colors, visible);
                groupLabel->setText(visible ? "Родитель" : "Группа");
                if (visible) {
                    newName->setFocus();
                    QTimer::singleShot(0, newName, [=] { area->ensureWidgetVisible(newName, 0, 65); });
                }
            };
            showGroup(false);
            connect(createGroup, &QCheckBox::toggled, &d, showGroup);
        }
        auto actions = new QHBoxLayout;
        actions->setSpacing(9);
        actions->addStretch();
        bool remove = false;
        if (!fresh) {
            auto del = button(
                "Trash2", "Удалить",
                [&] {
                    if (folder) {
                        auto conflict = removalConflict(kind, item);
                        if (!conflict.isEmpty()) {
                            QMessageBox::warning(&d, "Группа",
                                "На уровень выше уже есть группа «" + conflict +
                                "». Переименуйте или переместите подгруппу перед удалением.");
                            return;
                        }
                    }
                    QMessageBox confirm(QMessageBox::Warning, "Удаление",
                        folder    ? "Удалить группу, сохранив содержимое?"
                        : project ? "Закрыть вкладки и удалить проект с его командами?"
                                  : "Удалить команду?", QMessageBox::Yes | QMessageBox::Cancel, &d);
                    confirm.button(QMessageBox::Yes)->setProperty("deleteAction", true);
                    confirm.setDefaultButton(QMessageBox::Cancel);
                    if (confirm.exec() == QMessageBox::Yes) {
                        remove = true;
                        d.accept();
                    }
                },
                "Удалить");
            del->setObjectName("danger");
            del->setEnabled(!project || folder || projects.size() > 1);
            actions->addWidget(del);
        }
        auto dismiss = button("", "Отмена", [&] { d.reject(); }, "Отмена");
        dismiss->setProperty("tone", "neutral");
        actions->addWidget(dismiss);
        auto ok = button(
            "", "Сохранить",
            [&] {
                if (name->text().trimmed().isEmpty() ||
                    (code && code->toPlainText().trimmed().isEmpty())) {
                    QMessageBox::warning(&d, "t-launcher", "Заполните название и команду.");
                    return;
                }
                if (code && invalidCommand(code->toPlainText())) {
                    QMessageBox::warning(&d, "Команда", "Удалите управляющие символы из команды.");
                    return;
                }
                if (host && options.remote() &&
                    (!host->text().trimmed().contains(
                         QRegularExpression("\\A(?!-)[a-zA-Z0-9_.@:-]+\\z")) ||
                     (!port->text().isEmpty() && !port->hasAcceptableInput()))) {
                    QMessageBox::warning(&d, "SSH", "Проверьте хост и порт.");
                    return;
                }
                if (folder || createGroup->isChecked()) {
                    auto title = (folder ? name : newName)->text().trimmed();
                    if (title.isEmpty() || groupNameTaken(kind, scope, combo->currentData().toString(),
                                                          title, folder ? groupId(item) : QString())) {
                        QMessageBox::warning(&d, "Группа", title.isEmpty() ? "Введите название группы."
                                                                          : "Имя уже занято.");
                        return;
                    }
                }
                d.accept();
            },
            "Сохранить");
        ok->setDefault(true);
        ok->setObjectName("primary");
        if (fresh)
            ok->setText("Создать");
        actions->insertWidget(1, ok);
        actions->addStretch();
        container.addLayout(actions);
        d.ensurePolished();
        // Leave room for the entire palette even when a vertical scrollbar appears.
        const int frame = container.contentsMargins().left() + container.contentsMargins().right()
                          + 2 * area->frameWidth() + area->verticalScrollBar()->sizeHint().width();
        const int width = qMax(project && !folder ? 580 : 510, form.minimumSize().width() + frame);
        d.resize(qMin(width, d.screen()->availableGeometry().width() - 32),
                 qMin(d.screen()->availableGeometry().height() - 90,
                      project && !folder ? (options.remote() ? 735 : 560)
                                         : form.sizeHint().height() + 69));
        if (!d.exec())
            return;
        auto gid = combo->currentData().toString();
        auto &items = project ? projects : cards;
        auto title = name->text().trimmed();
        if (folder) {
            auto uid = fresh ? id() : groupId(item);
            Obj updated{{"group", title}, {"groupId", uid}, {"groupColor", color},
                        {"pid", scope}, {"parent", gid}};
            Arr list;
            for (auto v : definitions(kind)) {
                auto g = v.toObject();
                if (groupId(g) == uid) {
                    if (!remove)
                        list.append(updated);
                    continue;
                }
                if (remove && str(g, "parent") == uid)
                    g["parent"] = str(item, "parent");
                list.append(g);
            }
            if (fresh)
                list.append(updated);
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
            if (!project) {
                selected = remove ? "" : uid;
                if (!remove)
                    filters->button(scope.isEmpty() ? 2 : 1)->setChecked(true);
            }
        } else {
            if (fresh)
                item["id"] = id();
            auto uid = str(item, "id");
            item["name"] = title;
            auto destination = group(kind, gid);
            bool creating = !remove && createGroup->isChecked();
            if (creating) {
                destination = Obj{{"group", newName->text().trimmed()}, {"groupId", id()},
                                  {"groupColor", newColor}, {"pid", scope}, {"parent", gid}};
                gid = groupId(destination);
            }
            auto commitGroup = [&] {
                if (creating) {
                    auto list = definitions(kind);
                    list.append(destination);
                    setGroups(kind, list);
                }
            };
            item["groupId"] = gid;
            item["group"] = str(destination, "group");
            item["groupColor"] = str(destination, "groupColor");
            if (project) {
                auto before = item;
                item["host"] = options.remote() ? host->text().trimmed() : QString();
                item["folder"] = path->text();
                item["port"] = options.remote() ? port->text() : QString();
                item["key"] = options.remote() ? key->text().trimmed() : QString();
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
                }
                bool changed = false;
                for (auto k : {"host", "port", "key"})
                    changed |= before[k].toVariant().toString() != item[k].toString();
                if (!options.save(item, changed, remove)) {
                    QMessageBox::warning(this, "sudo",
                                         "Не удалось обновить пароль. Проверьте доступ к "
                                         "системному хранилищу. В Linux нужен secret-tool.");
                    return;
                }
                if (reset && terminals.contains(uid)) {
                    auto old = terminals.take(uid);
                    sessions->removeWidget(old);
                    old->deleteLater();
                }
                item["localFolder"] = options.localFolder->text().trimmed();
                item["remoteLeft"] = options.remoteLeft->isChecked();
                if (reset || str(before, "localFolder") != str(item, "localFolder") ||
                    before["remoteLeft"].toBool() != item["remoteLeft"].toBool()) {
                    item.remove("qtExplorer");
                    if (auto e = explorers.take(uid)) {
                        pages->removeWidget(e);
                        e->deleteLater();
                    }
                }
                if (reset || !rememberView->isChecked()) {
                    item.remove("qtExplorer");
                    item.remove("qtExploring");
                    item.remove("qtQueue");
                    for (auto k : {"qtMode", "qtGroup", "qtHeight"})
                        item.remove(k);
                }
                if (reset) {
                    commandViews.remove(uid);
                    exploring.remove(uid);
                    queueViews.remove(uid);
                }
                if (remove) {
                    descriptionViews.remove(uid);
                    if (auto page = descriptions.take(uid))
                        page->deleteLater();
                    for (int i = cards.size() - 1; i >= 0; --i)
                        if (cards.at(i)["pid"].toString() == uid)
                            cards.removeAt(i);
                    Arr keep;
                    for (auto g : definitions("cards"))
                        if (g.toObject()["pid"].toString() != uid)
                            keep.append(g);
                    setGroups("cards", keep);
                }
                commitGroup();
                put(projects, item, remove);
                if (!item["autoReconnect"].toBool() && terminals.contains(uid)) {
                    auto t = terminals[uid];
                    for (int i = 0; i < t->count(); ++i)
                        t->widget(i)->setProperty("pending", false);
                }
                themes();
                bindKeys();
                activate(remove ? projects.first()["id"].toString() : uid,
                         !remove && !before["autoConnect"].toBool() && item["autoConnect"].toBool());
                return;
            }
            item["code"] = code->toPlainText();
            item["desc"] = desc->text();
            item["comment"] = comment->toPlainText();
            item["icon"] = glyph->currentText();
            item["pid"] = scope;
            item["color"] = color;
            commitGroup();
            put(cards, item, remove);
            selected = gid.isEmpty() && selected == ungrouped ? ungrouped : gid;
            if (!remove)
                filters->button(scope.isEmpty() ? 2 : 1)->setChecked(true);
        }
        refresh();
        save();
    }
    bool inScope(const Obj &o) const {
        auto pid = str(o, "pid");
        return pid.isEmpty() ? filters->checkedId() != 1
                             : pid == active && filters->checkedId() != 2;
    }
    bool matchesCard(const Obj &c) const {
        if (!inScope(c))
            return false;
        auto text = str(c, "name") + " " + str(c, "desc") + " " + str(c, "code") + " " +
                    str(c, "group");
        return text.contains(search->text(), Qt::CaseInsensitive);
    }
    void tree(QTreeWidget *view, QString kind) {
        QSignalBlocker guard(view);
        view->clear();
        bool project = kind == "projects";
        QHash<QString, QTreeWidgetItem *> nodes;
        auto root = view->invisibleRootItem();
        nodes[""] = root;
        QHash<QString, int> counts;
        int total = 0;
        for (auto v : project ? projects : cards) {
            auto item = v.toObject();
            if (project || matchesCard(item)) {
                ++counts[groupId(item)];
                ++total;
            }
        }
        if (!project) {
            auto all = new QTreeWidgetItem(root, {"Все команды", QString::number(total)});
            auto loose = new QTreeWidgetItem(root, {"Без группы", QString::number(counts.value(""))});
            loose->setData(0, Qt::UserRole + 2, true);
            if (selected.isEmpty() || selected == ungrouped)
                view->setCurrentItem(selected.isEmpty() ? all : loose);
        }
        auto list = definitions(kind);
        for (auto v : list) {
            auto g = v.toObject();
            QString pid = str(g, "pid");
            if (!project && !inScope(g))
                continue;
            auto key = groupId(g);
            auto node = new QTreeWidgetItem(root, {str(g, "group"), project ? QString() : QString::number(counts.value(key))});
            node->setToolTip(0, str(g, "group") + (!project && pid.isEmpty() ? " · Общие" : ""));
            nodes[key] = node;
            node->setData(0, Qt::UserRole, key);
            auto color = tint({}, str(g, "groupColor"));
            node->setIcon(0, icon(!project && pid.isEmpty() ? "Globe" : "Folder", color));
            node->setForeground(0, QColor(color));
            if (project)
                node->setData(0, Qt::UserRole + 3, QColor(color));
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
            QHash<QTreeWidgetItem *, int> positions;
            for (auto v : projects) {
                auto p = v.toObject();
                auto parent = nodes.value(groupId(p), root);
                auto item = new QTreeWidgetItem({str(p, "name")});
                parent->insertChild(positions[parent]++, item);
                item->setData(0, Qt::UserRole + 1, str(p, "id"));
                item->setToolTip(0, tip(str(p, "name"), "project:" + str(p, "id")));
                auto color = parent->data(0, Qt::UserRole + 3).value<QColor>();
                if (color.isValid()) {
                    item->setData(0, Qt::UserRole + 3, color);
                    item->setForeground(0, color);
                }
                item->setIcon(0, icon(str(p, "host").isEmpty() ? "Monitor" : "Server",
                                      color.isValid() ? color.name() : "#b5bdcc"));
                if (!str(p, "host").isEmpty())
                    connectionStatus(item, terminals.value(str(p, "id")));
                if (str(p, "id") == active)
                    view->setCurrentItem(item);
            }
        } else {
            if (nodes.size() == 1 || (selected != ungrouped && !nodes.contains(selected))) {
                selected.clear();
                view->setCurrentItem(root->child(0));
            } else if (!selected.isEmpty() && selected != ungrouped)
                view->setCurrentItem(nodes.value(selected));
            toggleGroups->setVisible(nodes.size() > 1);
            groups->setVisible(nodes.size() > 1 && !hideGroups);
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
        view->setColumnCount(2);
        view->header()->setStretchLastSection(false);
        view->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        if (view == side) {
            view->header()->setSectionResizeMode(1, QHeaderView::Fixed);
            view->setColumnWidth(1, 36);
        } else
            view->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        view->header()->setMinimumSectionSize(18);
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
                selected = n->data(0, Qt::UserRole + 2).toBool()
                               ? ungrouped : n->data(0, Qt::UserRole).toString();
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
                    menu.addAction("Изменить группу…",
                                   [=] { edit(kind, group(kind, key), {}, true); });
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
        if (large && !str(c, "comment").trimmed().isEmpty()) {
            auto note = new QLabel(str(c, "comment"));
            note->setObjectName("commandComment");
            note->setTextFormat(Qt::PlainText);
            note->setWordWrap(true);
            note->setTextInteractionFlags(Qt::TextSelectableByMouse);
            layout->addWidget(note);
        }
        auto line = new QFrame;
        line->setObjectName("code");
        auto actions = new QHBoxLayout(line);
        actions->setContentsMargins(10, 5, 5, 5);
        actions->setSpacing(3);
        actions->addWidget(new Preview(code, large), 1);
        auto paste = button("ClipboardPaste", "Вставить", [=] { issue(code, false, str(c, "pid")); });
        if (syntax == "paper")
            paste->setIcon(icon("ClipboardPaste", ink[1]));
        actions->addWidget(paste, 0, Qt::AlignTop);
        auto play = button("Play", "Выполнить", [=] { issue(code, true, str(c, "pid")); });
        play->setIcon(icon("Play", syntax == "paper" ? ink[2] : color));
        play->setStyleSheet(style);
        actions->addWidget(play, 0, Qt::AlignTop);
        layout->addWidget(line);
        return box;
    }
    QPoint pressed;
    QPointer<QFrame> dropHint;
    void clearDropHint() {
        if (dropHint)
            dropHint->hide();
    }
    QString dragged, dragKind, dragType;
    bool moveItem(QString target, QString parent, bool after, bool preview = false) {
        bool project = dragKind == "projects";
        auto list = definitions(dragKind);
        auto &items = project ? projects : cards;
        auto g = group(dragKind, parent);
        bool folder = dragType == "folder";
        Obj item = folder ? group(dragKind, dragged) : find(items, dragged);
        if (item.isEmpty() || dragged == target)
            return false;
        if (!parent.isEmpty() && str(g, "pid") != str(item, "pid"))
            return false;
        if (folder) {
            QSet<QString> seen{dragged};
            for (auto k = parent; !k.isEmpty(); k = str(group(dragKind, k), "parent")) {
                if (seen.contains(k))
                    return false;
                seen.insert(k);
            }
            if (groupNameTaken(dragKind, str(item, "pid"), parent, str(item, "group"), dragged))
                return false;
            item["parent"] = parent;
        } else {
            item["groupId"] = parent;
            item["group"] = str(g, "group");
            item["groupColor"] = str(g, "groupColor");
        }
        if (preview)
            return true;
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
        return true;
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
            QRect source = tree ? tree->visualItemRect(tree->itemAt(pressed)) : w->rect();
            source.setSize(source.size().boundedTo(QSize(260, 48)));
            drag.setPixmap(w->grab(source));
            drag.setHotSpot(QPoint(12, 12));
            drag.exec(Qt::MoveAction);
            clearDropHint();
            dragged.clear();
            return true;
        }
        if (e->type() == QEvent::DragLeave)
            clearDropHint();
        if (e->type() != QEvent::DragEnter && e->type() != QEvent::DragMove &&
            e->type() != QEvent::Drop)
            return false;
        auto drop = static_cast<QDropEvent *>(e);
        if (drop->source() != this || dragged.isEmpty() ||
            (tree == side) != (dragKind == "projects") || (!tree && dragType == "folder"))
            return false;
        clearDropHint();
        // Accept the drag on entry even over its source so Qt keeps sending moves.
        if (e->type() == QEvent::DragEnter) {
            drop->acceptProposedAction();
            return true;
        }
        drop->ignore();
        QRect area = w->rect();
        QPoint pos = drop->position().toPoint();
        QString target, parent;
        bool after = false;
        if (tree) {
            if (auto n = tree->itemAt(pos)) {
                area = tree->visualItemRect(n);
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
        if (!moveItem(target, parent, after, true))
            return true;
        drop->acceptProposedAction();
        if (e->type() == QEvent::Drop) {
            moveItem(target, parent, after);
            return true;
        }
        if (!dropHint) {
            dropHint = new QFrame(this);
            dropHint->setAttribute(Qt::WA_TransparentForMouseEvents);
        }
        bool inside = tree && target.isEmpty() && tree->itemAt(pos);
        if (tree && !inside) {
            int y = tree->itemAt(pos) ? (after ? area.bottom() - 2 : area.top()) : pos.y();
            area = QRect(0, y, w->width(), 3);
        } else if (!tree) {
            area = QRect(after ? area.right() - 2 : 0, 0, 3, area.height());
        }
        area = area.intersected(w->rect());
        dropHint->setGeometry(QRect(w->mapTo(this, area.topLeft()), area.size()));
        dropHint->setStyleSheet(inside ? "border:2px solid " + accent + ";border-radius:4px;"
                                       : "background:" + accent + ";border:none;");
        dropHint->raise();
        dropHint->show();
        return true;
    }
    int cardInset() const { return groups->isHidden() ? 0 : 12; }
    int columnCount() const { return qMax(1, (scroll->viewport()->width() - cardInset() + 13) / 315); }
    bool eventFilter(QObject *obj, QEvent *e) override {
        if (obj == heading || obj == address) {
            if (e->type() == QEvent::Resize)
                updateDivider();
            return false;
        }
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
        grid->setContentsMargins(cardInset(), 0, 8, 26);
        grid->setSizeConstraint(QLayout::SetMinimumSize);
        grid->setSpacing(12);
        columns = columnCount();
        for (int i = 0; i < columns; ++i)
            grid->setColumnStretch(i, 1);
        int r = 0, col = 0;
        for (auto v : cards) {
            auto c = v.toObject();
            if (!matchesCard(c))
                continue;
            if (!selected.isEmpty() && groupId(c) != (selected == ungrouped ? QString() : selected))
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

        setMinimumSize(850, 520);
        resize(1320, 820);
        QDir().mkpath(dir);
        bool declined = false;
        if (!test) {
#ifdef Q_OS_MACOS
            QString legacy = QDir::homePath() + "/Library/Application Support/t-launcher";
#elif defined(Q_OS_WIN)
            QString legacy = qEnvironmentVariable("APPDATA") + "/t-launcher";
#else
            QString legacy = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                             + "/t-launcher";
#endif
            try {
                if (QFile::exists(legacy + "/projects.json") &&
                    (!QFile::exists(file) || !electron::readJson(file)["electronImported"].toBool())) {
                    QMessageBox prompt(QMessageBox::Question, "Переход с Electron",
                        "Скопировать проекты, команды, настройки и очередь из Electron?\n"
                        "Закройте Electron. Данные Qt имеют приоритет. Пароли sudo и разрешение "
                        "на автоподключение SSH не переносятся. Возобновляйте задания только в Qt.",
                        QMessageBox::NoButton);
                    auto importButton = prompt.addButton("Перенести", QMessageBox::AcceptRole);
                    auto later = prompt.addButton("Позже", QMessageBox::RejectRole);
                    auto skip = prompt.addButton("Больше не предлагать", QMessageBox::DestructiveRole);
                    prompt.setDefaultButton(later);
                    prompt.setEscapeButton(later);
                    prompt.exec();
                    declined = prompt.clickedButton() == skip;
                    if (prompt.clickedButton() == importButton) {
                        try {
                            electron::migrate(legacy, dir);
                        } catch (const QString &error) {
                            QMessageBox::warning(nullptr, "Перенос не завершён",
                                error + "\nПовторить перенос можно при следующем запуске.");
                        }
                    }
                }
            } catch (const QString &error) {
                throw std::runtime_error(error.toStdString());
            }
        }
        load(file);
        if (declined)
            db["electronImported"] = true;
        apply(str(db, "accent"), str(db, "commandSyntaxTheme"));
        auto base = new QVBoxLayout(this);
        base->setContentsMargins(0, 0, 0, 0);
        base->setSpacing(0);
        base->addWidget(outer, 1);
        service = new FileBridge(this, dir);
        transfers = new TransferPage(service);
        transfers->refresh = [this](QString projectId) {
            if (auto e = explorers.value(projectId))
                e->refresh();
        };
        for (auto split : {outer, horizontal, vertical}) {
            split->setHandleWidth(2);
            split->setChildrenCollapsible(false);
        }
        auto left = new QWidget;
        left->setObjectName("sidebar");
        auto leftBox = new QVBoxLayout(left);
        leftBox->setContentsMargins(9, 18, 9, 8);
        auto brand = row(leftBox);
        auto rocket = brandIcon = label("");
        rocket->setPixmap(icon("Rocket", accent).pixmap(32));
        brand->addSpacing(9);
        brand->addWidget(rocket);
        brand->addSpacing(4);
        brand->addWidget(label("t-launcher", "heading"), 1);
        brand->addWidget(button("Sliders", "Настройки приложения", [this] { preferences(); }));
        leftBox->addSpacing(16);
        auto projectsBar = row(leftBox);
        projectsBar->addSpacing(9);
        projectsBar->addWidget(label("ПРОЕКТЫ", "muted"), 1);
        projectsBar->addWidget(button("FolderPlus", "Новая группа проектов",
                                      [this] { edit("projects", {}, {}, true); }));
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
        header->addWidget(sideSwitch = button("PanelLeft", "Проекты", [=] {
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
        auto context = new QHBoxLayout(contextBar);
        context->setContentsMargins(0, 0, 0, 0);
        context->setSpacing(5);
        auto endDivider = new QWidget;
        for (auto line : {infoDivider, endDivider})
            line->setFixedSize(1, 21);
        endDivider->setStyleSheet("background:rgba(181,189,204,55)");
        context->addWidget(infoDivider);
        dualButton = button("Columns2", "Две панели", [this] {
            if (auto explorer = explorers.value(active))
                explorer->togglePanels();
        });
        dualButton->setObjectName("dualPane");
        dualButton->setCheckable(true);
        context->addWidget(dualButton);
        context->addWidget(endDivider);
        header->addWidget(contextBar);
        contextBar->hide();
        heading->installEventFilter(this);
        address->installEventFilter(this);
        connect(pages, &QStackedWidget::currentChanged, this, [this] {
            auto explorer = dynamic_cast<Explorer *>(pages->currentWidget());
            contextBar->setVisible(explorer != nullptr);
            if (explorer)
                dualButton->setChecked(explorer->dualPane());
        });
        plug = button(
            "Plug", "Подключиться",
            [this] {
                auto tabs = terminals.value(active);
                auto page = static_cast<QStackedWidget *>(tabs->currentWidget());
                page->setProperty("attempts", 0);
                if (page->property("pending").toBool()) {
                    page->setProperty("pending", false);
                    plugState(tabs, page);
                    return;
                }
                if (page->count() > 1 && !page->currentWidget()->property("closed").toBool()) {
                    if (QMessageBox::question(this, "SSH", "Закрыть SSH-сеанс в этой вкладке?") !=
                        QMessageBox::Yes)
                        return;
                    auto old = page->currentWidget();
                    page->removeWidget(old);
                    old->deleteLater();
                    plugState(tabs, page);
                    return;
                }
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
        descriptionButton = button("File", "Описание", [this] { showDescription(); }, "Описание");
        queueButton = button("ListOrdered", "Очередь передач", [this] { showQueue(); }, "Очередь передач");
        transfers->indicator = [this](int running, int attention, int paused) {
            QString text = "Очередь передач";
            QStringList details;
            if (running) {
                text += QString("  ⇅ %1").arg(running);
                details << QString("Активных передач — %1").arg(running);
            }
            if (paused) {
                text += QString("  Ⅱ %1").arg(paused);
                details << QString("На паузе — %1").arg(paused);
            }
            if (attention) {
                text += QString("  ⚠ %1").arg(attention);
                details << QString("Требуют внимания — %1").arg(attention);
            }
            if (text == queueButton->text())
                return;
            queueButton->setText(text);
            queueButton->setIcon(icon("ListOrdered", attention ? "#ffab77" : running ? "#62dbc8" : "#b5bdcc"));
            queueButton->setToolTip(details.isEmpty() ? "Очередь передач" : details.join("\n"));
            queueButton->setAccessibleName(queueButton->toolTip());
        };
        for (auto b : {commandsButton, filesButton, descriptionButton, queueButton}) {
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
            hideGroups = !hideGroups;
            groups->setVisible(!hideGroups);
            render();
        });
        tools->addWidget(toggleGroups);
        tools->addWidget(label("Команды", "heading"));
        tools->addStretch();
        search->setPlaceholderText("Поиск команд");
        search->addAction(icon("Search"), QLineEdit::LeadingPosition);
        search->setClearButtonEnabled(true);
        search->setMaximumWidth(260);
        tools->addWidget(search);
        tools->addWidget(button("FolderPlus", "Новая группа команд",
                                [this] { edit("cards", {}, selected, true); }));
        tools->addWidget(button("Plus", "Новая команда", [this] { edit("cards", {}, selected); }));
        auto filter = row(commands);
        for (QString text : {"Проект", "Общие"}) {
            auto btn = button("", text, [this] {
                tree(groups, "cards");
                render();
            }, text);
            btn->setCheckable(true);
            filters->addButton(btn, filters->buttons().size() + 1);
            filter->addWidget(btn);
        }
        filter->addStretch();
        connect(search, &QLineEdit::textChanged, this, [this] {
            if (!loading) {
                tree(groups, "cards");
                render();
            }
        });
        commands->addWidget(horizontal, 1);
        horizontal->addWidget(groups);
        horizontal->addWidget(scroll);
        scroll->setMinimumWidth(280);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->viewport()->installEventFilter(this);
        pages->addWidget(area);
        pages->addWidget(transfers);
        vertical->addWidget(workspace);
        vertical->addWidget(sessions);
        vertical->setStretchFactor(0, 1);
        vertical->setStretchFactor(1, 0);
        connect(vertical, &QSplitter::splitterMoved, this, [this] {
            if (!loading && mode.isEmpty() && terminals.contains(active))
                terminals[active]->setProperty("normalHeight", sessions->height());
        });
        outer->addWidget(right);
        outer->setStretchFactor(1, 1);
        horizontal->setStretchFactor(1, 1);
        outer->setSizes({235, 1085});
        horizontal->setSizes({198, 840});
        outer->restoreState(QByteArray::fromBase64(str(db, "outer").toLatin1()));
        int width = db.take("legacyWidth").toInt();
        if (width > 0)
            outer->setSizes({qBound(185, width, 4096), 1085});
        initialSidebar = horizontal->saveState();
        // Seed existing projects from the former application-wide preference once.
        if (db.contains("horizontal") || db.contains("hideGroups")) {
            auto previous = db.take("horizontal").toString();
            bool hidden = db.take("hideGroups").toBool();
            for (int i = 0; i < projects.size(); ++i) {
                auto project = projects.at(i).toObject();
                if (!project.contains("qtSidebar"))
                    project["qtSidebar"] = previous;
                if (!project.contains("qtHideGroups"))
                    project["qtHideGroups"] = hidden;
                projects[i] = project;
            }
        }
        left->setVisible(!db["hideSide"].toBool());
        auto appButton = button("", "Настройки приложения", [this] { preferences(); }, "⋯");
        header->addWidget(appButton);
        appButton->setVisible(left->isHidden());
        connect(sideSwitch, &QPushButton::clicked, appButton,
                [=] { appButton->setVisible(left->isHidden()); });
#ifdef Q_OS_MACOS
        if (!test) {
            auto bar = new QMenuBar(this);
            bar->setNativeMenuBar(true);
            auto menu = bar->addMenu("t-launcher");
            auto pref = menu->addAction("Настройки…", [this] { preferences(); });
            pref->setMenuRole(QAction::PreferencesRole);
            auto about = menu->addAction("О программе", [this] { this->about(this); });
            menu->addAction("Проверить обновления…", [this] { this->about(this, true); });
            about->setMenuRole(QAction::AboutRole);
        }
#endif
        if (!test && db.value("checkOnStartup").toBool(true)) {
            checkUpdates(this, [this, header](Release r, QString error) {
                if (error.isEmpty() && !r.url.isEmpty() && db.value("checkOnStartup").toBool(true)) {
                    auto notice = button(
                        "", "Доступна версия " + r.version, [this] { about(this, true); },
                        "Обновление " + r.version);
                    notice->setObjectName("primary");
                    header->addWidget(notice);
                }
            });
        }
        bindKeys();
        auto last = str(db, "active");
        activate(find(projects, last).isEmpty() ? projects.first()["id"].toString() : last);
    }
    int checkTransferView();
    int checkLayout();
    int checkGroups();
    int checkSafety();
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
        issue("Write-Output ('TL-UI-' + '73429')", true, active);
#else
        issue("echo TL-UI-''73429", true, active);
#endif
        while (wait.elapsed() < 6000 && !terminal->text().contains("TL-UI-73429")) {
            QApplication::processEvents();
            QThread::msleep(15);
        }
        if (!terminal->text().contains("TL-UI-73429"))
            return 12;
        auto release = [](QString prefix) {
            QString name = prefix + "99.0.0-" + nativeSuffix();
            auto url = "https://github.com/sseekkiirr/t-launcher/releases/download/v99.0.0/" + name;
            Arr assets{Obj{{"name",name},{"browser_download_url",url},{"size",3},
                {"digest","sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"}}};
            return nativeRelease({Obj{{"tag_name", "v99.0.0"}, {"assets", assets}}});
        };
        if (!release("t-launcher-").url.isEmpty() || release("t-launcher-qt-").version != "99.0.0")
            return 33;
#ifdef Q_OS_MACOS
        if (macInstallProblem("/tmp/AppTranslocation/id/d/t-launcher.app").isEmpty() ||
            !macInstallProblem(QDir::tempPath() + "/t-launcher.app").isEmpty())
            return 143;
#endif
        bool russianButtons = false;
        QTimer::singleShot(0, this, [&] {
            auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!box)
                return;
            russianButtons = box->buttons().size() == 2 && box->defaultButton() &&
                             box->defaultButton()->text() == "Отмена";
            for (auto b : box->buttons())
                if (b->text() == "Установить и перезапустить") {
                    b->click();
                    return;
                }
            box->reject();
        });
        if (!confirmUpdate(this, "Проверка обновления") || !russianButtons)
            return 144;
        auto package=release("t-launcher-qt-");
        auto digest=QCryptographicHash::hash("abc",QCryptographicHash::Sha256);
        if(!package.verified(3,digest)||package.verified(4,digest)||package.verified(3,QByteArray(32,0))||
           downloadSite(QUrl("https://github.com.invalid/test"))||downloadSite(QUrl("http://github.com/test")))return 34;
        const QByteArray locks = "1: POSIX  ADVISORY  WRITE 77610 08:0a:12345 0 EOF\n"
                                 "2: -> POSIX ADVISORY WRITE 99 08:0a:999 0 EOF\n";
        if (!hasPackageLock(locks, 8, 10, 12345) || hasPackageLock(locks, 8, 10, 999) ||
            hasPackageLock(locks, 8, 11, 12345) || hasPackageLock({}, 8, 10, 12345))
            return 164;
        const auto fileName = package.package.fileName();
        const auto line = digest.toHex() + "  " + fileName.toUtf8() + "\n";
        if (packageHash(line, fileName) != digest || !packageHash(line + line, fileName).isEmpty() ||
            !packageHash(line, fileName + ".other").isEmpty() ||
            !packageHash("z" + line.mid(1), fileName).isEmpty())
            return 145;
        auto shotSettings = qEnvironmentVariable("TL_SHOT");
        bool checked = false;
        QTimer::singleShot(0, this, [&] {
            auto dialog = dynamic_cast<Preferences *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            auto combo = dialog->findChild<QComboBox *>("syntaxTheme");
            auto capture = dynamic_cast<Capture *>(dialog->findChild<QPushButton *>("newTab"));
            auto tree = dialog->findChild<QTreeWidget *>("settingsTree");
            if (combo && capture && tree && tree->topLevelItemCount() >= 2) {
                auto first = tree->topLevelItem(0);
                tree->setCurrentItem(first->child(0));
                if (!combo->isVisible()) { dialog->reject(); return; }
                tree->setCurrentItem(tree->topLevelItem(tree->topLevelItemCount() - 1));
                if (!capture->isVisible()) { dialog->reject(); return; }
                tree->setCurrentItem(first);
                combo->setCurrentIndex(combo->findData("paper"));
                auto swatches = dialog->findChildren<QPushButton *>("swatch");
                if (swatches.size() > 1)
                    swatches[1]->click();
                checked = syntax == "paper" && accent == "#62dbc8" &&
                          !capture->assign(QKeySequence("Ctrl+C")) &&
                          !capture->assign(QKeySequence("Ctrl+1")) &&
                          capture->assign(QKeySequence("F8"));
                if (!shotSettings.isEmpty())
                    dialog->grab().save(shotSettings + ".settings.png");
            }
            dialog->accept();
        });
        preferences();
        if (!checked || str(keys, "newTab") != "F8" || syntax != "paper")
            return 21;
        if (!t->cornerWidget()->findChildren<QPushButton *>().first()->toolTip().contains(
                native("F8")))
            return 27;
        invoke("expand");
        invoke("showExplorer");
        if (exploring.value(active) || mode != "full")
            return 28;
        invoke("expand");
        invoke("projects");
        invoke("projects");
        invoke("newTab");
        if (t->count() != 2)
            return 29;
        invoke("previousTab");
        if (t->currentIndex() != 0)
            return 30;
        invoke("nextTab");
        invoke("closeTab");
        if (t->count() != 1)
            return 31;
        QTimer::singleShot(0, this, [&] {
            auto d = static_cast<QDialog *>(QApplication::activeModalWidget());
            d->findChild<QComboBox *>("syntaxTheme")->setCurrentIndex(2);
            d->reject();
        });
        preferences();
        if (syntax != "paper")
            return 22;
        QTimer::singleShot(0, this, [&] {
            auto d = static_cast<QDialog *>(QApplication::activeModalWidget());
            auto combo = d->findChild<QComboBox *>("terminalTheme");
            combo->setCurrentIndex(combo->findData("forest"));
            if (!shotSettings.isEmpty())
                d->grab().save(shotSettings + ".project.png");
            d->accept();
        });
        edit("projects", current());
        if (t != terminals.value(active) ||
            terminal->property("terminalTheme").toString() != "forest" ||
            !terminal->text().contains("TL-UI-73429"))
            return 23;
        if (palettes("syntax").size() != 5 || palettes("terminal").size() != 6)
            return 24;
        QPlainTextEdit editor;
        editor.setPlainText("git status --short && echo \"$HOME\" # note");
        ShellHighlight high(editor.document());
        if (editor.document()->firstBlock().layout()->formats().size() < 6)
            return 25;
        addTab(t, "Test");
        t->tabBar()->moveTab(1, 0);
        if (t->tabText(0) != "Test")
            return 2;
        auto session = t->currentWidget();
        auto original = active;
        projects.append(Obj{{"id", "two"}, {"name", "Other"}, {"folder", "~"}});
        auto bindingsForTest = keys;
        bindingsForTest["project:two"] = "F9";
        db["shortcuts"] = bindingsForTest;
        bindKeys();
        invoke("project:two");
        if (terminals[active] == t || str(keys, "project:two") != "F9")
            return 6;
        invoke("previousProject");
        if (active != original)
            return 32;
        if (t->currentWidget() != session)
            return 7;
        auto uid = id();
        setGroups(
            "cards",
            Arr{Obj{
                {"group", "Build"}, {"groupId", uid}, {"groupColor", "#a5dc83"}, {"pid", active}}});
        auto item = cards.first().toObject();
        item["color"] = "#ff99bd";
        item["comment"] = "line one\nline two";
        item["groupId"] = uid;
        item["group"] = "Build";
        item["code"] =
            QString("cd /home/sekir/docker/") + QString(400, 'x') + "\nline2\nline3\nline4";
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
        if (!first || first->findChild<QLabel *>("commandComment") || first->property("tint").toString() != "#ff99bd")
            return 3;
        auto rowCards = scroll->widget()->findChildren<QFrame *>("card");
        if (columns > 1 && (first->height() != rowCards[1]->height() ||
                            first->findChild<QFrame *>("code")->y() !=
                                rowCards[1]->findChild<QFrame *>("code")->y()))
            return 13;
        auto shot = qEnvironmentVariable("TL_SHOT");
        if (!shot.isEmpty())
            grab().save(shot + ".compact.png");
        int before = first->height();
        expanded = str(item, "id");
        render();
        pump();
        first = scroll->widget()->findChild<QFrame *>("card");
        auto comment = first->findChild<QLabel *>("commandComment");
        if (!comment || comment->text() != str(item, "comment"))
            return 153;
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
        if (current()["qtTabs"].toArray().at(0).toObject()["name"].toString() != "Test")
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
        if (browser->view()["two"].toBool())
            return 36;
        dualButton->click();
        if (!browser->view()["two"].toBool())
            return 37;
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
        auto lists = browser->findChildren<QTreeWidget *>();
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
                return left && right && left->topLevelItemCount() == 1;
            }))
            return 16;
        right->copy(true, {left->topLevelItem(0)->data(0, Qt::UserRole).toJsonObject()}, right->directory);
        if (!until([&] {
                return right->topLevelItemCount() == 1 && QFile::exists(root + "/right/nested/sample.txt");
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
        if (str(reopened.keys, "newTab") != "F8" || accent != "#62dbc8" || syntax != "paper" ||
            str(reopened.current(), "terminalTheme") != "forest")
            return 26;
        if (!reopened.exploring.value(active) || !reopened.explorers.contains(active) ||
            !reopened.explorers[active]->view()["two"].toBool())
            return 19;
        if (reopened.active != active || reopened.terminals[active]->currentWidget() == nullptr ||
            reopened.terminals[active]->tabText(reopened.terminals[active]->currentIndex()) !=
                "Test")
            return 10;
        return 0;
    }
};
} // namespace ui
using ui::Workspace;

#include "safety-check.h"
#include "group-check.h"
#include "layout-check.h"
#include "transfer-view-check.h"
