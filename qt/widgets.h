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

class CardText : public QWidget {
    QString value;
    bool compact;
    QTextDocument doc;
    void resizeEvent(QResizeEvent *) override {
        doc.setDefaultFont(font());
        doc.setTextWidth(qMax(1, width()));
        setFixedHeight(compact ? fontMetrics().height() : qCeil(doc.size().height()));
    }
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        if (!compact) {
            QAbstractTextDocumentLayout::PaintContext ctx;
            ctx.palette.setColor(QPalette::Text, palette().windowText().color());
            doc.documentLayout()->draw(&painter, ctx);
            return;
        }
        painter.setPen(QColor("#959eb0"));
        painter.drawText(rect(), Qt::AlignVCenter | Qt::TextSingleLine, value);
        if (fontMetrics().horizontalAdvance(value) > width()) {
            QLinearGradient fade(qMax(0, width()-46), 0, width(), 0);
            fade.setColorAt(0, QColor(36,39,47,0));
            fade.setColorAt(1, QColor("#24272f"));
            painter.fillRect(rect(), fade);
        }
    }
  public:
    CardText(QString text, bool title, bool clip) : value(text.simplified()), compact(clip) {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        auto f = font();
        f.setBold(title);
        f.setPixelSize(title ? 14 : 13);
        setFont(f);
        setAccessibleName(text);
        doc.setDocumentMargin(0);
        doc.setDefaultFont(f);
        doc.setPlainText(text);
        setFixedHeight(fontMetrics().height());
    }
};

// No child scroll area. The enclosing command grid owns all scrolling.
class Preview : public QWidget {
    QString source;
    bool expanded;
    QTextDocument doc;
    void layoutText() {
        if (expanded) doc.setTextWidth(qMax(width(), 1));
        setFixedHeight(expanded ? qCeil(doc.size().height()) : fontMetrics().lineSpacing() + 4);
    }
    void resizeEvent(QResizeEvent *) override { layoutText(); }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        if (expanded) {
            doc.drawContents(&p);
            return;
        }
        p.translate(0, (height() - doc.size().height()) / 2);
        doc.drawContents(&p);
        if (doc.idealWidth() > width()) {
            p.resetTransform();
            QLinearGradient fog(qMax(0,width()-46),0,width(),0);
            fog.setColorAt(0,QColor(23,26,32,0));
            fog.setColorAt(1,QColor("#171a20"));
            p.fillRect(rect(),fog);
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
        option.setWrapMode(expanded ? QTextOption::WrapAtWordBoundaryOrAnywhere : QTextOption::NoWrap);
        doc.setDefaultTextOption(option);
        doc.setHtml(html(expanded ? source : source.left(2048).simplified()));
        layoutText();
    }
};
} // namespace ui
