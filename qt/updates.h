#pragma once
#include "installer.h"
#include <QtNetwork>

namespace ui {
inline QString nativeSuffix() {
#ifdef Q_OS_MACOS
    return "macos-" + QSysInfo::currentCpuArchitecture() + ".zip";
#elif defined(Q_OS_WIN)
    return "windows-x64.zip";
#else
    return "linux-x64.deb";
#endif
}
inline Release nativeRelease(const Arr &releases) {
    Release best;
    const QString base = "https://github.com/sseekkiirr/t-launcher/releases/download/";
    const QString suffix = nativeSuffix();
    const QRegularExpression pattern("^t-launcher-qt-([0-9]+\\.[0-9]+\\.[0-9]+)-" +
                                     QRegularExpression::escape(suffix) + "$");
    for (auto value : releases) {
        auto r = value.toObject();
        auto tag = str(r, "tag_name");
        if (r["prerelease"].toBool() || r["draft"].toBool())
            continue;
        for (auto v : r["assets"].toArray()) {
            auto file = v.toObject();
            auto name = str(file, "name");
            auto match = pattern.match(name);
            if (!match.hasMatch())
                continue;
            auto version = match.captured(1);
            if (tag != "v" + version && tag != "qt-v" + version)
                continue;
            if (str(file, "browser_download_url") != base + tag + "/" + name)
                continue;
            auto digest = str(file, "digest");
            auto size = file["size"].toInteger();
            if (!digest.contains(QRegularExpression("^sha256:[0-9a-fA-F]{64}$")) || size <= 0 ||
                size > 512 * 1024 * 1024)
                continue;
            auto n = QVersionNumber::fromString(version);
            if (n > QVersionNumber::fromString(TL_RELEASE) &&
                n > QVersionNumber::fromString(best.version))
                best = {version,
                        QUrl("https://github.com/sseekkiirr/t-launcher/releases/tag/" + tag),
                        QUrl(base + tag + "/" + name),
                        QByteArray::fromHex(digest.mid(7).toLatin1()), size};
        }
    }
    return best;
}
inline QByteArray packageHash(const QByteArray &manifest, const QString &file) {
    QByteArray digest;
    for (auto line : manifest.split('\n')) {
        line = line.trimmed();
        if (line.mid(64) != "  " + file.toUtf8())
            continue;
        if (!digest.isEmpty() || !QRegularExpression("^[a-fA-F0-9]{64}$")
                                      .match(QString::fromLatin1(line.left(64))).hasMatch())
            return {};
        digest = QByteArray::fromHex(line.left(64));
    }
    return digest;
}

using UpdateResult = std::function<void(Release, QString)>;
inline void releaseRequest(QNetworkAccessManager *manager, QUrl url, bool head,
                           std::function<void(QNetworkReply *)> done, int redirects = 5) {
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "t-launcher-qt");
    request.setTransferTimeout(15000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    auto reply = head ? manager->head(request) : manager->get(request);
    QObject::connect(reply, &QIODevice::readyRead, manager, [reply] {
        if (reply->bytesAvailable() > 65536)
            reply->abort();
    });
    QObject::connect(reply, &QNetworkReply::finished, manager, [=] {
        reply->deleteLater();
        auto next = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        if (redirects && !next.isEmpty() && downloadSite(url.resolved(next)))
            return releaseRequest(manager, url.resolved(next), head, done, redirects - 1);
        done(reply);
    });
}

// GitHub's public release URLs remain available when the REST quota runs out.
inline void publicRelease(QNetworkAccessManager *manager, QString error, UpdateResult done) {
    const QString base = "https://github.com/sseekkiirr/t-launcher/releases/";
    releaseRequest(manager, QUrl(base + "latest"), true, [=](QNetworkReply *latest) {
        const auto target = latest->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        const auto tag = target.fileName();
        if (latest->error() || target != QUrl(base + "tag/" + tag) ||
            !QRegularExpression("^v[0-9]+[.][0-9]+[.][0-9]+$").match(tag).hasMatch())
            return done({}, error);
        const auto version = tag.mid(1);
        if (QVersionNumber::fromString(version) <= QVersionNumber::fromString(TL_RELEASE))
            return done({}, {});
        const auto prefix = base + "download/" + tag + "/";
        const auto file = "t-launcher-qt-" + version + "-" + nativeSuffix();
        releaseRequest(manager, QUrl(prefix + "SHA256SUMS"), false, [=](QNetworkReply *sums) {
            const auto hash = packageHash(sums->readAll(), file);
            if (sums->error() || sums->attribute(QNetworkRequest::HttpStatusCodeAttribute) != 200 ||
                hash.size() != 32)
                return done({}, error);
            QUrl package(prefix + file);
            releaseRequest(manager, package, true, [=](QNetworkReply *asset) {
                auto size = asset->header(QNetworkRequest::ContentLengthHeader).toLongLong();
                if (asset->error() || asset->attribute(QNetworkRequest::HttpStatusCodeAttribute) != 200 ||
                    size <= 0 || size > 512 * 1024 * 1024)
                    return done({}, error);
                done({version, target, package, hash, size}, {});
            });
        });
    }, 0);
}

inline void checkUpdates(QWidget *context, UpdateResult result) {
    auto manager = new QNetworkAccessManager(context);
    auto done = [=](Release r, QString error) {
        manager->deleteLater();
        result(r, error);
    };
    QNetworkRequest request(QUrl("https://api.github.com/repos/sseekkiirr/t-launcher/releases"));
    request.setRawHeader("User-Agent", "t-launcher-qt");
    request.setTransferTimeout(15000);
    auto reply = manager->get(request);
    QObject::connect(reply, &QNetworkReply::finished, context, [=] {
        auto data = QJsonDocument::fromJson(reply->readAll());
        if (!reply->error() && data.isArray())
            return done(nativeRelease(data.array()), {});
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QString error = "Не удалось проверить обновления. ";
        if (code == 429 || (code == 403 && reply->rawHeader("X-RateLimit-Remaining") == "0")) {
            error += "Исчерпан лимит запросов GitHub.";
            const auto reset = reply->rawHeader("X-RateLimit-Reset").toLongLong();
            if (reset > QDateTime::currentSecsSinceEpoch())
                error += " Повторите после " + QDateTime::fromSecsSinceEpoch(reset).toString("HH:mm:ss") + ".";
        } else if (code >= 400)
            error += "GitHub вернул HTTP " + QString::number(code) + ".";
        else
            error += reply->error() ? reply->errorString() : QString("Некорректный ответ GitHub.");
        publicRelease(manager, error, done);
    });
}
#ifdef Q_OS_MACOS
inline QString macInstallProblem(const QString &target) {
    if (target.contains("/AppTranslocation/"))
        return "macOS запустила приложение из временной папки только для чтения. "
               "Закройте t-launcher. В Finder переместите приложение из «Загрузок» в "
               "«Программы», запустите его оттуда и повторите обновление.";
    if (!QFileInfo(target).dir().isReadable() || !QFileInfo(QFileInfo(target).absolutePath()).isWritable())
        return "Нет доступа на запись в папку " + QFileInfo(target).absolutePath() +
               ". Переместите приложение через Finder в «Программы» вашей учётной записи и откройте заново.";
    return {};
}
#endif

inline void fitUpdateButton(QPushButton *action) {
    // Measure after parenting so the bold dialog font is active. QSS adds padding and borders.
    action->ensurePolished();
    const int textWidth = action->fontMetrics().horizontalAdvance(action->text());
    action->setStyleSheet(QString("QPushButton { min-width:%1px; }").arg(qMax(68, textWidth + 4)));
    action->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

inline bool confirmUpdate(QWidget *parent, const QString &question) {
    QMessageBox box(QMessageBox::NoIcon, "Обновление", question, QMessageBox::NoButton, parent);
    box.setTextFormat(Qt::PlainText);
    auto cancel = box.addButton("Отмена", QMessageBox::RejectRole);
    auto install = box.addButton("Установить и перезапустить", QMessageBox::AcceptRole);
    install->setObjectName("primary");
    fitUpdateButton(install);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    box.exec();
    return box.clickedButton() == install;
}

inline void aboutQtBuild(QWidget *parent, bool automatic, std::function<void(bool)> setAutomatic,
                         bool check = false) {
    QDialog dialog(parent);
    dialog.setWindowTitle("О программе");
    dialog.resize(495, 295);
    auto body = new QVBoxLayout(&dialog);
    body->setContentsMargins(24, 22, 24, 22);
    body->setSpacing(14);
    body->addWidget(label("t-launcher · Qt", "heading"));
    body->addWidget(label("Версия " + QString::fromUtf8(TL_RELEASE) + " · сборка " +
                              QString::fromUtf8(TL_VERSION) + " · Qt " + QString(qVersion()) +
                              " · " + QSysInfo::prettyProductName() + " · " +
                              QSysInfo::currentCpuArchitecture(),
                          "muted"));
    auto info = label("Менеджер команд, терминал и проводник SFTP. Нативное приложение на C++.");
    info->setWordWrap(true);
    body->addWidget(info);
    auto startup = new QCheckBox("Проверять обновления при запуске");
    startup->setChecked(automatic);
    body->addWidget(startup);
    QObject::connect(startup, &QCheckBox::toggled, &dialog, setAutomatic);
    auto status = label("Проверяются только выпуски Qt для вашей системы.", "muted");
    status->setWordWrap(true);
    body->addWidget(status);
    auto controls = row(body);
    auto update = new QPushButton("Проверить обновления");
    controls->addStretch();
    controls->addWidget(update);
    auto selected = std::make_shared<Release>();
    auto install = new QPushButton("Установить");
    install->setObjectName("primary");
    install->hide();
    controls->addWidget(install);
    auto link = new QPushButton("Релиз");
    link->hide();
    controls->addWidget(link);
    auto close = button("", "Закрыть", [&] { dialog.accept(); }, "Закрыть");
    controls->addWidget(close);
    controls->addStretch();
    for (auto action : {update, link, close})
        action->setProperty("tone", "neutral");
    for (auto action : {update, install, link, close})
        fitUpdateButton(action);
    QObject::connect(link, &QPushButton::clicked, &dialog,
                     [=] { QDesktopServices::openUrl(link->property("release").toUrl()); });
    QObject::connect(install, &QPushButton::clicked, &dialog, [&] {
        auto target = installTarget();
        if (target.isEmpty() || selected->package.isEmpty())
            return;
        auto question = "Установить t-launcher Qt " + selected->version +
                        " и перезапустить?\n"
                        "Открытые сеансы терминала завершатся. Очередь передач сохранится.\n";
#ifdef Q_OS_LINUX
        question += "Система запросит разрешение на установку DEB.";
#elif defined(Q_OS_MACOS)
        const auto problem = macInstallProblem(target);
        if (!problem.isEmpty()) {
            status->setText(problem);
            install->hide();
            return;
        }
        question += "Обновится приложение " + target;
#else
        question += "Предыдущая версия останется рядом с приложением.";
#endif
        if (!confirmUpdate(&dialog, question))
            return;
        Installer installer(&dialog, *selected, target);
        if (installer.exec() == QDialog::Accepted) {
            dialog.accept();
            QTimer::singleShot(0, qApp, [] {
                if (auto active = QApplication::activeModalWidget())
                    active->close();
                QApplication::closeAllWindows();
                QCoreApplication::quit();
            });
        }
    });
    QObject::connect(update, &QPushButton::clicked, &dialog, [&] {
        update->setEnabled(false);
        link->hide();
        install->hide();
        status->setText("Проверяем GitHub…");
        checkUpdates(&dialog, [=](Release r, QString error) {
            update->setEnabled(true);
            *selected = r;
            bool packaged = !installTarget().isEmpty();
            install->setVisible(!r.package.isEmpty() && packaged);
            link->setVisible(!error.isEmpty() || !r.url.isEmpty());
            link->setProperty("release", error.isEmpty() ? r.url : QUrl("https://github.com/sseekkiirr/t-launcher/releases/latest"));
            status->setText(!error.isEmpty() ? error
                            : r.url.isEmpty()
                                ? QString("Новых совместимых выпусков Qt нет.")
                                : "Доступна версия " + r.version +
                                      (packaged ? "." : " · Для установки откройте релиз."));
        });
    });
    if (check)
        update->click();
    dialog.exec();
}
} // namespace ui
