#pragma once
#include "updates.h"
#include "password.h"
namespace ui {
struct Binding {
    QString id, title, initial;
};
inline QList<Binding> actionsFor(Arr projects) {
    QList<Binding> list = {{"previousProject", "Предыдущий проект", "Ctrl+Shift+["},
                           {"nextProject", "Следующий проект", "Ctrl+Shift+]"},
                           {"projects", "Показать или скрыть проекты", "Ctrl+B"},
                           {"commands", "Показать или скрыть группы команд", "Ctrl+Shift+B"},
                           {"collapse", "Свернуть терминал до вкладок", "Ctrl+J"},
                           {"expand", "Развернуть терминал до заголовка", "Ctrl+Shift+J"},
                           {"showCommands", "Перейти к командам", "Ctrl+1"},
                           {"showExplorer", "Перейти в проводник", "Ctrl+2"},
#ifdef Q_OS_MACOS
                           {"newTab", "Создать вкладку терминала", "Ctrl+T"},
                           {"closeTab", "Закрыть активную вкладку", "Ctrl+W"},
                           {"previousTab", "Предыдущая вкладка", "Meta+Shift+Tab"},
                           {"nextTab", "Следующая вкладка", "Meta+Tab"},
#else
                           {"newTab", "Создать вкладку терминала", "Ctrl+Shift+T"},
                           {"closeTab", "Закрыть активную вкладку", "Ctrl+Shift+W"},
                           {"previousTab", "Предыдущая вкладка", "Ctrl+Shift+Tab"},
                           {"nextTab", "Следующая вкладка", "Ctrl+Tab"},
#endif
                           {"settings", "Настройки приложения", "Ctrl+,"}};
    for (auto v : projects) {
        auto p = v.toObject();
        QString name = str(p, "name");
        if (!str(p, "group").isEmpty())
            name = str(p, "group") + " / " + name;
        list.append(Binding{"project:" + str(p, "id"), name, {}});
    }
    return list;
}
inline Obj bindings(Arr projects, Obj saved = {}) {
    Obj result;
    for (auto a : actionsFor(projects))
        result[a.id] = saved.value(a.id).toString(a.initial);
    return result;
}
inline QString native(QString value) {
    return QKeySequence(value).toString(QKeySequence::NativeText);
}
inline QString conflict(QKeySequence seq, Obj keys, QList<Binding> actions, QString current) {
    auto key = seq[0].key();
    auto mods = seq[0].keyboardModifiers();
    if (!(key >= Qt::Key_F1 && key <= Qt::Key_F24) &&
        !(mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)))
        return "Добавьте Ctrl, Alt или ⌘ либо нажмите F1–F24.";
    auto text = seq.toString();
    static const QStringList reserved = {
        "Ctrl+Q",       "Ctrl+R",       "Ctrl+H", "Ctrl+M", "Ctrl+Z",
        "Ctrl+X",       "Ctrl+C",       "Ctrl+V", "Ctrl+A", "Ctrl+Shift+Z",
        "Ctrl+Shift+C", "Ctrl+Shift+V", "Alt+F4",
#ifdef Q_OS_MACOS
        "Meta+Shift+C", "Meta+Shift+V"
#endif
    };
#ifdef Q_OS_MACOS
    bool terminal = mods == Qt::MetaModifier;
#else
    bool terminal = mods == Qt::ControlModifier && key != Qt::Key_B && key != Qt::Key_J;
#endif
    if ((terminal && key >= Qt::Key_A && key <= Qt::Key_Z) || reserved.contains(text))
        return "Это сочетание используется системой, редактором или терминалом.";
    for (auto a : actions)
        if (a.id != current && QKeySequence(str(keys, a.id)) == seq)
            return "Уже назначено для действия «" + a.title + "».";
    return {};
}
class Capture : public QPushButton {
  public:
    std::function<bool(QKeySequence)> assign;
    QString normal;
    void reset() {
        setChecked(false);
        setText(normal);
    }
    Capture() {
        setCheckable(true);
        setAutoDefault(false);
        setMinimumWidth(172);
        connect(this, &QPushButton::toggled, this, [this](bool on) {
            setText(on ? "Нажмите клавиши…" : normal);
            if (on)
                setFocus();
        });
    }
    void focusOutEvent(QFocusEvent *e) override {
        reset();
        QPushButton::focusOutEvent(e);
    }
    bool event(QEvent *e) override {
        if (isChecked() && e->type() == QEvent::ShortcutOverride) {
            e->accept();
            return true;
        }
        if (isChecked() && e->type() == QEvent::KeyPress) {
            auto k = static_cast<QKeyEvent *>(e);
            if (k->key() == Qt::Key_Escape) {
                reset();
                return true;
            }
            if (k->isAutoRepeat() || (k->key() >= Qt::Key_Shift && k->key() <= Qt::Key_Alt) ||
                k->key() == Qt::Key_unknown)
                return true;
            auto chord = k->keyCombination();
            if (k->key() == Qt::Key_Backtab)
                chord = QKeyCombination(k->modifiers() | Qt::ShiftModifier, Qt::Key_Tab);
            if (assign(QKeySequence(chord)))
                reset();
            return true;
        }
        return QPushButton::event(e);
    }
};
class Preferences : public QDialog {
    QList<Binding> actions;
    QMap<QString, Capture *> fields;
    QLabel *warning = label("");
    void updateKeys() {
        for (auto a : actions) {
            auto b = fields.value(a.id);
            b->normal = native(str(keys, a.id));
            if (b->normal.isEmpty())
                b->normal = "Не назначено";
            b->reset();
        }
        warning->clear();
    }

  public:
    Obj keys;
    QSpinBox *historyDays = new QSpinBox;
    QString color, syntaxName, localCredentialId;
    Preferences(QWidget *owner, Obj db, Arr projects, std::function<void(QString, QString)> preview,
                std::function<void(QWidget *)> about)
        : QDialog(owner), actions(actionsFor(projects)),
          keys(bindings(projects, db["shortcuts"].toObject())),
          color(db["accent"].toString("#80c5ff")), syntaxName(syntax),
          localCredentialId(str(db, "localCredentialId")) {
        setWindowTitle("Настройки приложения");
        resize(qMin(860, screen()->availableGeometry().width() - 50), qMin(630, screen()->availableGeometry().height() - 90));
        auto body = new QVBoxLayout(this);
        body->setContentsMargins(22, 18, 22, 18);
        auto title = row(body);
        title->addWidget(label("Настройки приложения", "heading"));
        title->addStretch();
        title->addWidget(button("", "О программе", [this, about] { about(this); }, "О программе"));
        auto split = row(body);
        body->setStretchFactor(split, 1);
        split->setSpacing(18);
        auto tree = new QTreeWidget;
        tree->setObjectName("settingsTree");
        tree->setHeaderHidden(true);
        tree->setFixedWidth(206);
        tree->setIndentation(14);
        tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        split->addWidget(tree);
        auto pages = new QStackedWidget;
        split->addWidget(pages, 1);
        QVBoxLayout *list = nullptr;
        auto section = [&](QString caption, QTreeWidgetItem *parent = nullptr) {
            if (list)
                list->addStretch();
            auto item = new QTreeWidgetItem(parent ? parent : tree->invisibleRootItem(), {caption});
            auto scroll = new QScrollArea;
            scroll->setWidgetResizable(true);
            auto content = new QWidget;
            list = new QVBoxLayout(content);
            list->setSpacing(12);
            list->setContentsMargins(0, 8, 12, 12);
            scroll->setWidget(content);
            item->setData(0, Qt::UserRole, pages->addWidget(scroll));
            return item;
        };
        auto appearance = section("Оформление");
        list->addWidget(label("Акцентный цвет", "heading"));
        auto swatches = row(list);
        swatches->setSpacing(10);
        auto custom = new QPushButton;
        custom->setAutoDefault(false);
        custom->setMinimumWidth(155);
        auto note = label("", "muted");
        auto example = new QPlainTextEdit("# Последние изменения в проекте\ncd \"$HOME/projects\" "
                                          "&& git status --short\ngit log --oneline | head -n 5");
        example->setReadOnly(true);
        example->setObjectName("shell");
        example->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        example->setFixedHeight(88);
        auto high = new ShellHighlight(example->document());
        auto choose = [=](QString v) {
            color = v;
            preview(color, syntaxName);
            custom->setText("Свой цвет · " + color);
            note->setText(accent == color ? "" : "Для читаемости оттенок осветлён до " + accent);
            note->setVisible(accent != color);
            high->rehighlight();
            for (auto b : findChildren<QPushButton *>("swatch")) {
                auto value = b->property("value").toString();
                b->setStyleSheet(QString("background:%1;border:2px solid %2;border-radius:13px")
                                     .arg(value, value == v ? "white" : "transparent"));
            }
        };
        for (auto v : palettes("palette")) {
            auto entry = v.toArray();
            auto value = entry[1].toString();
            auto b = button("", entry[0].toString(), [=] { choose(value); });
            b->setObjectName("swatch");
            b->setProperty("value", value);
            b->setFixedSize(27, 27);
            swatches->addWidget(b);
        }
        connect(custom, &QPushButton::clicked, this, [=] {
            auto v = QColorDialog::getColor(QColor(color), this, "Свой цвет");
            if (v.isValid())
                choose(v.name());
        });
        swatches->addStretch();
        swatches = row(list);
        swatches->addWidget(custom);
        swatches->addWidget(
            button("", "Вернуть исходный цвет", [=] { choose("#80c5ff"); }, "Сбросить"));
        swatches->addStretch();
        list->addWidget(note);
        section("Подсветка команд", appearance);
        list->addWidget(label("Тема подсветки команд", "heading"));
        auto combo = themeBox("syntax", syntaxName);
        combo->setObjectName("syntaxTheme");
        list->addWidget(combo);
        list->addWidget(example);
        connect(combo, &QComboBox::currentIndexChanged, this, [=] {
            syntaxName = combo->currentData().toString();
            choose(color);
        });
        choose(color);
#ifndef Q_OS_WIN
        section("Пароль sudo");
        list->addWidget(label("Локальный пароль sudo", "heading"));
        auto info = label("Для всех локальных вкладок на этом компьютере. Для SSH задайте пароль в проекте.", "muted");
        info->setWordWrap(true);
        list->addWidget(info);
        auto password = new QLineEdit;
        password->setObjectName("localPassword");
        password->setEchoMode(QLineEdit::Password);
        password->setPlaceholderText(localCredentialId.isEmpty() ? "Введите пароль" : "Сохранён · введите для замены");
        list->addWidget(password);
        auto clearPassword = new QCheckBox("Удалить сохранённый пароль");
        clearPassword->setVisible(!localCredentialId.isEmpty());
        list->addWidget(clearPassword);
        connect(clearPassword, &QCheckBox::toggled, password, &QLineEdit::setDisabled);
        auto hint = label("Когда терминал запросит пароль, нажмите значок ключа рядом с вкладками. "
                          "Ключ отправляет пароль и Enter. Нажимайте только при запросе пароля sudo.", "muted");
        hint->setWordWrap(true);
        list->addWidget(hint);
#endif
        section("История передач");
        list->addWidget(label("История передач для всех проектов", "heading"));
        auto retention = row(list);
        retention->setSpacing(10);
        retention->addWidget(label("Срок хранения, дней"));
        historyDays->setRange(0, 3650);
        historyDays->setSpecialValueText("Не хранить");
        retention->addWidget(historyDays, 1);
        auto historyHint = label("", "muted");
        historyHint->setWordWrap(true);
        list->addWidget(historyHint);
        auto updateHint = [historyHint](int days) {
            historyHint->setText(days
                ? "При сокращении срока старые записи будут удалены после сохранения."
                : "После сохранения вся история передач будет удалена. Новые записи сохраняться не будут.");
        };
        connect(historyDays, &QSpinBox::valueChanged, this, updateHint);
        updateHint(historyDays->value());
        auto shortcuts = section("Горячие клавиши");
        list->addWidget(label("Горячие клавиши", "heading"));
        list->addWidget(label("Нажмите на сочетание и введите новое. Esc отменяет ввод.", "muted"));
        bool first = true;
        for (auto a : actions) {
            if (first && a.id.startsWith("project:")) {
                first = false;
                section("Проекты", shortcuts);
                list->addWidget(label("Быстрый переход к проекту", "heading"));
            }
            auto r = row(list);
            auto title = label(a.title);
            title->setWordWrap(true);
            r->addWidget(title, 1);
            auto b = new Capture;
            b->setObjectName(a.id);
            b->setAccessibleName(a.title);
            fields.insert(a.id, b);
            b->assign = [=](QKeySequence seq) {
                auto error = conflict(seq, keys, actions, a.id);
                if (!error.isEmpty()) {
                    warning->setText(error);
                    return false;
                }
                keys[a.id] = seq.toString();
                updateKeys();
                return true;
            };
            r->addWidget(b);
            r->addWidget(button("X", "Убрать сочетание", [=] {
                keys[a.id] = "";
                updateKeys();
            }));
        }
        list->addStretch();
        tree->expandAll();
        warning->setWordWrap(true);
        warning->setStyleSheet("color:#ff8996");
        body->addWidget(warning);
        auto controls = row(body);
        auto resetKeys = button(
            "", "Сбросить клавиши",
            [=] {
                keys = bindings(projects);
                updateKeys();
            },
            "Сбросить клавиши");
        controls->setContentsMargins(0, 14, 0, 0);
        connect(tree, &QTreeWidget::currentItemChanged, this, [=](QTreeWidgetItem *item) {
            if (!item)
                return;
            pages->setCurrentIndex(item->data(0, Qt::UserRole).toInt());
            resetKeys->setVisible(item == shortcuts || item->parent() == shortcuts);
            warning->clear();
        });
        tree->setCurrentItem(appearance);
        controls->addStretch();
        auto dismiss = button("", "Отмена", [this] { reject(); }, "Отмена");
        dismiss->setProperty("tone", "neutral");

        auto save = button("", "Сохранить", [=] {
#ifndef Q_OS_WIN
            const bool clear = clearPassword->isChecked();
            if (!savePassword(localCredentialId, clear, clear ? QString() : password->text())) {
                warning->setText("Не удалось сохранить пароль. Проверьте доступ к системному хранилищу.");
                return;
            }
#endif
            accept();
        }, "Сохранить");
        save->setObjectName("primary");
        controls->addWidget(save);
        controls->addWidget(resetKeys);
        controls->addWidget(dismiss);
        controls->addStretch();
        updateKeys();
    }
};
} // namespace ui
