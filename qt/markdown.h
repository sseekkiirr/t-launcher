#pragma once
#include <QtWidgets>
#include "themes.h"

namespace ui {
class MarkdownView : public QTextBrowser {
    QList<ExtraSelection> links;

    void highlightLinks(const QUrl &hovered = {}) {
        for (auto &link : links) {
            link.format.setForeground(QColor(accent));
            link.format.setFontUnderline(!hovered.isEmpty() && QUrl(link.format.anchorHref()) == hovered);
        }
        setExtraSelections(links);
    }

    void changeEvent(QEvent *event) override {
        QTextBrowser::changeEvent(event);
        if (event->type() == QEvent::StyleChange)
            highlightLinks();
    }

    // Descriptions can be imported. Never fetch embedded images from disk or the network.
    QVariant loadResource(int, const QUrl &) override { return {}; }
    // Qt collapses soft breaks and empty paragraphs. Prepare only the display copy.
    static QString displaySource(const QString &source) {
        static const QRegularExpression fence(R"(^ {0,3}(`{3,}|~{3,})(.*)$)");
        auto lines = source.split('\n');
        QString marker;
        for (int i = 0; i < lines.size(); ++i) {
            auto &line = lines[i];
            auto match = fence.match(line);
            if (!marker.isEmpty()) {
                if (match.captured(1).startsWith(marker) && match.captured(2).trimmed().isEmpty())
                    marker.clear();
                continue;
            }
            if (match.hasMatch()) {
                marker = match.captured(1);
                continue;
            }
            if (line.trimmed().isEmpty()) {
                line = "\n\u200b\n";
            } else if (i + 1 < lines.size() && !line.startsWith("    ") && !line.startsWith('\t')
                       && !line.endsWith('\\') && !line.endsWith("  ")) {
                line += "  ";
            }
        }
        return lines.join('\n');
    }

  public:
    static bool webLink(const QUrl &url) {
        return url.isValid() && !url.host().isEmpty() &&
               (url.scheme() == "https" || url.scheme() == "http");
    }

    MarkdownView() {
        setOpenLinks(false);
        connect(this, &QTextBrowser::anchorClicked, this, [](const QUrl &url) {
            if (webLink(url))
                QDesktopServices::openUrl(url);
        });
        connect(this, &QTextBrowser::highlighted, this, [this](const QUrl &url) {
            highlightLinks(url);
            viewport()->setToolTip(webLink(url) ? url.toDisplayString().toHtmlEscaped() : QString());
        });
        setObjectName("markdownView");
    }
    void renderText(const QString &source) {
        auto scroll = verticalScrollBar()->value();
        auto doc = document();
        viewport()->setToolTip({});
        links.clear();
        setExtraSelections({});
        doc->setLayoutEnabled(false);
        auto features = QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub);
        doc->setMarkdown(displaySource(source), features | QTextDocument::MarkdownNoHTML);
        for (auto block = doc->begin(); block.isValid(); block = block.next()) {
            QTextCursor cursor(block);
            auto format = block.blockFormat();
            const bool code = format.hasProperty(QTextFormat::BlockCodeFence);
            const bool blank = !code && block.text() == QString(QChar(0x200b));
            format.setLineHeight(code ? 130 : 150, QTextBlockFormat::ProportionalHeight);
            if (blank) {
                cursor.deleteChar();
                format.setTopMargin(0);
                format.setBottomMargin(0);
                format.setLineHeight(100, QTextBlockFormat::ProportionalHeight);
            } else if (int level = format.headingLevel()) {
                format.setLineHeight(120, QTextBlockFormat::ProportionalHeight);
                format.setTopMargin(block.previous().text().isEmpty() ? 0 : 12);
                format.setBottomMargin(8);
                QTextCharFormat heading;
                heading.setProperty(QTextFormat::FontPixelSize, level == 1 ? 26 : level == 2 ? 22 : 19);
                cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                cursor.mergeCharFormat(heading);
            } else if (block.textList()) {
                format.setTopMargin(3);
                format.setBottomMargin(3);
            } else if (!code && !block.text().isEmpty()) {
                format.setTopMargin(2);
                format.setBottomMargin(2);
            }
            cursor.setBlockFormat(format);
            for (auto it = block.begin(); !it.atEnd(); ++it) {
                auto fragment = it.fragment();
                auto href = fragment.charFormat().anchorHref();
                if (href.isEmpty() || !webLink(QUrl(href)))
                    continue;
                ExtraSelection link;
                link.cursor = QTextCursor(doc);
                link.cursor.setPosition(fragment.position());
                link.cursor.setPosition(fragment.position() + fragment.length(), QTextCursor::KeepAnchor);
                link.format.setAnchorHref(href);
                links.append(link);
            }
        }
        highlightLinks();
        doc->setLayoutEnabled(true);
        verticalScrollBar()->setValue(scroll);
    }
};

inline QToolBar *markdownTools(QPlainTextEdit *editor) {
    auto bar = new QToolBar;
    bar->setObjectName("markdownTools");
    auto add = [=](QString title, QString tip, QString left, QString right = {},
                   QString shortcut = {}) {
        auto action = bar->addAction(title);
        if (!shortcut.isEmpty()) {
            action->setShortcut(QKeySequence(shortcut));
            action->setShortcutContext(Qt::WidgetShortcut);
            editor->addAction(action);
            tip += " (" + action->shortcut().toString(QKeySequence::NativeText) + ")";
        }
        action->setToolTip(tip);
        QObject::connect(action, &QAction::triggered, editor, [=] {
            auto cursor = editor->textCursor();
            cursor.beginEditBlock();
            if (right.isEmpty()) {
                auto first = editor->document()->findBlock(cursor.selectionStart());
                int end = qMax(cursor.selectionStart(), cursor.selectionEnd() - 1);
                int count = editor->document()->findBlock(end).blockNumber() - first.blockNumber() + 1;
                for (int i = 0; i < count; ++i, first = first.next()) {
                    cursor.setPosition(first.position());
                    cursor.insertText(left == "1. " ? QString::number(i + 1) + ". " : left);
                }
            } else {
                auto value = cursor.selectedText();
                int start = cursor.selectionStart();
                cursor.insertText(left + value + right);
                cursor.setPosition(start + left.size());
                cursor.setPosition(start + left.size() + value.size(), QTextCursor::KeepAnchor);
            }
            cursor.endEditBlock();
            editor->setTextCursor(cursor);
            editor->setFocus();
        });
        return action;
    };
    QFont font;
    font.setBold(true);
    add("B", "Жирный", "**", "**", "Ctrl+B")->setFont(font);
    font.setBold(false);
    font.setItalic(true);
    add("I", "Курсив", "*", "*", "Ctrl+I")->setFont(font);
    font.setItalic(false);
    font.setStrikeOut(true);
    add("S", "Зачёркнутый", "~~", "~~", "Ctrl+Shift+S")->setFont(font);
    bar->addSeparator();
    for (int i = 1; i <= 3; ++i)
        add("H" + QString::number(i), "Заголовок " + QString::number(i), QString(i, '#') + " ");
    bar->addSeparator();
    add("• ≡", "Маркированный список", "- ");
    add("1.", "Нумерованный список", "1. ");
    add("☑", "Чек-лист", "- [ ] ");
    add("❝", "Цитата", "> ");
    add("Ссылка", "Ссылка", "[", "](https://)", "Ctrl+K");
    add("</>", "Код", "`", "`");
    add("{ }", "Блок кода", "\n```\n", "\n```\n");
    auto rule = bar->addAction("─", editor, [editor] {
        auto cursor = editor->textCursor();
        cursor.beginEditBlock();
        cursor.removeSelectedText();
        // Unlike ---, *** cannot turn the preceding line into a Setext heading.
        QString divider = "***";
        if (!cursor.atBlockStart())
            divider.prepend('\n');
        if (!cursor.atBlockEnd())
            divider.append('\n');
        cursor.insertText(divider);
        cursor.endEditBlock();
        editor->setTextCursor(cursor);
        editor->setFocus();
    });
    rule->setObjectName("insertDivider");
    rule->setToolTip("Горизонтальный разделитель");
    bar->addAction("Таблица", editor, [editor] {
        editor->insertPlainText("\n\n| Столбец 1 | Столбец 2 |\n| --- | --- |\n|   |   |\n\n");
    });
    return bar;
}
}
