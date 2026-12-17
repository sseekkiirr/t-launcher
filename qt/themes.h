#pragma once
#include <QtWidgets>
#include <cmath>
namespace ui {
inline QJsonArray palettes(QString key) {
    static const auto data = [] {
        QFile file(":/themes.json");
        file.open(QFile::ReadOnly);
        return QJsonDocument::fromJson(file.readAll()).object();
    }();
    return data[key].toArray();
}
inline QJsonObject theme(QString section, QString id) {
    auto entries = palettes(section);
    for (auto v : entries)
        if (v.toObject().value("id") == id)
            return v.toObject();
    return entries.first().toObject();
}
inline QString displayed(QString value) {
    QColor base(value);
    if (!base.isValid())
        return "#80c5ff";
    auto linear = [](int n) {
        return n <= 10 ? n / 3294.6 : std::pow((n / 255. + .055) / 1.055, 2.4);
    };
    for (int i = 0; i <= 100; ++i) {
        auto mix = [i](int n) { return n + qRound((255 - n) * i / 100.); };
        int r = mix(base.red()), g = mix(base.green()), b = mix(base.blue());
        if (.2126 * linear(r) + .7152 * linear(g) + .0722 * linear(b) >= .39)
            return QColor(r, g, b).name();
    }
    return "#ffffff";
}
inline QString accent = "#80c5ff";
inline QString syntax = "default";
inline QStringList colors(QString key, QString id, QString field) {
    auto list = theme(key, id)[field].toString().split(' ');
    for (auto &v : list)
        v.prepend('#');
    return list;
}
inline QStringList ink;
inline QComboBox *themeBox(QString section, QString selected) {
    auto box = new QComboBox;
    for (auto v : palettes(section)) {
        auto t = v.toObject();
        box->addItem(t["name"].toString(), t["id"].toString());
    }
    box->setCurrentIndex(qMax(0, box->findData(selected)));
    return box;
}
class ShellHighlight : public QSyntaxHighlighter {
    void highlightBlock(const QString &text) override {
        setFormat(0, text.size(), QColor(ink[1]));
        if (document()->characterCount() > 32769)
            return;
        static const QRegularExpression tokens(
            R"re((?<!\S)#[^\n]*|"(?:\\.|[^"\\])*"|'[^']*'|\$(?:\{[^}]*\}|[\w@#?*!$]+)|(?<!\S)--?[\w][\w.-]*|\b\d+(?:\.\d+)?\b|[|&;><()=]+|\b(?:cd|git|sudo|echo|export|source|ls|pwd|docker|ssh|npm|if|fi|then|else|elif|for|in|do|done|while|case|esac|return|function|local|true|false|printf|head|tail|cat|grep|find|mkdir|rm|mv|cp|chmod|curl|systemctl|env|sh|bash|set|unset|exit)\b|(?:^|(?<=[;&|]))\s*[\w./-]+)re");
        auto matches = tokens.globalMatch(text);
        while (matches.hasNext()) {
            auto m = matches.next();
            auto t = m.captured().trimmed();
            if (t.isEmpty())
                continue;
            auto c = t.front();
            int i = c == '#'                          ? 8
                    : c.isDigit()                     ? 7
                    : c == '$'                        ? 6
                    : QString("|&;><()=").contains(c) ? 5
                    : c == '"' || c == '\''           ? 4
                    : c == '-'                        ? 3
                                                      : 2;
            setFormat(m.capturedStart(), m.capturedLength(), QColor(ink[i]));
            if (c == '"') {
                static const QRegularExpression vars(R"(\$(?:\{[^}]*\}|\w+))");
                auto parts = vars.globalMatch(t);
                while (parts.hasNext()) {
                    auto part = parts.next();
                    setFormat(m.capturedStart() + part.capturedStart(), part.capturedLength(),
                              QColor(ink[6]));
                }
            }
        }
    }

  public:
    explicit ShellHighlight(QTextDocument *d) : QSyntaxHighlighter(d) { rehighlight(); }
};
inline QString sheet(QString base) {
    auto blend = [](QColor a, QColor b, int percent) {
        auto mix = [&](int x, int y) { return x + (y - x) * percent / 100; };
        return QColor(mix(a.red(), b.red()), mix(a.green(), b.green()), mix(a.blue(), b.blue()))
            .name();
    };
    auto soft = blend("#15191f", QColor(accent), 19);
    for (auto token : {"#263849", "#28394a", "#28435f", "#32475a"})
        base.replace(token, soft);
    for (auto token : {"#315678", "#375576"})
        base.replace(token, blend("#15191f", QColor(accent), 36));
    base.replace("#b4dcff", blend(QColor(accent), "#ffffff", 22));
    for (auto token : {"#97d1ff", "#91caff", "#88c7ff", "#9dd4ff"})
        base.replace(token, accent);
    return base + QString("\nQFrame#code,QPlainTextEdit#shell {background:%1;color:%2;}")
                      .arg(ink[0], ink[1]);
}
} // namespace ui
