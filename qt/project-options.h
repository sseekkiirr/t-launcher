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
using PasswordReady = std::function<void(QByteArray)>;
inline void lookupSudo(QProcess *proc, QString token, PasswordReady deliver) {
#ifdef Q_OS_LINUX
    // Secret Service can wait for a locked keyring. Keep the UI responsive.
    if (QUuid(token).isNull()) {
        deliver({});
        return;
    }
    auto lookup = new QProcess(proc);
    QObject::connect(lookup, &QProcess::finished, proc, [=](int status, QProcess::ExitStatus exit) {
        auto bytes = lookup->readAllStandardOutput();
        if (bytes.endsWith('\n'))
            bytes.chop(1);
        deliver(status == 0 && exit == QProcess::NormalExit ? std::move(bytes) : QByteArray{});
        lookup->deleteLater();
    });
    QObject::connect(lookup, &QProcess::errorOccurred, proc, [=](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            deliver({});
    });
    QTimer::singleShot(15000, lookup, &QProcess::kill);
    lookup->setStandardInputFile(QProcess::nullDevice());
    lookup->start("/usr/bin/secret-tool", {"lookup", "application", "t-launcher-qt", "project", token});
#else
    Q_UNUSED(proc);
    QByteArray bytes;
    if (!credential(token, "get", bytes))
        bytes.clear();
    deliver(std::move(bytes));
#endif
}

} // namespace ui
#ifdef Q_OS_LINUX
#include "nested-sudo.h"
#endif
namespace ui {
// Never paste a credential into the interactive shell. Only the isolated process
// that produced this invocation's prompt receives a single password line.
inline void watchSudo(Terminal *term, QProcess *proc, QByteArray marker,
                      std::function<void(QProcess *, PasswordReady)> lookupPassword) {
    term->sudoProcess = proc;
    auto pending = std::make_shared<QByteArray>();
    auto expire = new QTimer(proc);
    expire->setSingleShot(true);
    QObject::connect(expire, &QTimer::timeout, proc, [=] {
        // NOPASSWD commands may already be running. Close stdin without killing them.
        proc->setProperty("expired", true);
        proc->closeWriteChannel();
        term->message("[sudo · нет запроса пароля. Для ручного ввода используйте «Вставить».]");
    });
    QObject::connect(proc, &QProcess::started, proc, [=] { expire->start(20000); });
    QObject::connect(proc, &QProcess::readyReadStandardError, proc, [=] {
        *pending += proc->readAllStandardError();
        if (!pending->contains(marker)) {
            if (pending->size() > 16384) {
                int n = pending->size() - marker.size();
                term->message(QString::fromUtf8(pending->left(n)));
                pending->remove(0, n);
            }
            return;
        }
        expire->stop();
        const bool repeated = proc->property("answered").toBool() || pending->count(marker) > 1;
        pending->replace(marker, "");
        if (repeated || proc->property("expired").toBool()) {
            term->message("[sudo · пароль не принят. Проверьте пароль в настройках проекта.]");
            proc->kill();
            return;
        }
        proc->setProperty("answered", true);
        auto deliver = [=](QByteArray secret) {
            if (proc->state() != QProcess::Running) {
                secret.fill(0);
                return;
            }
            if (secret.isEmpty() || secret.contains('\n') || secret.contains('\r')) {
                term->message("[sudo · пароль недоступен. Проверьте системное хранилище.]");
                proc->kill();
            } else {
                proc->write(secret);
                proc->write("\n");
                proc->closeWriteChannel();
            }
            secret.fill(0);
        };
        lookupPassword(proc, deliver);
    });
    QObject::connect(proc, &QProcess::readyReadStandardOutput, proc, [=] {
        expire->stop();
        term->message(QString::fromUtf8(proc->readAllStandardOutput()));
    });
    QObject::connect(proc, &QProcess::finished, proc, [=](int status) {
        expire->stop();
        if (proc->property("cancelled").toBool())
            term->message("[sudo · отменено]");
        else
            term->message(QString::fromUtf8(*pending) + QString("\n[sudo · код %1]").arg(status));
        term->sudoProcess.clear();
        proc->deleteLater();
    });
    QObject::connect(proc, &QProcess::errorOccurred, proc, [=](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            term->message(proc->errorString());
            term->sudoProcess.clear();
            proc->deleteLater();
        }
    });
}
#ifndef Q_OS_WIN
// A private controlling tty scopes sudo's timestamp to this command. Only sudo -v
// reads the password pipe. The program itself runs as the original user.
inline bool privateSudoSession(QProcess *proc, Terminal *term) {
    int master, slave;
    if (::openpty(&master, &slave, nullptr, nullptr, nullptr) != 0)
        return false;
    proc->setProperty("privateTty", master);
    ::fcntl(master, F_SETFL, O_NONBLOCK);
    ::fcntl(master, F_SETFD, FD_CLOEXEC);
    ::fcntl(slave, F_SETFD, FD_CLOEXEC);
    QObject::connect(proc, &QObject::destroyed, [master, slave] {
        ::close(master);
        ::close(slave);
    });
    proc->setChildProcessModifier([slave] {
        if (::setsid() < 0 || ::ioctl(slave, TIOCSCTTY, 0) < 0)
            _exit(125);
    });
    auto tty = new QSocketNotifier(master, QSocketNotifier::Read, proc);
    QObject::connect(tty, &QSocketNotifier::activated, proc, [=] {
        char data[4096];
        auto n = ::read(master, data, sizeof(data));
        if (n <= 0)
            tty->setEnabled(false);
        else
            term->message(QString::fromUtf8(data, n));
    });
    return true;
}
#endif

inline void runSudo(QWidget *owner, Terminal *term, Obj project, QString code, bool validate = false) {
    if (term->sudoProcess) {
        term->message("[sudo уже выполняется · Ctrl+C для отмены]");
        term->setFocus();
        return;
    }
    auto host = str(project, "host"), folder = str(project, "folder");
    QMessageBox confirm(QMessageBox::Warning, "sudo", "Использовать пароль sudo?",
                        QMessageBox::Cancel, owner);
    if (validate)
        confirm.setText("Подтвердить sudo и запустить команду от вашего пользователя?");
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
    auto cmd = (host.isEmpty() ? QString("/usr/bin/sudo") : QString("sudo")) +
               " -k -S -p " + marker + " " + code.mid(4).trimmed();
    auto proc = new QProcess(term);
#ifndef Q_OS_WIN
    if (validate) {
        if (!host.isEmpty() || !privateSudoSession(proc, term)) {
            term->message("[sudo · не удалось создать отдельный сеанс]");
            delete proc;
            return;
        }
#ifdef Q_OS_LINUX
        if (!setupAskpass(proc, str(project, "credentialId"))) {
            term->message("[sudo · не удалось подготовить помощник авторизации]");
            delete proc;
            return;
        }
#endif
        cmd = "/usr/bin/sudo -S -p " + marker + " -v && ";
#ifndef Q_OS_LINUX
        cmd += "/usr/bin/sudo -n -v </dev/null && ";
#endif
        cmd += "exec /bin/sh -c " + shellQuote(code) + " </dev/tty 2>/dev/tty";
    } else {
        proc->setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);
    }
#endif
    watchSudo(term, proc, marker.toUtf8(), [token = str(project, "credentialId")](QProcess *p, PasswordReady ready) {
        lookupSudo(p, token, ready);
    });
    term->message("[sudo · " + folder + " · Ctrl+C для отмены]");
    term->setFocus();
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
