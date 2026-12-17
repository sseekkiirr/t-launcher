#pragma once
#include "preferences.h"
namespace ui {
bool credential(QString, QString, QByteArray &);
inline QString shellQuote(QString input) { return "'" + input.replace("'", "'\\''") + "'"; }
inline QString shellDirectory(QString folder) {
    if (folder.isEmpty() || folder == "~")
        return "\"$HOME\"";
    if (folder.startsWith("~/"))
        return "\"$HOME\"/" + shellQuote(folder.mid(2));
    return shellQuote(folder);
}
inline void runSudo(QWidget *owner, Terminal *term, Obj project, QString code) {
    auto host = str(project, "host"), folder = str(project, "folder");
    QMessageBox confirm(QMessageBox::Warning, "sudo", "Использовать пароль sudo?",
                        QMessageBox::Cancel, owner);
    confirm.setTextFormat(Qt::PlainText);
    confirm.setInformativeText((host.isEmpty() ? QString("Этот компьютер") : host) + " · " +
                               folder + "\n" + code);
    auto run = confirm.addButton("Выполнить", QMessageBox::AcceptRole);
    confirm.setDefaultButton(QMessageBox::Cancel);
    QPointer<Terminal> target = term;
    confirm.exec();
    if (confirm.clickedButton() != run || !target)
        return;
    auto marker = id();
    auto cmd = "sudo -k -S -p " + marker + " " + code.mid(4).trimmed();
    auto proc = new QProcess(term);
    auto data = std::make_shared<QByteArray>();
    auto token = str(project, "credentialId");
    QObject::connect(proc, &QProcess::readyReadStandardError, proc, [=] {
        *data += proc->readAllStandardError();
        if (!proc->property("answered").toBool() && data->contains(marker.toUtf8())) {
            proc->setProperty("answered", true);
            data->replace(marker.toUtf8(), "");
            QByteArray secret;
            if (credential(token, "get", secret) && !secret.isEmpty()) {
                proc->write(secret);
                proc->write("\n");
            } else {
                proc->kill();
                *data += "Не удалось прочитать пароль из системного хранилища.";
            }
            secret.fill(0);
            proc->closeWriteChannel();
        }
    });
    QObject::connect(proc, &QProcess::readyReadStandardOutput, proc,
                     [=] { term->message(QString::fromUtf8(proc->readAllStandardOutput())); });
    QObject::connect(proc, &QProcess::finished, proc, [=](int status) {
        term->message(QString::fromUtf8(*data) + QString("\n[sudo · код %1]").arg(status));
        proc->deleteLater();
    });
    QObject::connect(proc, &QProcess::errorOccurred, proc, [=](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            term->message(proc->errorString());
            proc->deleteLater();
        }
    });
    term->message("[sudo · " + folder + "]");
    if (host.isEmpty()) {
        if (folder.isEmpty() || folder == "~")
            folder = QDir::homePath();
        if (folder.startsWith("~/"))
            folder = QDir::homePath() + folder.mid(1);
        proc->setWorkingDirectory(folder);
        proc->start("/bin/sh", {"-c", cmd});
    } else {
        QStringList args = {"-T", "-o", "BatchMode=yes", "-o", "ConnectTimeout=15"};
        if (!str(project, "key").isEmpty())
            args << "-i" << str(project, "key");
        auto port = project["port"].toVariant().toString();
        if (!port.isEmpty())
            args << "-p" << port;
        args << "--" << host << "cd -- " + shellDirectory(folder) + " && " + cmd;
        proc->start("ssh", args);
    }
}
struct ProjectOptions {
    QComboBox *connection = nullptr, *palette = nullptr;
    QCheckBox *retry = nullptr, *autoSudo = nullptr, *clear = nullptr;
    QLineEdit *password = nullptr;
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
        auto browse = folder->addAction(icon("Folder"), QLineEdit::TrailingPosition);
        QObject::connect(browse, &QAction::triggered, owner, [=] {
            auto dir = QFileDialog::getExistingDirectory(owner, "Рабочая папка", folder->text());
            if (!dir.isEmpty())
                folder->setText(dir);
        });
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
        autoSudo = new QCheckBox("Использовать пароль для карточек sudo");
        autoSudo->setChecked(item["useSudo"].toBool());
        form.addRow(autoSudo);
        clear = new QCheckBox("Удалить сохранённый пароль");
        form.addRow(clear);
        auto note = label("При смене SSH-подключения сохранённый пароль удаляется.", "muted");
        note->setWordWrap(true);
        form.addRow(note);
        auto show = [=, &form] {
            for (QWidget *w : QList<QWidget *>{host, key, port, automatic, retry})
                form.setRowVisible(w, remote());
            browse->setVisible(!remote());
#ifdef Q_OS_WIN
            bool allowed = remote();
#else
            bool allowed = true;
#endif
            for (QWidget *w : QList<QWidget *>{password, autoSudo, note})
                form.setRowVisible(w, allowed);
            form.setRowVisible(clear, stored);
        };
        QObject::connect(connection, &QComboBox::currentIndexChanged, owner, show);
        show();
    }
    bool save(Obj &item, bool changed, bool remove) {
        auto token = str(item, "credentialId");
        QByteArray bytes;
        if ((changed || remove || clear->isChecked()) && !token.isEmpty()) {
            if (!credential(token, "delete", bytes))
                return false;
            token.clear();
        }
        if (!remove && !clear->isChecked() && !password->text().isEmpty() &&
            !password->isHidden()) {
            if (token.isEmpty())
                token = id();
            bytes = password->text().toUtf8();
            bool ok = credential(token, "set", bytes);
            bytes.fill(0);
            if (!ok)
                return false;
        }
        item["credentialId"] = token;
        item["useSudo"] = !token.isEmpty() && autoSudo->isChecked();
        item["terminalTheme"] = palette->currentData().toString();
        item["autoReconnect"] = remote() && retry->isChecked();
        return true;
    }
};
} // namespace ui
