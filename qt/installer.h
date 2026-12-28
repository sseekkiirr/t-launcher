#pragma once
#include "widgets.h"
#include <QtNetwork>
#ifdef Q_OS_LINUX
#include <sys/stat.h>
#include <sys/sysmacros.h>
#endif

namespace ui {
struct Release {
    QString version;
    QUrl url;
    QUrl package;
    QByteArray hash;
    qint64 bytes = 0;
    bool verified(qint64 size, const QByteArray &digest) const {
        return size == bytes && size > 0 && hash.size() == 32 && digest == hash;
    }
};

inline QString installTarget() {
    auto exe = QCoreApplication::applicationFilePath();
#ifdef Q_OS_MACOS
    QString suffix = "/Contents/MacOS/t-launcher-qt";
    if (exe.endsWith(".app" + suffix))
        return exe.chopped(suffix.size());
    if (exe.endsWith(".app/Contents/MacOS/t-launcher"))
        return exe.chopped(QString("/Contents/MacOS/t-launcher").size());
#elif defined(Q_OS_WIN)
    if (exe.endsWith("/t-launcher-qt/t-launcher-qt.exe", Qt::CaseInsensitive) ||
        exe.endsWith("/t-launcher/t-launcher.exe", Qt::CaseInsensitive))
        return QFileInfo(exe).absolutePath();
#else
    if (exe == "/opt/t-launcher-qt/t-launcher" || exe == "/opt/t-launcher-qt/t-launcher-qt")
        return exe;
#endif
    return {};
}
inline bool downloadSite(const QUrl &url) {
    return url.scheme() == "https" && url.userInfo().isEmpty() && url.port(443) == 443 &&
           QStringList{"github.com", "release-assets.githubusercontent.com",
                       "objects.githubusercontent.com"}
               .contains(url.host());
}

// /proc/locks identifies files by hexadecimal device numbers and decimal inode.
inline bool hasPackageLock(const QByteArray &locks, quint64 deviceMajor, quint64 deviceMinor,
                           quint64 inode) {
    for (const auto &line : locks.split('\n')) {
        auto fields = line.simplified().split(' ');
        if (fields.size() < 6 || fields[3] != "WRITE")
            continue;
        auto file = fields[5].split(':');
        if (file.size() == 3 && file[0].toULongLong(nullptr, 16) == deviceMajor &&
            file[1].toULongLong(nullptr, 16) == deviceMinor && file[2].toULongLong() == inode)
            return true;
    }
    return false;
}

#ifdef Q_OS_LINUX
inline bool packageManagerBusy() {
    // The lock files can exist even when idle. Only observe active locks.
    QFile source("/proc/locks");
    if (!source.open(QIODevice::ReadOnly))
        return false;
    auto locks = source.readAll();
    for (auto path : {"/var/lib/dpkg/lock-frontend", "/var/lib/dpkg/lock"}) {
        struct stat info {};
        if (::stat(path, &info) == 0 &&
            hasPackageLock(locks, major(info.st_dev), minor(info.st_dev), info.st_ino))
            return true;
    }
    return false;
}
#endif

// Only downloaded bytes are staged. Installer code always comes from the installed build.
class Installer : public QDialog {
    Release release;
    QString target;
    QTemporaryDir stage;
    QFile archive;
    QNetworkAccessManager network;
    QCryptographicHash sha{QCryptographicHash::Sha256};
    QProcess process;
    QProgressBar *progress = new QProgressBar;
    QLabel *status = label("");
    QPushButton *cancel = new QPushButton("Отмена");
    QPointer<QNetworkReply> transfer;
    bool installing = false;
    bool finished = false;
    void reject() override {
        if (installing)
            return;
        finished = true;
        if (transfer)
            transfer->abort();
        QDialog::reject();
    }
    void fail(QString reason) {
        if (finished)
            return;
        finished = true;
        installing = false;
        if (transfer)
            transfer->abort();
        progress->hide();
        auto message = new QPlainTextEdit(reason, this);
        message->setReadOnly(true);
        message->setMinimumHeight(140);
        status->hide();
        static_cast<QVBoxLayout *>(layout())->insertWidget(0, message);
        adjustSize();
        cancel->setEnabled(true);
        cancel->setText("Закрыть");
    }
    void run(QString program, QStringList args, std::function<void(QByteArray)> next) {
        process.disconnect(this);
        process.setProgram(program);
        process.setArguments(args);
        connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                fail("Не удалось запустить установщик. " + process.errorString());
        });
        connect(&process, &QProcess::finished, this,
                [this, next](int code, QProcess::ExitStatus state) {
                    if (finished)
                        return;
                    if (code || state != QProcess::NormalExit) {
                        auto error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
#ifdef Q_OS_LINUX
                        if (process.program() == "/usr/bin/pkexec" && code == 2 &&
                            (packageManagerBusy() || error.contains("lock-frontend") ||
                             error.contains("packagekitd"))) {
                            fail("Менеджер пакетов занят. Дождитесь окончания системного обновления "
                                 "и снова нажмите «Установить».\n\n" + error);
                            return;
                        }
#endif
                        fail("Установка не завершена.\n" + error);
                        return;
                    }
                    auto output = process.readAllStandardOutput();
                    QTimer::singleShot(0, this, [this, next, output] {
                        if (!finished)
                            next(output);
                    });
                });
        process.start();
    }
#ifndef Q_OS_LINUX
    void configure(QProcess &p, QString action) {
        p.setWorkingDirectory(QFileInfo(target).absolutePath());
        auto pid = QString::number(QCoreApplication::applicationPid());
#ifdef Q_OS_MACOS
        p.setProgram("/bin/sh");
        p.setArguments({"-c", QString::fromUtf8(resource("mac-update.sh")), "tl-update", action,
                        target, stage.path(), release.version, pid, "launch"});
#else
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("TL_ACTION", action);
        env.insert("TL_CURRENT", QDir::toNativeSeparators(target));
        env.insert("TL_STAGE", QDir::toNativeSeparators(stage.path()));
        env.insert("TL_VERSION", release.version);
        env.insert("TL_PID", pid);
        env.insert("TL_MODE", "launch");
        p.setProgram(env.value("SystemRoot") + "/System32/WindowsPowerShell/v1.0/powershell.exe");
        p.setArguments({"-NoProfile", "-NonInteractive", "-Command",
                        QString::fromUtf8(resource("windows-update.ps1"))});
        p.setProcessEnvironment(env);
#endif
    }
#endif
    void restart() {
        QProcess helper;
#ifdef Q_OS_LINUX
        helper.setProgram("/bin/sh");
        helper.setArguments(
            {"-c", R"(while kill -0 "$1" 2>/dev/null; do sleep 0.2; done; exec "$2")", "tl-restart",
             QString::number(QCoreApplication::applicationPid()), target});
        helper.setWorkingDirectory(QDir::homePath());
#else
        configure(helper, "replace");
#endif
        if (!helper.startDetached()) {
            fail("Не удалось запустить перезапуск приложения. " + helper.errorString());
            return;
        }
#ifndef Q_OS_LINUX
        stage.setAutoRemove(false);
#endif
        finished = true;
        accept();
    }
#ifdef Q_OS_LINUX
    void installDeb(int remaining = 120) {
        if (finished)
            return;
        if (packageManagerBusy()) {
            if (remaining <= 0) {
                fail("Менеджер пакетов всё ещё занят. Дождитесь окончания системного обновления "
                     "и снова нажмите «Установить».");
                return;
            }
            installing = false;
            cancel->setEnabled(true);
            status->setText(QString("Ждём освобождения менеджера пакетов… Осталось до %1 с.").arg(remaining));
            adjustSize();
            QTimer::singleShot(2000, this, [this, remaining] { installDeb(remaining - 2); });
            return;
        }
        installing = true;
        cancel->setEnabled(false);
        status->setText("Подтвердите установку пакета в системном окне.");
        run("/usr/bin/pkexec", {"/usr/bin/dpkg", "--install", archive.fileName()},
            [this](QByteArray) { restart(); });
    }
#endif
    void prepare() {
        installing = true;
        cancel->setEnabled(false);
        status->setText("Проверяем содержимое пакета…");
        progress->setRange(0, 0);
#ifdef Q_OS_LINUX
        run("/usr/bin/dpkg-deb",
            {"--field", archive.fileName(), "Package", "Version", "Architecture"},
            [this](QByteArray out) {
                auto fields = out.split('\n');
                if (!fields.contains("Package: t-launcher-qt") ||
                    !fields.contains("Architecture: amd64") ||
                    !fields.contains("Version: " + release.version.toLatin1())) {
                    fail("Пакет не соответствует версии или платформе.");
                    return;
                }
                installDeb();
            });
#else
        configure(process, "prepare");
        run(process.program(), process.arguments(), [this](QByteArray) { restart(); });
#endif
    }
    void fetch(QUrl url, int remaining = 5) {
        if (remaining < 0 || !downloadSite(url)) {
            fail("Недопустимый адрес загрузки.");
            return;
        }
        QNetworkRequest req(url);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
        req.setRawHeader("User-Agent", "t-launcher-qt");
        req.setTransferTimeout(30000);
        auto reply = network.get(req);
        transfer = reply;
        reply->setReadBufferSize(1024 * 1024);
        auto drain = [this, reply] {
            auto bytes = reply->readAll();
            if (finished ||
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
                return;
            if (archive.size() + bytes.size() > release.bytes ||
                archive.write(bytes) != bytes.size()) {
                fail("Проверьте размер пакета и свободное место на диске.");
                return;
            }
            sha.addData(bytes);
            progress->setValue(int(archive.size() * 100 / release.bytes));
        };
        connect(reply, &QIODevice::readyRead, this, drain);
        connect(reply, &QNetworkReply::finished, this, [=] {
            reply->deleteLater();
            if (finished)
                return;
            transfer = nullptr;
            if (reply->error() != QNetworkReply::NoError) {
                fail("Ошибка загрузки. " + reply->errorString());
                return;
            }
            auto redirect = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            if (!redirect.isEmpty()) {
                fetch(url.resolved(redirect), remaining - 1);
                return;
            }
            drain();
            if (finished)
                return;
            if (!archive.flush() || !release.verified(archive.size(), sha.result())) {
                fail("Размер или SHA-256 не совпадает. Обновление отменено.");
                return;
            }
            archive.close();
            prepare();
        });
    }

  public:
    Installer(QWidget *parent, Release r, QString current)
        : QDialog(parent), release(r), target(current),
#ifdef Q_OS_LINUX
          stage(QDir::tempPath() + "/tl-update-XXXXXX"), archive(stage.filePath("update.deb"))
#else
          stage(QFileInfo(target).absolutePath() + "/.tl-update-XXXXXX"),
          archive(stage.filePath("update.zip"))
#endif
    {
        setWindowTitle("Обновление t-launcher");
        setMinimumWidth(410);
        auto box = new QVBoxLayout(this);
        status->setWordWrap(true);
        box->addWidget(status);
        box->addWidget(progress);
        cancel->setProperty("tone", "neutral");
        box->addWidget(cancel, 0, Qt::AlignHCenter);
        connect(cancel, &QPushButton::clicked, this, &Installer::reject);
        status->setText("Загружаем версию " + release.version + " · " +
                        QLocale().formattedDataSize(release.bytes));
        if (!stage.isValid()) {
            fail("Не удалось создать временную папку для обновления. " + stage.errorString());
            return;
        }
        if (!archive.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            fail("Не удалось создать файл обновления. " + archive.errorString());
            return;
        }
        fetch(release.package);
    }
};
} // namespace ui
