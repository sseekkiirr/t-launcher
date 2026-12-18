#pragma once
namespace ui {
bool credential(QString, QString, QByteArray &);
inline bool savePassword(QString &token, bool clear, const QString &value) {
    QByteArray bytes;
    if (clear && !token.isEmpty() && value.isEmpty()) {
        if (!credential(token, "delete", bytes))
            return false;
        token.clear();
    }
    if (value.isEmpty())
        return true;
    bytes = value.toUtf8();
    const auto key = token.isEmpty() ? id() : token;
    bool ok = credential(key, "set", bytes);
    bytes.fill(0);
    if (ok)
        token = key;
    return ok;
}
using PasswordReady = std::function<void(QByteArray)>;
inline void lookupSudo(QObject *proc, QString token, PasswordReady deliver) {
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
        if (e == QProcess::FailedToStart) {
            lookup->deleteLater();
            deliver({});
        }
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
