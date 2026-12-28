#pragma once
#include "project-options.h"

namespace ui {
inline bool invalidCommand(const QString &text) {
    return text.contains(QRegularExpression("[\\x00-\\x08\\x0b-\\x1f\\x7f]"));
}
namespace editor {
inline Obj findGroup(const Arr &groups, const QString &key) {
    for (auto g : groups)
        if (groupId(g.toObject()) == key)
            return g.toObject();
    return {};
}
inline bool groupNameTaken(const Arr &groups, QString scope, QString parent, QString name,
                    QString except = {}) {
    for (auto v : groups) {
        auto g = v.toObject();
        if (groupId(g) != except && str(g, "pid") == scope && str(g, "parent") == parent &&
            str(g, "group") == name)
            return true;
    }
    return false;
}
inline QString removalConflict(const Arr &groups, Obj item) {
    for (auto v : groups) {
        auto child = v.toObject();
        if (str(child, "parent") == groupId(item) &&
            groupNameTaken(groups, str(child, "pid"), str(item, "parent"),
                           str(child, "group"), groupId(item)))
            return str(child, "group");
    }
    return {};
}
} // namespace editor

struct ItemEditor : QDialog {
    const bool project, folder, fresh;
    const Obj item;
    const Arr groups;
    const QString active;
    QString scope, color, newColor;
    bool remove = false;
    ProjectOptions options;
    QLineEdit *name = nullptr, *host = nullptr, *path = nullptr, *port = nullptr,
              *key = nullptr, *desc = nullptr, *newName = nullptr;
    QCheckBox *rememberView = nullptr, *automatic = nullptr, *common = nullptr,
              *createGroup = nullptr;
    QComboBox *glyph = nullptr, *combo = nullptr;
    QPlainTextEdit *code = nullptr, *comment = nullptr;

    ItemEditor(QWidget *owner, bool isProject, bool isFolder, Obj initial, QString parent,
               QString initialScope, QString projectId, Arr groupList, bool allowRemove)
        : QDialog(owner), project(isProject), folder(isFolder),
          fresh(isFolder ? groupId(initial).isEmpty() : str(initial, "id").isEmpty()),
          item(initial), groups(groupList), active(projectId), scope(initialScope) {
        setWindowTitle(folder ? "Группа" : project ? "Проект" : "Команда");
        resize(460, 200);
        auto container = new QVBoxLayout(this);
        area = new QScrollArea;
        area->setWidgetResizable(true);
        container->addWidget(area);
        container->setSpacing(11);
        auto fields = new QWidget;
        area->setWidget(fields);
        form = new QFormLayout(fields);
        form->setVerticalSpacing(12);
        name = field("Название", str(item, folder ? "group" : "name"));
        name->setObjectName("itemName");
        color = str(item, folder ? "groupColor" : "color");
        if (!folder && project) {
            buildProjectFields();
        } else if (!folder) {
            buildCommandFields();
        }
        buildGroupFields(parent);
        auto actions = new QHBoxLayout;
        actions->setSpacing(9);
        actions->addStretch();
        if (!fresh) {
            auto del = button(
                "Trash2", "Удалить",
                [this] {
                    if (folder) {
                        auto conflict = editor::removalConflict(groups, item);
                        if (!conflict.isEmpty()) {
                            QMessageBox::warning(this, "Группа",
                                "На уровень выше уже есть группа «" + conflict +
                                "». Переименуйте или переместите подгруппу перед удалением.");
                            return;
                        }
                    }
                    QMessageBox confirm(QMessageBox::Warning, "Удаление",
                        folder    ? "Удалить группу, сохранив содержимое?"
                        : project ? "Закрыть вкладки и удалить проект с его командами?"
                                  : "Удалить команду?", QMessageBox::Yes | QMessageBox::Cancel, this);
                    confirm.button(QMessageBox::Yes)->setProperty("deleteAction", true);
                    confirm.setDefaultButton(QMessageBox::Cancel);
                    if (confirm.exec() == QMessageBox::Yes) {
                        remove = true;
                        accept();
                    }
                },
                "Удалить");
            del->setObjectName("danger");
            del->setEnabled(allowRemove);
            actions->addWidget(del);
        }
        auto dismiss = button("", "Отмена", [this] { reject(); }, "Отмена");
        dismiss->setProperty("tone", "neutral");
        actions->addWidget(dismiss);
        auto ok = button(
            "", "Сохранить",
            [this] {
                if (name->text().trimmed().isEmpty() ||
                    (code && code->toPlainText().trimmed().isEmpty())) {
                    QMessageBox::warning(this, "t-launcher", "Заполните название и команду.");
                    return;
                }
                if (code && invalidCommand(code->toPlainText())) {
                    QMessageBox::warning(this, "Команда", "Удалите управляющие символы из команды.");
                    return;
                }
                if (host && options.remote() &&
                    (!host->text().trimmed().contains(
                         QRegularExpression("\\A(?!-)[a-zA-Z0-9_.@:-]+\\z")) ||
                     (!port->text().isEmpty() && !port->hasAcceptableInput()))) {
                    QMessageBox::warning(this, "SSH", "Проверьте хост и порт.");
                    return;
                }
                if (folder || createGroup->isChecked()) {
                    auto title = (folder ? name : newName)->text().trimmed();
                    if (title.isEmpty() || editor::groupNameTaken(groups, scope, combo->currentData().toString(),
                                                          title, folder ? groupId(item) : QString())) {
                        QMessageBox::warning(this, "Группа", title.isEmpty() ? "Введите название группы."
                                                                          : "Имя уже занято.");
                        return;
                    }
                }
                accept();
            },
            "Сохранить");
        ok->setDefault(true);
        ok->setObjectName("primary");
        if (fresh)
            ok->setText("Создать");
        actions->insertWidget(1, ok);
        actions->addStretch();
        container->addLayout(actions);
        ensurePolished();
        // Leave room for the entire palette even when a vertical scrollbar appears.
        const int frame = container->contentsMargins().left() + container->contentsMargins().right()
                          + 2 * area->frameWidth() + area->verticalScrollBar()->sizeHint().width();
        const int width = qMax(project && !folder ? 580 : 510, form->minimumSize().width() + frame);
        resize(qMin(width, screen()->availableGeometry().width() - 32),
                 qMin(screen()->availableGeometry().height() - 90,
                      project && !folder ? (options.remote() ? 735 : 560)
                                         : form->sizeHint().height() + 69));
    }

  private:
    QFormLayout *form = nullptr;
    QScrollArea *area = nullptr;
    QLineEdit *field(QString title, QString value) {
        auto line = new QLineEdit(value);
        form->addRow(title, line);
        return line;
    }
    void buildProjectFields() {
        host = field("SSH-хост", str(item, "host"));
        host->setPlaceholderText("Пусто для локального проекта");
        port = field("Порт", item["port"].toVariant().toString());
        port->setValidator(new QIntValidator(1, 65535, port));
        key = field("Ключ SSH", str(item, "key"));
        path = field("Рабочая папка", fresh ? "~" : str(item, "folder"));
        automatic = new QCheckBox("Подключаться при открытии");
        automatic->setChecked(item["autoConnect"].toBool());
        form->addRow(automatic);
        options.build(*form, item, host, port, key, path, automatic);
        rememberView = new QCheckBox("Запоминать вид проекта");
        rememberView->setChecked(item["rememberLayout"].toBool());
        rememberView->setToolTip(
            "Размер терминала, команды или проводник, выбранная группа, панели и папки");
        form->addRow(rememberView);
    }
    void buildCommandFields() {
        desc = field("Описание", str(item, "desc"));
        code = new QPlainTextEdit(str(item, "code"));
        code->setObjectName("shell");
        new ShellHighlight(code->document());
        code->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        form->addRow("Команда", code);
        comment = new QPlainTextEdit(str(item, "comment"));
        comment->setPlaceholderText("Необязательно");
        comment->setMaximumHeight(84);
        form->addRow("Комментарий", comment);
        glyph = new QComboBox;
        for (QString g : {"Shell", "Folder", "Files", "HardDrive", "Monitor", "GitBranch",
                          "Box", "Cloud", "Database", "Rocket", "Star", "Server", "Globe"})
            glyph->addItem(icon(g), g);
        glyph->setCurrentText(str(item, "icon"));
        form->addRow("Значок", glyph);
    }
    void buildGroupFields(QString parent) {
        if (!project) {
            common = new QCheckBox("Показывать во всех проектах");
            common->setChecked(scope.isEmpty());
            common->setEnabled(!folder || fresh);
            form->addRow(common);
        }
        if (!project || folder)
            form->addRow(folder ? "Цвет группы" : "Цвет команды", colorPicker(color));
        combo = new QComboBox;
        auto populate = [this, parent] {
            combo->clear();
            combo->addItem("Без группы", "");
            for (auto v : groups) {
                auto g = v.toObject();
                if (str(g, "pid") != scope)
                    continue;
                QString text = str(g, "group"), ancestor = groupId(g);
                QSet<QString> seen;
                while (!ancestor.isEmpty() && !seen.contains(ancestor)) {
                    seen.insert(ancestor);
                    ancestor = str(editor::findGroup(groups, ancestor), "parent");
                    if (!ancestor.isEmpty())
                        text = str(editor::findGroup(groups, ancestor), "group") + " / " + text;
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
            scope = str(editor::findGroup(groups, parent), "pid");
            common->setChecked(scope.isEmpty());
        }
        if (common)
            connect(common, &QCheckBox::toggled, this, [this, populate](bool global) {
                scope = global ? QString() : active;
                populate();
            });
        populate();
        auto groupLabel = new QLabel(folder ? "Родитель" : "Группа");
        form->addRow(groupLabel, combo);
        if (!folder) {
            createGroup = new QCheckBox("Создать новую группу");
            form->addRow(createGroup);
            newName = field("Название группы", {});
            newName->setObjectName("newGroupName");
            auto colors = colorPicker(newColor);
            form->addRow("Цвет группы", colors);
            auto showGroup = [this, colors, groupLabel](bool visible) {
                form->setRowVisible(newName, visible);
                form->setRowVisible(colors, visible);
                groupLabel->setText(visible ? "Родитель" : "Группа");
                if (visible) {
                    newName->setFocus();
                    QTimer::singleShot(0, newName, [this] { area->ensureWidgetVisible(newName, 0, 65); });
                }
            };
            showGroup(false);
            connect(createGroup, &QCheckBox::toggled, this, showGroup);
        }
    }
};
} // namespace ui
