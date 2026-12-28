#pragma once
#include "preferences.h"
namespace ui {
struct ProjectChanges {
    bool connectionChanged = false;
    bool resetSessions, resetExplorer, resetLayout;
    ProjectChanges(const Obj &before, const Obj &after, bool remove) {
        for (auto key : {"host", "port", "key"})
            connectionChanged |= before[key].toVariant().toString() != after[key].toVariant().toString();
        resetSessions = remove || connectionChanged || str(before, "folder") != str(after, "folder");
        resetExplorer = resetSessions || str(before, "localFolder") != str(after, "localFolder") ||
                        before["remoteLeft"].toBool() != after["remoteLeft"].toBool();
        resetLayout = resetSessions || !after["rememberLayout"].toBool();
    }
};
struct ProjectOptions {
    QComboBox *connection = nullptr, *palette = nullptr;
    QCheckBox *retry = nullptr, *clear = nullptr;
    QLineEdit *password = nullptr;
    QLineEdit *localFolder = nullptr;
    QPushButton *remoteLeft = nullptr;
    bool remote() const { return connection->currentIndex() == 1; }
    void build(QFormLayout &form, Obj item, QLineEdit *host, QLineEdit *port, QLineEdit *key,
               QLineEdit *folder, QCheckBox *automatic) {
        auto owner = form.parentWidget();
        connection = new QComboBox;
        connection->addItems({"Локальный", "SSH"});
        connection->setCurrentIndex(!host->text().isEmpty());
        form.insertRow(1, "Подключение", connection);
        QStringList hosts, keys;
        QDir ssh(QDir::homePath() + "/.ssh");
        QFile config(ssh.filePath("config"));
        if (config.open(QFile::ReadOnly)) {
            while (!config.atEnd()) {
                auto line = QString::fromUtf8(config.readLine()).section('#', 0, 0).simplified();
                auto opt = line.section(' ', 0, 0).toLower(), value = line.section(' ', 1);
                if (opt == "host") {
                    for (auto name : value.split(' ', Qt::SkipEmptyParts))
                        if (name.contains(QRegularExpression("^[a-zA-Z0-9_.-]+$")))
                            hosts << name;
                } else if (opt == "identityfile") {
                    value.remove('"');
                    if (value.startsWith("~/"))
                        value = QDir::homePath() + value.mid(1);
                    keys << value;
                }
            }
        }
        for (auto pub : ssh.entryList({"*.pub"}, QDir::Files)) {
            auto k = ssh.filePath(pub.chopped(4));
            if (QFileInfo::exists(k))
                keys << k;
        }
        auto suggest = [](QLineEdit *field, QStringList values) {
            values.removeDuplicates();
            if (values.isEmpty())
                return;
            auto c = new QCompleter(values, field);
            c->setCaseSensitivity(Qt::CaseInsensitive);
            field->setCompleter(c);
            auto a = field->addAction(icon("ChevronDown"), QLineEdit::TrailingPosition);
            QObject::connect(a, &QAction::triggered, field, [=] {
                field->setFocus();
                c->setCompletionPrefix("");
                c->complete();
            });
        };
        suggest(host, hosts);
        suggest(key, keys);
        host->setPlaceholderText("user@host или псевдоним SSH");
        port->setPlaceholderText("Из настроек SSH");
        key->setPlaceholderText("Автоматически");
        auto directoryOptions = QFileDialog::Options(QFileDialog::ShowDirsOnly);
#ifdef Q_OS_LINUX
        directoryOptions |= QFileDialog::DontUseNativeDialog;
#endif
        auto browse = folder->addAction(icon("Folder"), QLineEdit::TrailingPosition);
        QObject::connect(browse, &QAction::triggered, owner, [=] {
            auto dir = QFileDialog::getExistingDirectory(owner, "Рабочая папка", folder->text(), directoryOptions);
            if (!dir.isEmpty())
                folder->setText(dir);
        });
        localFolder = new QLineEdit(item["localFolder"].toString("~"));
        auto choose = localFolder->addAction(icon("Folder"), QLineEdit::TrailingPosition);
        QObject::connect(choose, &QAction::triggered, owner, [=] {
            auto dir = QFileDialog::getExistingDirectory(owner, "Локальная папка", localFolder->text(), directoryOptions);
            if (!dir.isEmpty())
                localFolder->setText(dir);
        });
        form.addRow("Локальная папка", localFolder);
        auto sides = new QWidget;
        auto bar = new QHBoxLayout(sides);
        bar->setContentsMargins(0, 0, 0, 0);
        bar->setSpacing(0);
        remoteLeft = new QPushButton("Слева");
        auto right = new QPushButton("Справа");
        for (auto b : {remoteLeft, right}) {
            b->setCheckable(true);
            b->setAutoExclusive(true);
            bar->addWidget(b);
        }
        remoteLeft->setStyleSheet("border-radius:14px;border-top-right-radius:0;border-bottom-right-radius:0");
        right->setStyleSheet("border-radius:14px;border-top-left-radius:0;border-bottom-left-radius:0");
        (item["remoteLeft"].toBool() ? remoteLeft : right)->setChecked(true);
        form.addRow("SSH в проводнике", sides);
        retry = new QCheckBox("Переподключаться при обрыве SSH");
        retry->setToolTip("До трёх попыток через 3, 6 и 12 секунд. Команды не повторяются.");
        retry->setChecked(item["autoReconnect"].toBool());
        form.addRow(retry);
        palette = themeBox("terminal", str(item, "terminalTheme"));
        palette->setObjectName("terminalTheme");
        form.addRow("Тема терминала", palette);
        auto sample = new QLabel;
        sample->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        form.addRow("", sample);
        auto preview = [=] {
            auto name = palette->currentData().toString();
            auto t = theme("terminal", name);
            auto ansi = colors("terminal", name, "ansi");
            sample->setStyleSheet(QString("background:%1;color:%2;border-radius:6px;padding:9px")
                                      .arg(t["bg"].toString(), t["fg"].toString()));
            sample->setText(
                QString("<font color='%1'>user@host</font> <font color='%2'>~/app</font> $ git "
                        "status <font color='%3'>█</font>")
                    .arg(ansi[2], ansi[4], t["cursor"].toString(accent)));
        };
        QObject::connect(palette, &QComboBox::currentIndexChanged, owner, preview);
        preview();
        password = new QLineEdit;
        password->setEchoMode(QLineEdit::Password);
        bool stored = !str(item, "credentialId").isEmpty();
        password->setPlaceholderText(stored ? "Сохранён · введите для замены" : "Необязательно");
        form.addRow("Пароль sudo", password);
        clear = new QCheckBox("Удалить сохранённый пароль");
        form.addRow(clear);
        QObject::connect(clear, &QCheckBox::toggled, password, &QLineEdit::setDisabled);
        auto note = label("При смене SSH-подключения сохранённый пароль удаляется.", "muted");
        note->setWordWrap(true);
        form.addRow(note);
        auto show = [=, &form] {
            for (QWidget *w : QList<QWidget *>{host, key, port, automatic, retry})
                form.setRowVisible(w, remote());
            browse->setVisible(!remote());
            static_cast<QLabel *>(form.labelForField(folder))->setText(
                remote() ? "Папка на сервере" : "Рабочая папка");
            for (QWidget *w : QList<QWidget *>{localFolder, sides, password, note})
                form.setRowVisible(w, remote());
            form.setRowVisible(clear, stored && remote());
        };
        QObject::connect(connection, &QComboBox::currentIndexChanged, owner, show);
        show();
    }
    bool save(Obj &item, bool changed, bool remove) {
        auto token = str(item, "credentialId");
        if (!savePassword(token, remove || clear->isChecked() || changed,
                          !remove && !clear->isChecked() && !password->isHidden() ? password->text() : QString()))
            return false;
        item["credentialId"] = token;
        item["terminalTheme"] = palette->currentData().toString();
        item["autoReconnect"] = remote() && retry->isChecked();
        return true;
    }
};
} // namespace ui
