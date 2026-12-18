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
    for (int scenario : {0, 1, 2, 3, 4, 5}) {
        const bool wrong = scenario == 0;
        const bool nested = scenario >= 2;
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
        term.message("\033[2J\033[H");
        runSudo(&term, &term, project,
                scenario == 4 ? "test \"$(id -un)\" = tltest && sudo -k /usr/bin/id -un" :
                scenario == 5 ? "printf '[sudo] password: ' >&2; "
                                "test -z \"$(\"$SUDO_ASKPASS\")\" && sudo -k /usr/bin/id -un" :
                scenario == 3 ? "/usr/bin/sudo -k -p TTY-RETRY /usr/bin/id -un" :
                nested ? "test \"$(id -un)\" = tltest && /usr/bin/sudo -n /usr/bin/id -un"
                       : "sudo /usr/bin/id -un", nested);
        auto proc = term.sudoProcess;
        if (!proc)
            return 5;
        bool answered = false, automatic = false;
        int status = -1;
        QObject::connect(proc, &QProcess::finished, &term, [&](int code) {
            automatic = proc->property("askpassUsed").toBool();
            answered = proc->property("answered").toBool();
            status = code;
        });
        QElapsedTimer elapsed;
        elapsed.start();
        bool retried = false;
        while (term.sudoProcess && elapsed.elapsed() < 30000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 30);
            QThread::msleep(10);
            if (scenario == 3 && !retried && term.text().contains("TTY-RETRY")) {
                retried = true;
                term.pasteCommand(QString::fromUtf8(password), false);
                QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                QApplication::sendEvent(&term, &enter);
            }
        }
        if (scenario == 3 && !retried)
            return 8;
        if (automatic != (scenario >= 4) || term.sudoProcess || !answered || term.text().contains(QString::fromUtf8(password)) ||
            term.text().contains("root") == wrong || (!wrong && status != 0)) {
            qWarning() << "scenario" << scenario << "automatic" << automatic << "nested" << nested << "wrong case" << wrong << "answered" << answered << "exit" << status;
            return 6;
        }
    }
    if (!credential(key, "delete", password) || credential(key, "get", password))
        return 7;
    return 0;
}
