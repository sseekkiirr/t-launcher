#pragma once
// Inside an isolated Ubuntu container, use the same keyring and PTY input as the key button.
inline int checkSudo() {
    using namespace ui;
    QFile input;
    if (!input.open(stdin, QIODevice::ReadOnly))
        return 1;
    auto password = input.readLine().trimmed();
    QString token;
    if (password.size() < 16 || !savePassword(token, false, QString::fromUtf8(password)))
        return 2;
    Terminal term({"/usr/bin/sudo", "-k", "-p", "TEST-PROMPT", "/usr/bin/id", "-un"});
    auto wait = [&](QString text) {
        QElapsedTimer elapsed;
        elapsed.start();
        while (elapsed.elapsed() < 15000 && !term.text().contains(text)) {
            QCoreApplication::processEvents();
            QThread::msleep(10);
        }
        return term.text().contains(text);
    };
    if (!wait("TEST-PROMPT"))
        return 3;
    bool inserted = false;
    lookupSudo(&term, token, [&](QByteArray bytes) {
        inserted = bytes == password && term.insertSecret(bytes);
        bytes.fill(0);
        if (inserted)
            term.send("\r");
    });
    if (!wait("root") || !inserted || term.text().contains(QString::fromUtf8(password)))
        return 4;
    auto old = token;
    if (!savePassword(token, true, {}) || !token.isEmpty() || credential(old, "get", password))
        return 5;
    return 0;
}
