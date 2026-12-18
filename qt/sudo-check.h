#pragma once
// Only compiled for Linux CI. The container supplies a throwaway password via stdin.
inline int checkSudo() {
    using namespace ui;
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly))
        return 1;
    auto password = input.readLine().trimmed();
    if (password.size() < 16)
        return 2;
    const auto key = id();
    Obj project{{"credentialId", key}, {"folder", "~"}};
    Terminal term({"/bin/cat"});
    term.resize(900, 500);
    term.show();
    for (bool wrong : {true, false}) {
        QByteArray value = wrong ? password + "-wrong" : password;
        if (!credential(key, "set", value))
            return 3;
        QByteArray saved;
        if (!credential(key, "get", saved) || saved != value)
            return 4;
        QTimer::singleShot(0, [] {
            if (auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                for (auto b : box->buttons())
                    if (box->buttonRole(b) == QMessageBox::AcceptRole) {
                        b->click();
                        return;
                    }
        });
        runSudo(&term, &term, project, "sudo /usr/bin/id -un");
        auto proc = term.sudoProcess;
        if (!proc)
            return 5;
        bool answered = false;
        int status = -1;
        QObject::connect(proc, &QProcess::finished, &term, [&](int code) {
            answered = proc->property("answered").toBool();
            status = code;
        });
        QElapsedTimer elapsed;
        elapsed.start();
        while (term.sudoProcess && elapsed.elapsed() < 30000)
            QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
        if (term.sudoProcess || !answered || term.text().contains(QString::fromUtf8(password)) ||
            term.text().contains("root") == wrong || (!wrong && status != 0)) {
            qWarning() << "wrong case" << wrong << "answered" << answered << "exit" << status;
            return 6;
        }
    }
    if (!credential(key, "delete", password) || credential(key, "get", password))
        return 7;
    return 0;
}
