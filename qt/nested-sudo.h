#pragma once
#include <QLocalServer>
#include <QLocalSocket>
#include <sys/socket.h>

// Included after lookupSudo. No secrets are passed through the card environment,
// the terminal, the command line or the temporary PATH entry.
namespace ui {
inline qint64 sudoRequester(QLocalSocket *socket, const QString &helper, qint64 session) {
    ucred peer{};
    socklen_t len = sizeof(peer);
    if (session <= 1 || ::getsockopt(socket->socketDescriptor(), SOL_SOCKET, SO_PEERCRED, &peer, &len)
        || peer.uid != ::getuid() || peer.pid <= 1)
        return 0;
    const auto path = QString("/proc/%1/").arg(peer.pid);
    if (QFileInfo(path + "exe").canonicalFilePath() != helper)
        return 0;
    QFile child(path + "status");
    if (!child.open(QIODevice::ReadOnly))
        return 0;
    const auto parent = QRegularExpression("\\nPPid:\\s+(\\d+)").match(
        QString::fromLatin1(child.readAll())).captured(1).toInt();
    if (parent <= 1 || ::getsid(parent) != session)
        return 0;
    QFile status(QString("/proc/%1/status").arg(parent));
    if (!status.open(QIODevice::ReadOnly))
        return 0;
    const auto fields = QString::fromLatin1(status.readAll());
    if (!fields.contains(QRegularExpression("^Name:\\s+sudo(?:-rs|\\.ws)?\\n")) ||
        !fields.contains(QRegularExpression("\\nUid:\\s+\\d+\\s+0\\s")))
        return 0;
    return parent;
}

inline bool setupAskpass(QProcess *proc, const QString &token) {
    const auto helper = QFileInfo(QCoreApplication::applicationDirPath() +
                                  "/tl-sudo-askpass").canonicalFilePath();
    auto dir = std::make_shared<QTemporaryDir>();
    if (!dir->isValid() || !QFileInfo(helper).isExecutable())
        return false;
    QFile wrapper(dir->filePath("sudo"));
    QByteArray script = "#!/bin/sh\n"
        "for arg do\n"
        "  case \"$arg\" in\n"
        "    -S|--stdin|-A|--askpass|-n|--non-interactive|-h|--help|-V|--version) exec /usr/bin/sudo \"$@\" ;;\n"
        "    --|[!-]*) break ;;\n"
        "  esac\n"
        "done\n"
        "exec /usr/bin/sudo -A \"$@\"\n";
    if (!wrapper.open(QIODevice::WriteOnly | QIODevice::NewOnly) ||
        wrapper.write(script) != script.size() || !wrapper.flush() ||
        !wrapper.setPermissions(QFile::ReadOwner | QFile::ExeOwner))
        return false;
    wrapper.close();
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("PATH", dir->path() + ":" + env.value("PATH"));
    env.insert("SUDO_ASKPASS", helper);
    proc->setProcessEnvironment(env);
    auto server = new QLocalServer(proc);
    server->setSocketOptions(QLocalServer::AbstractNamespaceOption);
    QObject::connect(proc, &QProcess::started, server, [proc, server, dir] {
        if (!server->listen("tl-sudo-" + QString::number(proc->processId())))
            proc->kill();
    });
    QObject::connect(proc, &QProcess::finished, server, [server] { server->close(); });
    QObject::connect(server, &QLocalServer::newConnection, proc,
                     [proc, server, helper, token, used = QSet<qint64>{}]() mutable {
        while (auto socket = server->nextPendingConnection()) {
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            const auto requester = sudoRequester(socket, helper, proc->processId());
            if (!requester || used.contains(requester) || proc->state() != QProcess::Running) {
                socket->abort();
                continue;
            }
            used.insert(requester);
            lookupSudo(proc, token, [proc, helper, requester, client = QPointer<QLocalSocket>(socket)](QByteArray secret) {
                if (client && client->state() == QLocalSocket::ConnectedState) {
                    if (proc->state() == QProcess::Running && !proc->property("cancelled").toBool() &&
                        sudoRequester(client, helper, proc->processId()) == requester &&
                        !secret.isEmpty() && !secret.contains('\n') && !secret.contains('\r')) {
                        client->write(secret.constData(), secret.size());
                        client->write("\n");
                        proc->setProperty("askpassUsed", true);
                    }
                    client->disconnectFromServer();
                }
                secret.fill(0);
            });
        }
    });
    return true;
}
} // namespace ui
