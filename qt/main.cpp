#include <QtWidgets>

class Terminal : public QPlainTextEdit {
    QProcess ssh;
    QStringDecoder decode{QStringDecoder::Utf8};
    QString escape;
    bool carriage = false;
    QTextCharFormat format;

    void display(const QByteArray &bytes) {
        QTextCursor cursor(document());
        cursor.movePosition(QTextCursor::End);
        const QString text = decode(bytes);
        for (QChar ch : text) {
            if (!escape.isEmpty()) {
                escape += ch;
                if (escape.size() == 2 && ch == '[') continue;
                if (escape.size() < 64 && ch.unicode() < 64) continue;
                if (ch == 'm') {
                    static const char *colors[] = {"#657180","#ff7979","#69da99","#f4ce70",
                        "#77acff","#d0a2ff","#61dfea","#f4f6ff"};
                    for (auto s : escape.mid(2, escape.size()-3).split(';')) {
                        int n = s.toInt();
                        if (!n || n == 39) format.clearForeground();
                        if (n >= 30 && n <= 37) format.setForeground(QColor(colors[n-30]));
                    }
                } else if (escape == "\033[2J") {
                    clear();
                    cursor = QTextCursor(document());
                }
                escape.clear();
            } else if (ch == '\033') escape = ch;
            else if (ch == '\r') carriage = true;
            else {
                if (carriage && ch != '\n') {
                    cursor.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
                    cursor.removeSelectedText();
                }
                carriage = false;
                if (ch == '\b') cursor.deletePreviousChar();
                else if (ch == '\n' || ch == '\t' || ch.unicode() >= 32)
                    cursor.insertText(QString(ch), format);
            }
        }
        verticalScrollBar()->setValue(verticalScrollBar()->maximum());
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->matches(QKeySequence::Copy) && textCursor().hasSelection()) return copy();
        if (e->matches(QKeySequence::Paste)) {
            ssh.write(QApplication::clipboard()->text().toUtf8());
            return;
        }
        static const QMap<int,QByteArray> keys = {
            {Qt::Key_Up,"\033[A"}, {Qt::Key_Down,"\033[B"}, {Qt::Key_Right,"\033[C"},
            {Qt::Key_Left,"\033[D"}, {Qt::Key_Backspace,"\177"}, {Qt::Key_Tab,"\t"},
            {Qt::Key_Return,"\r"}, {Qt::Key_Enter,"\r"}, {Qt::Key_Escape,"\033"}};
        ssh.write(keys.value(e->key(), e->text().toUtf8()));
    }
public:
    Terminal(QStringList args) {
        setWindowTitle("t-launcher  /  SSH  ·  " + args.last());
        setReadOnly(true);
        setMaximumBlockCount(5000);
        setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        setStyleSheet("background:#10151d;color:#dee8f5;padding:12px;border:none");
        resize(960,600);
        ssh.setProcessChannelMode(QProcess::MergedChannels);
        connect(&ssh, &QProcess::readyReadStandardOutput, this, [this] {
            auto data = ssh.readAllStandardOutput();
            if (qEnvironmentVariableIsSet("TL_PROBE")) qInfo() << data.left(120);
            display(data);
        });
        connect(&ssh, &QProcess::errorOccurred, this, [this] {
            display(ssh.errorString().toUtf8());
        });
        connect(&ssh, &QProcess::finished, this, [this](int code) {
            display("\n[SSH exit " + QByteArray::number(code) + "]");
        });
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("TERM", "xterm");
        ssh.setProcessEnvironment(env);
        ssh.start("ssh", QStringList{"-tt","-o","BatchMode=yes"} + args);
    }
    ~Terminal() override {
        ssh.kill();
        ssh.waitForFinished(2000);
    }
    void probe() {
        auto timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, [this,timer] {
            if (toPlainText().contains("READY-SSH")) {
                timer->stop();
                ssh.write("pwd\n");
            }
        });
        timer->start(25);
    }
};
int main(int argc, char **argv) {
    QApplication app(argc,argv);
    auto args = app.arguments().mid(1);
    if (args.isEmpty()) return 2;
    Terminal terminal(args);
    terminal.show();
    if (qEnvironmentVariableIsSet("TL_PROBE")) terminal.probe();
    return app.exec();
}
