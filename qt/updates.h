#pragma once
#include "widgets.h"
#include <QtNetwork>

namespace ui {
struct Release {
    QString version;
    QUrl url;
};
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
            auto n = QVersionNumber::fromString(version);
            if (n > QVersionNumber::fromString(TL_RELEASE) &&
                n > QVersionNumber::fromString(best.version))
                best = {version,
                        QUrl("https://github.com/sseekkiirr/t-launcher/releases/tag/" + tag)};
        }
    }
    return best;
}
inline void checkUpdates(QWidget *context, std::function<void(Release, bool)> result) {
    auto manager = new QNetworkAccessManager(context);
    QNetworkRequest request(QUrl("https://api.github.com/repos/sseekkiirr/t-launcher/releases"));
    request.setRawHeader("User-Agent", "t-launcher-qt");
    request.setTransferTimeout(15000);
    auto reply = manager->get(request);
    QObject::connect(reply, &QNetworkReply::finished, context, [=] {
        auto data = QJsonDocument::fromJson(reply->readAll());
        manager->deleteLater();
        result(nativeRelease(data.array()),
               reply->error() == QNetworkReply::NoError && data.isArray());
    });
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
    body->addWidget(label("Сборка " + QString::fromUtf8(TL_VERSION) + " · Qt " +
                              QString(qVersion()) + " · " + QSysInfo::prettyProductName() + " · " +
                              QSysInfo::currentCpuArchitecture(),
                          "muted"));
    auto info =
        label("Менеджер команд, терминал и проводник SFTP. Экспериментальная версия на C++.");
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
    controls->addWidget(update);
    controls->addStretch();
    auto link = new QPushButton("Открыть релиз");
    link->hide();
    controls->addWidget(link);
    controls->addWidget(button("", "Закрыть", [&] { dialog.accept(); }, "Закрыть"));
    QObject::connect(link, &QPushButton::clicked, &dialog,
                     [=] { QDesktopServices::openUrl(link->property("release").toUrl()); });
    QObject::connect(update, &QPushButton::clicked, &dialog, [&] {
        update->setEnabled(false);
        link->hide();
        status->setText("Проверяем GitHub…");
        checkUpdates(&dialog, [=](Release r, bool ok) {
            update->setEnabled(true);
            link->setVisible(!r.url.isEmpty());
            link->setProperty("release", r.url);
            status->setText(!ok ? "Не удалось проверить обновления. Проверьте доступ к GitHub."
                            : r.url.isEmpty()
                                ? QString("Новых совместимых выпусков Qt нет.")
                                : "Доступна версия " + r.version + ". Установите её из релиза.");
        });
    });
    if (check)
        update->click();
    dialog.exec();
}
} // namespace ui
