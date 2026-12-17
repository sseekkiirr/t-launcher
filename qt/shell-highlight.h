#pragma once
#include <QtWidgets>

namespace ui {
inline QStringList ink;
// Each line inherits its lexical context from the preceding QTextBlock. The
// stack stores closing delimiters, so nested substitutions never recurse.
class ShellHighlight : public QSyntaxHighlighter {
    enum Role { Plain = 1, Command, Option, String, Operator, Variable, Number, Comment };
    struct State : QTextBlockUserData {
        QString stack, delimiter;
        bool literal = false, stripTabs = false, continued = false, expectCommand = true;
        bool operator==(const State &o) const {
            return stack == o.stack && delimiter == o.delimiter && literal == o.literal &&
                   stripTabs == o.stripTabs && continued == o.continued &&
                   expectCommand == o.expectCommand;
        }
    };
    QString compactSource;
    bool oversized = false;
    static bool identifier(QChar ch) { return ch.isLetterOrNumber() || ch == '_'; }
    void line(QStringView s, State &state, int offset) {
        const int n = s.size();
        auto at = [&](int i) { return i >= 0 && i < n ? s[i] : QChar(); };
        auto paint = [&](int i, int end, Role role) {
            setFormat(offset + i, end - i, QColor(ink[role]));
        };
        bool body = !state.delimiter.isEmpty();
        if (body) {
            auto test = s;
            if (state.stripTabs)
                while (test.startsWith('\t'))
                    test = test.mid(1);
            paint(0, n, String);
            if (test == state.delimiter) {
                state.delimiter.clear();
                state.stripTabs = state.literal = false;
                return;
            }
            if (state.literal)
                return;
        }
        static const QSet<QString> keywords = {
            "if", "then", "elif", "else", "fi", "while", "until", "do", "done", "for",
            "in", "select", "case", "esac", "function", "time", "true", "false"};
        static const QSet<QString> prefixes = {
            "sudo", "env", "command", "exec", "nohup", "builtin"};
        static const QRegularExpression number(R"(^[0-9]+(?:\.[0-9]+)?$)");
        static const QString operators = "|&;><()=";
        static const QString special = "@*#?$!-";
        bool command = !state.continued || state.expectCommand;
        bool loopName = false, assignment = false;
        state.continued = false;
        auto &stack = state.stack;
        auto push = [&](QChar end) {
            if (stack.size() < 64)
                stack.append(end);
        };
        for (int i = 0; i < n;) {
            int start = i;
            QChar c = s[i++], next = at(i);
            QChar end = stack.isEmpty() ? QChar() : stack.back();
            if (!body && !stack.isEmpty() && c == end) {
                stack.chop(1);
                paint(start, i, c == ')' ? Operator : c == '}' ? Variable : String);
                command = false;
                continue;
            }
            if (end == '\'') {
                while (i < n && at(i) != end)
                    ++i;
                paint(start, i, String);
                continue;
            }
            if (c == '\\') {
                if (i < n)
                    ++i;
                else
                    state.continued = true;
                paint(start, i, String);
                continue;
            }
            if (c == '$' && next == '(' && !body) {
                push(')');
                paint(start, ++i, Operator);
                command = true;
                continue;
            }
            if (c == '$' && next == '{' && !body) {
                push('}');
                paint(start, ++i, Variable);
                continue;
            }
            if (c == '$' && (identifier(next) || special.contains(next))) {
                if (special.contains(next))
                    ++i;
                else
                    while (identifier(at(i)))
                        ++i;
                paint(start, i, Variable);
                command = false;
                continue;
            }
            if (body)
                continue;
            if (c == '`') {
                push(c);
                paint(start, i, String);
                command = true;
                continue;
            }
            if (end == '"') {
                while (i < n && at(i) != end && at(i) != '$' && at(i) != '\\' && at(i) != '`')
                    ++i;
                paint(start, i, String);
                continue;
            }
            if (c == '"' || c == '\'') {
                push(c);
                paint(start, i, String);
                continue;
            }
            if (end == '}') {
                while (i < n && identifier(at(i)))
                    ++i;
                paint(start, i, Variable);
                continue;
            }
            if (c.isSpace()) {
                if (assignment)
                    command = true;
                assignment = false;
                continue;
            }
            bool boundary = !start || at(start - 1).isSpace() ||
                            QString(";&|(").contains(at(start - 1));
            if (c == '#' && boundary) {
                paint(start, n, Comment);
                break;
            }
            if (c == '<' && next == '<' && at(i + 1) != '<' && at(start - 1) != '<') {
                static const QRegularExpression heredoc(
                    R"re(<<(-?)[ \t]*(['"]?)([a-zA-Z_][a-zA-Z_0-9]*)\2)re");
                auto m = heredoc.matchView(s, start, QRegularExpression::NormalMatch,
                                           QRegularExpression::AnchorAtOffsetMatchOption);
                if (m.hasMatch()) {
                    state.stripTabs = m.capturedLength(1) != 0;
                    state.literal = m.capturedLength(2) != 0;
                    state.delimiter = m.captured(3);
                    i = m.capturedEnd();
                    paint(start, start + 2, Operator);
                    paint(start + 2, i, String);
                    continue;
                }
            }
            if (operators.contains(c)) {
                if (c == '(')
                    push(')');
                if (QString("|&;(").contains(c)) {
                    command = true;
                    assignment = false;
                }
                paint(start, i, Operator);
                continue;
            }
            if (c == '-' && boundary && (identifier(next) || next == '-')) {
                while (identifier(at(i)) || at(i) == '-' || at(i) == '.')
                    ++i;
                paint(start, i, Option);
                continue;
            }
            if (identifier(c) || c == '/' || c == '.') {
                while (identifier(at(i)) || at(i) == '/' || at(i) == '.' || at(i) == '-')
                    ++i;
                auto word = s.mid(start, i - start).toString();
                if (loopName || (boundary && at(i) == '=' && at(i + 1) != '=')) {
                    paint(start, i, Variable);
                    assignment = command && !loopName;
                    command = loopName = false;
                } else if (c.isDigit() && number.match(word).hasMatch()) {
                    paint(start, i, Number);
                } else if (keywords.contains(word) && (command || word == "in" || word == "true" || word == "false")) {
                    paint(start, i, Operator);
                    loopName = word == "for" || word == "select";
                    command = word != "in";
                } else if (command || at(i) == '(') {
                    paint(start, i, Command);
                    command = prefixes.contains(word);
                }
            }
        }
        state.expectCommand = command;
    }
    void highlightBlock(const QString &text) override {
        setFormat(0, text.size(), QColor(ink[Plain]));
        if (document()->characterCount() > 32769) {
            setCurrentBlockUserData(nullptr);
            setCurrentBlockState(-1);
            return;
        }
        auto previous = dynamic_cast<State *>(currentBlock().previous().userData());
        auto state = previous ? new State(*previous) : new State;
        if (compactSource.isEmpty())
            line(text, *state, 0);
        else {
            int offset = 0;
            for (auto part : QStringView(compactSource).split('\n')) {
                line(part, *state, offset);
                offset += part.size() + 1;
            }
        }
        auto old = dynamic_cast<State *>(currentBlockUserData());
        // Qt propagates edits to the following block only when this value changes.
        if (!old || !(*old == *state))
            setCurrentBlockState(currentBlockState() == 1 ? 0 : 1);
        setCurrentBlockUserData(state);
    }
  public:
    explicit ShellHighlight(QTextDocument *d, QString compact = {})
        : QSyntaxHighlighter(d), compactSource(std::move(compact)),
          oversized(d->characterCount() > 32769) {
        connect(d, &QTextDocument::contentsChanged, this, [this] {
            bool large = document()->characterCount() > 32769;
            if (large != oversized) {
                oversized = large;
                rehighlight();
            }
        });
        rehighlight();
    }
};
} // namespace ui
