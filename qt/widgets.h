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
    for (auto s : {str(c, "color"), group, str(c, "groupColor"), accent})
        if (QColor::isValidColorName(s))
            return QColor(s).name();
    return accent;
}
inline QWidget *colorPicker(QString &choice) {
    auto field = new QWidget;
    auto layout = new QHBoxLayout(field);
    layout->setContentsMargins(0, 3, 0, 3);
    layout->setSpacing(8);
    auto presets = new QButtonGroup(field);
    auto custom = button("", "Выбрать свой цвет", [] {}, "Свой…");
    auto automatic = button("", "Использовать цвет по умолчанию", [&choice] { choice.clear(); }, "Авто");
    automatic->setObjectName("autoColor");
    custom->setObjectName("customColor");
    automatic->setFixedSize(54, 30);
    custom->setFixedSize(76, 30);
    for (QString value : {"#bda6ff", "#88c7ff", "#62dbc8", "#a5dc83", "#f5cf76", "#ffab77",
                          "#ff99bd", "#ef4444", "#b5bdcc"}) {
        auto b = button("", value, [value, &choice] { choice = value; });
        b->setObjectName("colorPreset");
        b->setFixedSize(20, 20);
        b->setCheckable(true);
        presets->addButton(b);
        b->setStyleSheet("QPushButton{padding:0;background:" + value +
                         ";border-radius:10px} QPushButton:hover{border:1px solid white}"
                         "QPushButton:checked{border:3px solid white}");
        b->setChecked(value == choice);
        layout->addWidget(b);
    }
    for (auto b : {custom, automatic}) {
        b->setCheckable(true);
        presets->addButton(b);
        layout->addWidget(b);
    }
    layout->addStretch();
    automatic->setChecked(choice.isEmpty());
    auto preview = [custom](QColor color) {
        QPixmap dot(32, 32);
        dot.fill(Qt::transparent);
        QPainter painter(&dot);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setBrush(color);
        painter.setPen(QPen(QColor("#b8bed0"), 2));
        painter.drawEllipse(2, 2, 28, 28);
        painter.end();
        dot.setDevicePixelRatio(2);
        custom->setIcon(QIcon(dot));
        custom->setToolTip("Свой цвет · " + color.name());
    };
    if (!presets->checkedButton() && QColor::isValidColorName(choice)) {
        preview(QColor(choice));
        custom->setChecked(true);
    }
    QObject::connect(custom, &QPushButton::pressed, field, [=] {
        custom->setProperty("previousColor", presets->checkedId());
    });
    QObject::connect(custom, &QPushButton::clicked, field, [=, &choice] {
        auto color = QColorDialog::getColor(QColor(choice.isEmpty() ? accent : choice), field,
                                             "Свой цвет", QColorDialog::DontUseNativeDialog);
        if (color.isValid()) {
            choice = color.name();
            preview(color);
        } else if (auto previous = presets->button(custom->property("previousColor").toInt()))
            previous->setChecked(true);
    });
    return field;
}

class ConnectionButton : public QPushButton {
    QTimer spinner;
    int angle = 0;
    void paintEvent(QPaintEvent *event) override {
        QPushButton::paintEvent(event);
        if (!spinner.isActive())
            return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor(accent), 2, Qt::SolidLine, Qt::RoundCap));
        painter.translate(rect().center());
        painter.drawArc(QRectF(-6, -6, 12, 12), angle * 16, 260 * 16);
    }
  public:
    ConnectionButton() {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setIconSize({17, 17});
        setStyleSheet("QPushButton {padding:0; margin:0 2px;} QPushButton:hover {background:rgba(181,189,204,45)}");
        connect(&spinner, &QTimer::timeout, this, [this] {
            angle = (angle + 342) % 360;
            update();
        });
    }
    void status(bool online, bool connecting) {
        if (connecting)
            spinner.start(50);
        else
            spinner.stop();
        setIcon(connecting ? QIcon() : ui::icon("Plug", online ? "#36bc85" : "#555b68"));
        setToolTip(connecting ? "Подключение… Нажмите для отмены" :
                   online ? "Отключить SSH-сеанс" : "Подключиться по SSH");
        setAccessibleName(toolTip());
        update();
    }
};
class NavigationDelegate : public QStyledItemDelegate {
  public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                              const QModelIndex &index) const override {
        QStyledItemDelegate::updateEditorGeometry(editor, option, index);
        if (dynamic_cast<ConnectionButton *>(editor))
            editor->setGeometry(editor->geometry().adjusted(0, -3, 0, 3).intersected(option.rect));
    }
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        auto style = option;
        // NavigationTree paints selection itself. Keep the group's foreground color.
        if (index.data(Qt::UserRole + 3).isValid())
            style.state &= ~QStyle::State_Selected;
        QStyledItemDelegate::paint(p, style, index);
    }
};
class NavigationTree : public QTreeWidget {
    QPersistentModelIndex hovered;
    void paintStrip(QPainter *p, QRect rect, const QModelIndex &index) const {
        if (selectionModel()->isSelected(index)) {
            auto fill = index.data(Qt::UserRole + 3).value<QColor>();
            if (!fill.isValid())
                fill = QColor(accent);
            fill.setAlpha(48);
            p->fillRect(rect, QColor("#12141a"));
            p->fillRect(rect, fill);
        } else if (hovered == index)
            p->fillRect(rect, QColor("#2b303b"));
    }
    void drawBranches(QPainter *p, const QRect &rect, const QModelIndex &index) const override {
        paintStrip(p, rect, index);
        if (!model()->hasChildren(index))
            return;
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->translate(rect.right() - indentation() / 2 + 1, rect.center().y());
        if (isExpanded(index))
            p->rotate(90);
        p->setPen(QPen(QColor("#b5bdcc"), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPolyline(QPolygonF{{-2, -4}, {2, 0}, {-2, 4}});
        p->restore();
    }
    bool viewportEvent(QEvent *event) override {
        if (event->type() == QEvent::MouseMove || event->type() == QEvent::Leave) {
            QModelIndex next;
            if (event->type() == QEvent::MouseMove)
                next = indexAt(static_cast<QMouseEvent *>(event)->pos()).siblingAtColumn(0);
            if (hovered != next) {
                hovered = next;
                viewport()->update();
            }
        }
        return QTreeWidget::viewportEvent(event);
    }
    void drawRow(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        // Paint one continuous strip across indentation, label and count.
        paintStrip(p, QRect(0, option.rect.y(), viewport()->width(), option.rect.height()), index);
        QTreeWidget::drawRow(p, option, index);
    }
  public:
    NavigationTree() {
        setObjectName("navigation");
        setItemDelegate(new NavigationDelegate(this));
        setMouseTracking(true);
        setSelectionBehavior(QAbstractItemView::SelectRows);
    }
};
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
            fog.setColorAt(0,Qt::transparent);
            fog.setColorAt(1,QColor(ink[0]));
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
        // Flatten line breaks only for display. Keep offsets for per-line highlighting.
        auto compact = expanded ? QString() : source.left(2048).trimmed();
        compact.replace("\r\n", "\n").replace('\r', '\n');
        doc.setPlainText(expanded ? source : QString(compact).replace('\n', ' '));
        if (expanded || source.size() <= 32768)
            new ShellHighlight(&doc, compact);
        else {
            QTextCursor cursor(&doc);
            cursor.select(QTextCursor::Document);
            QTextCharFormat plain;
            plain.setForeground(QColor(ink[1]));
            cursor.setCharFormat(plain);
        }
        layoutText();
    }
};
} // namespace ui
