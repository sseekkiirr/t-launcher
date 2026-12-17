#pragma once
#include <QSvgRenderer>
namespace ui {
using Obj = QJsonObject;
using Arr = QJsonArray;
inline QString id() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
inline QString str(const Obj &o, QString key) { return o.value(key).toString(); }
inline QString groupId(Obj obj) {
    if (str(obj, "group").isEmpty())
        return {};
    if (!str(obj, "groupId").isEmpty())
        return str(obj, "groupId");
    return QString::fromUtf8(
        QJsonDocument(Arr{str(obj, "pid"), str(obj, "group")}).toJson(QJsonDocument::Compact));
}
inline QByteArray resource(QString path) {
    QFile f(":/" + path);
    f.open(QFile::ReadOnly);
    return f.readAll();
}
inline QIcon icon(QString key, QString tint = "#b5bdcc") {
    static const auto icons = QJsonDocument::fromJson(resource("icons.json")).object();
    QPixmap pix(48, 48);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    QSvgRenderer svg(str(icons, key).replace("currentColor", tint).toUtf8());
    svg.render(&p);
    p.end();
    pix.setDevicePixelRatio(2);
    return QIcon(pix);
}
inline QLabel *label(QString text, QString style = {}) {
    auto l = new QLabel;
    l->setTextFormat(Qt::PlainText);
    l->setText(text);
    l->setObjectName(style);
    return l;
}
inline QPushButton *button(QString glyph, QString tip, std::function<void()> action,
                           QString text = {}) {
    auto b = new QPushButton(text);
    if (!glyph.isEmpty())
        b->setIcon(icon(glyph));
    b->setIconSize({17, 17});
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setFocusPolicy(Qt::NoFocus);
    QObject::connect(b, &QPushButton::clicked, b, action);
    return b;
}
inline QHBoxLayout *row(QBoxLayout *outer) {
    auto r = new QHBoxLayout;
    r->setSpacing(5);
    outer->addLayout(r);
    return r;
}
inline QString tint(Obj c, QString group) {
    for (auto s : {str(c, "color"), group, str(c, "groupColor"), QString("#88c7ff")})
        if (QColor::isValidColorName(s))
            return QColor(s).name();
    return "#88c7ff";
}
inline QString html(QString text) {
    static QRegularExpression re(
        R"REGEX(("[^"]*"|'[^']*'|#[^\n]*|\$[\w{}]+|\b(?:cd|git|sudo|echo|export|source|ls|pwd|docker|ssh|npm|if|fi|then|else)\b|&&|\|\|))REGEX");
    QString result;
    int pos = 0;
    auto matches = re.globalMatch(text);
    while (matches.hasNext()) {
        auto m = matches.next();
        auto token = m.captured();
        QString color = token.startsWith('#')                                  ? "#949eb3"
                        : token.startsWith('$')                                ? "#ffacbd"
                        : token.startsWith('"') || token.startsWith(QChar(39)) ? "#a5dc83"
                                                                               : "#8ecbff";
        result += text.mid(pos, m.capturedStart() - pos).toHtmlEscaped() +
                  "<span style='color:" + color + "'>" + token.toHtmlEscaped() + "</span>";
        pos = m.capturedEnd();
    }
    return "<span style='color:#d7dbeb;white-space:pre-wrap'>" + result +
           text.mid(pos).toHtmlEscaped() + "</span>";
}

// No child scroll area. The enclosing command grid owns all scrolling.
class Preview : public QWidget {
    QString source;
    bool expanded;
    QTextDocument doc;
    void layoutText() {
        doc.setTextWidth(qMax(width(), 1));
        setFixedHeight(expanded
                           ? qCeil(doc.size().height())
                           : fontMetrics().lineSpacing() * qMin(3, int(source.count('\n') + 1)) + 4);
    }
    void resizeEvent(QResizeEvent *) override { layoutText(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        if (expanded) {
            doc.drawContents(&p);
            return;
        }
        auto lines = source.split('\n');
        for (int i = 0; i < qMin(3, int(lines.size())); ++i) {
            auto line = lines[i];
            if (i == 2 && lines.size() > 3)
                line += "…";
            QTextDocument part;
            part.setDocumentMargin(0);
            part.setDefaultFont(font());
            part.setHtml(html(fontMetrics().elidedText(line, Qt::ElideRight, width() - 3)));
            part.drawContents(&p);
            p.translate(0, fontMetrics().lineSpacing());
        }
    }

  public:
    Preview(QString code, bool full) : source(code.replace("\t", "    ")), expanded(full) {
        auto fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        fixed.setStyleHint(QFont::Monospace);
        fixed.setPixelSize(13);
        setFont(fixed);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        doc.setDocumentMargin(0);
        doc.setDefaultFont(font());
        QTextOption option;
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        doc.setDefaultTextOption(option);
        if (expanded)
            doc.setHtml(html(source));
        layoutText();
    }
};
} // namespace ui
