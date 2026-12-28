#pragma once
#include <QByteArray>
#include <QUrl>

class Osc7Directory {
    QByteArray buffer;

public:
    QString path;

    void feed(const QByteArray &data) {
        static const QByteArray prefix = "\033]7;file://";
        constexpr int limit = 16384;
        buffer += data;
        while (true) {
            const auto start = buffer.indexOf(prefix);
            if (start < 0) {
                buffer = buffer.right(prefix.size() - 1);
                return;
            }
            buffer.remove(0, start);
            const auto bell = buffer.indexOf('\a');
            const auto st = buffer.indexOf("\033\\");
            const auto end = bell < 0 || (st >= 0 && st < bell) ? st : bell;
            // A split ST may leave its ESC byte just beyond the message limit.
            if (end < 0 && buffer.size() <= limit + int(buffer.endsWith('\033')))
                return;
            if (end < 0 || end > limit) {
                buffer.remove(0, prefix.size());
                continue;
            }
            const auto url = buffer.mid(4, end - 4);
            // The built-in Bash hook emits raw PWD. Other OSC 7 senders use file URLs.
            const auto directory = url.startsWith("file://t-launcher/")
                ? QString::fromUtf8(url.mid(17)) : QUrl::fromEncoded(url).path();
            if (directory.startsWith('/') && !directory.contains(QChar::Null))
                path = directory;
            buffer.remove(0, end + (end == st ? 2 : 1));
        }
    }
};
