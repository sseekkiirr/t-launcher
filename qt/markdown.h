#pragma once
#include <QtWidgets>

namespace ui {
class MarkdownView : public QTextEdit {
    // Descriptions can be imported. Never fetch embedded images from disk or the network.
    QVariant loadResource(int, const QUrl &) override { return {}; }
  public:
    MarkdownView() {
        setReadOnly(true);
        setObjectName("markdownView");
    }
    void renderText(const QString &source) {
        auto scroll = verticalScrollBar()->value();
        document()->setMarkdown(source, QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) |
                                        QTextDocument::MarkdownNoHTML);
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
    bar->addAction("─", editor, [editor] { editor->insertPlainText("\n\n---\n\n"); });
    bar->addAction("Таблица", editor, [editor] {
        editor->insertPlainText("\n\n| Столбец 1 | Столбец 2 |\n| --- | --- |\n|   |   |\n\n");
    });
    return bar;
}
}
