#include <QtWidgets>
#include "themes.h"
#include "pty.h"
// Windows SDK defines small, also used as a libvterm cell attribute.
#ifdef small
#undef small
#endif
#include <vterm.h>

namespace ui { class Workspace; }
class Terminal : public QWidget {
    friend class ui::Workspace;
    Pty pty;
    VTerm *vt;
    VTermScreen *screen;
    VTermScreenCallbacks callbacks{};
    bool cursor = true, alt = false;
    int mouse = 0, offset = 0;
    QList<QList<VTermScreenCell>> history;
    // Keep rendering and PTY geometry independent of inherited widget styles.
    QFont terminalFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    static constexpr int padX = 12, padY = 9;
    int cw, ch;
    QPoint cellAt(QPoint pos) const {
        return {qBound(0,(pos.x()-padX)/cw,cols-1), qBound(0,(pos.y()-padY)/ch,rows-1)};
    }
    void mousePosition(QPoint pos) {
        const auto cell = cellAt(pos);
        vterm_mouse_move(vt,cell.y(),cell.x(),VTERM_MOD_NONE);
    }
    int anchor=-1, end=-1;
    bool selecting=false;
    QPoint dragPos;
    QTimer edgeTimer;
    void clearSelection() {
        selecting=false;
        edgeTimer.stop();
        anchor=-1;
    }
    int firstRow() const { return int(history.size())-offset; }
    int edgeDirection() const {
        if (alt) return 0;
        if (dragPos.y()<=contentsRect().top()) return 1;
        if (dragPos.y()>=contentsRect().bottom()) return -1;
        return 0;
    }
    void scrollHistory(int lines) {
        offset=qBound(0,offset+lines,int(history.size()));
        if(selecting) end=index(dragPos);
        update();
    }
    int index(QPoint pos) const {
        const auto cell = cellAt(pos);
        return (firstRow()+cell.y())*cols + cell.x();
    }
    QString selectedText() const {
        if (anchor < 0) return {};
        QString data;
        for(int i=qMin(anchor,end);i<=qMax(anchor,end);i++) {
            if(i>qMin(anchor,end) && i%cols==0) data+='\n';
            auto a=bufferCell(i/cols,i%cols);
            if(!a.chars[0] || a.attrs.conceal) data+=' ';
            else data+=glyph(a);
        }
        return data;
    }
    void copySelection() {
        if (anchor >= 0)
            QApplication::clipboard()->setText(selectedText());
    }
    void contextMenuEvent(QContextMenuEvent *e) override {
        if (mouse && anchor < 0 && !e->modifiers().testFlag(Qt::ShiftModifier))
            return;
        QMenu menu(this);
        auto copy = menu.addAction("Копировать", this, &Terminal::copySelection);
        copy->setEnabled(anchor >= 0);
        menu.addAction("Вставить", this, [this] {
            pasteCommand(QApplication::clipboard()->text(), false);
        });
        menu.exec(e->globalPos());
    }
    QTimer timer;

    QColor fgDefault="#e4e6ee",bgDefault="#101217",selection="#33597c",caret="#80c5ff";
    QList<QColor> ansi;
    QColor color(VTermColor c) const {
        if (VTERM_COLOR_IS_DEFAULT_FG(&c)) return fgDefault;
        if (VTERM_COLOR_IS_DEFAULT_BG(&c)) return bgDefault;
        if(VTERM_COLOR_IS_INDEXED(&c) && c.indexed.idx<ansi.size())return ansi.at(c.indexed.idx);
        vterm_screen_convert_color_to_rgb(screen,&c);
        return QColor(c.rgb.red,c.rgb.green,c.rgb.blue);
    }
    VTermScreenCell cell(int r,int c) const {
        return bufferCell(firstRow()+r,c);
    }
    VTermScreenCell bufferCell(int r,int c) const {
        if (r<history.size()) return history.at(r).value(c);
        r-=int(history.size());
        VTermScreenCell result{};
        vterm_screen_get_cell(screen,{r,c},&result);
        return result;
    }
    static QString glyph(const VTermScreenCell &a) {
        QString s;
        for (char32_t u : a.chars) {
            if (!u || u>0x10ffff) break;
            s += QString::fromUcs4(&u,1);
        }
        return s;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.fillRect(rect(),bgDefault);
        p.setClipRect(contentsRect());
        p.translate(contentsRect().topLeft());
        for (int r=0;r<rows;r++) for (int c=0;c<cols;c++) {
            auto a = cell(r,c);
            if (a.chars[0]==UINT32_MAX) continue;
            auto fg=color(a.fg), bg=color(a.bg);
            if (a.attrs.reverse) std::swap(fg,bg);
            const int i=(firstRow()+r)*cols+c;
            if(anchor>=0 && i>=qMin(anchor,end) && i<=qMax(anchor,end))
                bg=selection;
            QRect box(c*cw,r*ch,cw*qMax(1,int(a.width)),ch);
            p.fillRect(box,bg);
            if (!a.chars[0] || a.attrs.conceal) continue;
            QFont f=terminalFont;
            f.setBold(a.attrs.bold);
            f.setItalic(a.attrs.italic);
            f.setUnderline(a.attrs.underline);
            f.setStrikeOut(a.attrs.strike);
            p.setFont(f);
            p.setPen(fg);
            p.drawText(box,Qt::AlignCenter,glyph(a));
        }
        if (cursor && !offset) {
            VTermPos pos;
            vterm_state_get_cursorpos(vterm_obtain_state(vt),&pos);
            p.fillRect(pos.col*cw,pos.row*ch,cw,ch,caret);
        }
    }
    void resizeEvent(QResizeEvent *) override {
        clearSelection();
        cols=qMax(2,contentsRect().width()/cw);
        rows=qMax(2,contentsRect().height()/ch);
        offset=0;
        vterm_set_size(vt,rows,cols);
        pty.resize(cols,rows);
        update();
    }
    bool event(QEvent *e) override {
        if(e->type()==QEvent::KeyPress) {
            keyPressEvent(static_cast<QKeyEvent*>(e));
            return true;
        }
        return QWidget::event(e);
    }
    void keyPressEvent(QKeyEvent *e) override {
        if (e->key() == Qt::Key_Control || e->key() == Qt::Key_Shift ||
            e->key() == Qt::Key_Meta || e->key() == Qt::Key_Alt || e->key() == Qt::Key_AltGr)
            return;
        const bool shortcut=e->modifiers()==(Qt::ControlModifier|Qt::ShiftModifier);
        if ((shortcut && e->key()==Qt::Key_C) || (anchor>=0 && e->matches(QKeySequence::Copy))) {
            copySelection();
            return;
        }
        offset=0;
        clearSelection();
        update();
        if ((shortcut && e->key()==Qt::Key_V)
#ifdef Q_OS_MACOS
            || e->matches(QKeySequence::Paste)
#endif
            ) {
            pasteCommand(QApplication::clipboard()->text(), false);
            return;
        }
        static const QMap<int,VTermKey> keys = {
            {Qt::Key_Up,VTERM_KEY_UP},{Qt::Key_Down,VTERM_KEY_DOWN},
            {Qt::Key_Left,VTERM_KEY_LEFT},{Qt::Key_Right,VTERM_KEY_RIGHT},
            {Qt::Key_Return,VTERM_KEY_ENTER},{Qt::Key_Enter,VTERM_KEY_ENTER},
            {Qt::Key_Backspace,VTERM_KEY_BACKSPACE},{Qt::Key_Tab,VTERM_KEY_TAB},
            {Qt::Key_Backtab,VTERM_KEY_TAB},{Qt::Key_Escape,VTERM_KEY_ESCAPE},
            {Qt::Key_Home,VTERM_KEY_HOME},{Qt::Key_End,VTERM_KEY_END},
            {Qt::Key_Insert,VTERM_KEY_INS},{Qt::Key_Delete,VTERM_KEY_DEL},
            {Qt::Key_PageUp,VTERM_KEY_PAGEUP},{Qt::Key_PageDown,VTERM_KEY_PAGEDOWN}};
        auto mods=e->modifiers();
#ifdef Q_OS_MACOS
        bool ctrl=mods.testFlag(Qt::MetaModifier);
#else
        bool ctrl=mods.testFlag(Qt::ControlModifier);
#endif
        auto mod=VTermModifier((ctrl?4:0)|(mods.testFlag(Qt::AltModifier)?2:0));
        int k=e->key();
        auto key=keys.value(k,VTERM_KEY_NONE);
        if (k>=Qt::Key_F1 && k<=Qt::Key_F35) key=VTermKey(VTERM_KEY_FUNCTION_0+k-Qt::Key_F1+1);
        if (key!=VTERM_KEY_NONE)
            vterm_keyboard_key(vt,key,VTermModifier(mod|(mods.testFlag(Qt::ShiftModifier)?1:0)));
        else if(ctrl && k>=Qt::Key_A && k<=Qt::Key_Z)
            vterm_keyboard_unichar(vt,k+32,mod);
        else for(auto u:e->text().toUcs4()) vterm_keyboard_unichar(vt,u,mod);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if(!mouse || e->modifiers().testFlag(Qt::ShiftModifier)) {
            if(e->button()!=Qt::LeftButton) return;
            selecting=true;
            dragPos=e->pos();
            anchor=end=index(dragPos);
            update();
            return;
        }
        mousePosition(e->pos());
        vterm_mouse_button(vt,e->button()==Qt::LeftButton?1:3,true,VTERM_MOD_NONE);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if(selecting && e->buttons().testFlag(Qt::LeftButton)) {
            dragPos=e->pos();
            end=index(dragPos);
            if(!edgeDirection()) edgeTimer.stop();
            else if(!edgeTimer.isActive()) edgeTimer.start();
            update();
        } else if(mouse) mousePosition(e->pos());
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if(selecting && e->button()==Qt::LeftButton) {
            selecting=false;
            edgeTimer.stop();
            if(end==anchor) anchor=-1;
            update();
        } else if(mouse && !e->modifiers().testFlag(Qt::ShiftModifier)) {
            mousePosition(e->pos());
            vterm_mouse_button(vt,e->button()==Qt::LeftButton?1:3,false,VTERM_MOD_NONE);
        }
    }
    void wheelEvent(QWheelEvent *e) override {
        int delta=e->angleDelta().y();
        if(!delta) delta=e->pixelDelta().y();
        if(!delta) return;
        if(mouse && !selecting) vterm_mouse_button(vt,delta>0?4:5,true,VTERM_MOD_NONE);
        else if(!alt) {
            if(selecting) dragPos=e->position().toPoint();
            scrollHistory(delta>0?3:-3);
        }
    }
public:
    std::function<void()> onConnected;
    QString lastDirectory;
    QByteArray directoryBuffer;
    void readDirectory(const QByteArray &data) {
        directoryBuffer += data;
        const QByteArray prefix = "\033]7;file://";
        while (true) {
            auto start = directoryBuffer.indexOf(prefix);
            if (start < 0) {
                directoryBuffer = directoryBuffer.right(prefix.size() - 1);
                return;
            }
            directoryBuffer.remove(0, start);
            auto end = directoryBuffer.indexOf('\a');
            auto st = directoryBuffer.indexOf("\033\\");
            if (end < 0 || (st >= 0 && st < end))
                end = st;
            if (end < 0) {
                if (directoryBuffer.size() > 16384)
                    directoryBuffer.clear();
                return;
            }
            auto url = directoryBuffer.mid(4, end - 4);
            // The built-in Bash hook emits raw PWD. Other OSC 7 senders use file URLs.
            auto path = url.startsWith("file://t-launcher/")
                ? QString::fromUtf8(url.mid(17)) : QUrl::fromEncoded(url).path();
            if (path.startsWith('/') && !path.contains(QChar::Null))
                lastDirectory = path;
            directoryBuffer.remove(0, end + 1);
        }
    }
    bool insertSecret(const QByteArray &secret) {
        if (!waiting.isEmpty() || property("closed").toBool() || secret.isEmpty())
            return false;
        for (unsigned char ch : secret)
            if (ch < 32 || ch == 127)
                return false;
        offset = 0;
        clearSelection();
        auto line = secret + '\r';
        const bool sent = pty.writeSecret(line);
        line.fill(0);
        if (!sent)
            return false;
        setFocus();
        update();
        return true;
    }
    int rows=30,cols=100;
    QString text(int bottomRows = 0) const {
        const int first = bottomRows > 0 ? qMax(0, rows - bottomRows) : 0;
        QByteArray bytes((rows-first)*(cols*24+1),0);
        auto n=vterm_screen_get_text(screen,bytes.data(),bytes.size(),{first,rows,0,cols});
        return QString::fromUtf8(bytes.constData(),qMin(qsizetype(n),bytes.size()));
    }
    void grid(int w,int h) { resize(w*cw+2*padX,h*ch+2*padY); }
    void applyTheme(QString name) {
        auto t=ui::theme("terminal",name);
        fgDefault=QColor(t["fg"].toString()); bgDefault=QColor(t["bg"].toString());
        selection=QColor(t["selection"].toString());caret=QColor(t["cursor"].toString(ui::accent));caret.setAlpha(165);
        ansi.clear();
        for(auto v:ui::colors("terminal",name,"ansi"))ansi.append(QColor(v));
        setProperty("terminalTheme",t["id"].toString());
        update();
    }
    void message(QString text){
        auto data=("\r\n"+text+"\r\n").toUtf8();
        vterm_input_write(vt,data.constData(),data.size());
        vterm_screen_flush_damage(screen); update();
    }
    void send(QByteArray s) { pty.pending+=s; }
    std::function<void()> exited;
    QByteArray waiting,received;
    QElapsedTimer connected;
    int exitCode()const{return pty.exitCode;}
    void pasteCommand(QString code,bool run) {
        code.replace("\r\n", "\n").replace('\r', '\n');
        if (code.contains(QRegularExpression("[\\x00-\\x08\\x0b-\\x1f\\x7f]"))) {
            QMessageBox::warning(this, "Вставка", "Удалите управляющие символы из команды.");
            return;
        }
        offset=0;
        auto before=pty.pending.size();
        vterm_keyboard_start_paste(vt);
        // libvterm emits the opening marker only in bracketed paste mode.
        const bool bracketed = before != pty.pending.size();
        if (!bracketed) {
            if (code.contains('\t')) {
                QMessageBox::warning(this, "Табуляция",
                    "Оболочка может принять табуляцию за автодополнение. Замените её пробелами.");
                return;
            }
            if (code.contains('\n')) {
                if (!run) {
                    QMessageBox::warning(this, "Вставка",
                        "Оболочка может выполнить строки сразу при вставке. Вставляйте по одной строке.");
                    return;
                }
                QPointer<Terminal> session(this);
                if (QMessageBox::question(this, "Выполнение команды",
                        "Оболочка получит команды построчно. Выполнить все строки?",
                        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes
                    || !session || property("closed").toBool())
                    return;
                code.replace('\n', '\r');
            }
        }
        pty.pending+=code.toUtf8();
        if (bracketed) vterm_keyboard_end_paste(vt);
        if(run) pty.pending+="\r";
        setFocus();
    }
    Terminal(QStringList args, QString folder={}) {
        edgeTimer.setInterval(60);
        connect(&edgeTimer,&QTimer::timeout,this,[this] {
            const int direction=edgeDirection();
            if(!direction || (direction>0 ? offset==history.size() : !offset))
                edgeTimer.stop();
            else scrollHistory(direction);
        });
        setFocusPolicy(Qt::StrongFocus);
        setWindowTitle("t-launcher · "+args.first());
        terminalFont.setPixelSize(14);
        terminalFont.setStyleHint(QFont::Monospace);
        terminalFont.setFixedPitch(true);
        terminalFont.setKerning(false);
        setFont(terminalFont);
        const QFontMetricsF metrics(terminalFont);
        cw=qMax(1,qCeil(metrics.horizontalAdvance('M')));
        ch=qCeil(metrics.height())+3;
        setContentsMargins(padX,padY,padX,padY);
        setMinimumSize(20*cw+2*padX,5*ch+2*padY);
        vt=vterm_new(rows,cols);
        vterm_set_utf8(vt,1);
        screen=vterm_obtain_screen(vt);
        vterm_screen_enable_altscreen(screen,1);
        callbacks.settermprop=[](VTermProp p,VTermValue *v,void *ctx){
            auto t=static_cast<Terminal*>(ctx);
            if(p==VTERM_PROP_CURSORVISIBLE) t->cursor=v->boolean;
            if(p==VTERM_PROP_ALTSCREEN) { t->clearSelection(); t->alt=v->boolean; t->offset=0; }
            if(p==VTERM_PROP_MOUSE) t->mouse=v->number;
            return 1;
        };
        callbacks.sb_pushline=[](int n,const VTermScreenCell *line,void *ctx){
            auto t=static_cast<Terminal*>(ctx);
            auto &h=t->history;
            h.append(QList<VTermScreenCell>(line,line+n));
            if(h.size()>5000) {
                h.removeFirst();
                if(t->anchor>=0) {
                    if(qMax(t->anchor,t->end)<t->cols) t->clearSelection();
                    else {
                        t->anchor=qMax(0,t->anchor-t->cols);
                        t->end=qMax(0,t->end-t->cols);
                    }
                }
            }
            if(t->offset || t->selecting) t->offset=qMin(t->offset+1,int(h.size()));
            return 1;
        };
        callbacks.sb_clear=[](void *ctx){
            auto t=static_cast<Terminal*>(ctx);
            t->clearSelection();
            t->history.clear();
            t->offset=0;
            return 1;
        };
        vterm_screen_set_callbacks(screen,&callbacks,this);
        vterm_output_set_callback(vt,[](const char *data,size_t n,void *ctx){
            static_cast<Terminal*>(ctx)->pty.pending.append(data,n);
        },this);
        vterm_screen_reset(screen,1);
        grid(cols,rows);
        pty.start(args,cols,rows,folder);
        connect(&timer,&QTimer::timeout,this,[this]{
            for(int i=0;i<8;i++){
                auto data=pty.readData();
                if(data.isEmpty()) break;
                if(!waiting.isEmpty()){
                    received+=data;
                    if(received.contains(waiting)) {
                        connected.start();waiting.clear(); received.clear();
                        if (onConnected) onConnected();
                    } else received=received.right(8192);
                }
                readDirectory(data);
                vterm_input_write(vt,data.constData(),data.size());
                vterm_screen_flush_damage(screen);
                update();
            }
            pty.flush();
            if(pty.finished()) { timer.stop(); if(exited) exited(); else close(); }
        });
        timer.start(12);
    }
    ~Terminal() override { vterm_free(vt); }
};

#include "workspace.h"
#include "migration-check.h"
#ifdef TL_CHECK
#include "check.h"
#ifdef Q_OS_LINUX
#include "sudo-check.h"
#endif
#endif
class DialogLabels final : public QObject {
    bool eventFilter(QObject *obj, QEvent *event) override {
        if (event->type() != QEvent::Show)
            return false;
        if (auto message = qobject_cast<QMessageBox *>(obj)) {
            message->setIcon(QMessageBox::NoIcon);
            for (auto label : message->findChildren<QLabel *>())
                label->setAlignment(Qt::AlignCenter);
            if (!message->parentWidget())
                message->setStyleSheet(QString::fromUtf8(ui::resource("workspace.qss")));
            // The native message grid reserves a leading column for its icon.
            if (auto grid = qobject_cast<QGridLayout *>(message->layout())) {
                grid->setVerticalSpacing(18);
                for (auto widget : message->findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
                    if (!qobject_cast<QDialogButtonBox *>(widget) &&
                        widget->objectName() != "qt_msgbox_label")
                        continue;
                    int index = grid->indexOf(widget);
                    if (index < 0)
                        continue;
                    int row, column, height, width;
                    grid->getItemPosition(index, &row, &column, &height, &width);
                    grid->removeWidget(widget);
                    grid->addWidget(widget, row, 0, height, -1);
                }
            }
            message->adjustSize();
        }
        auto box = qobject_cast<QDialogButtonBox *>(obj);
        if (!box)
            return false;
        box->setCenterButtons(true);
        using B = QDialogButtonBox;
        if (auto layout = qobject_cast<QHBoxLayout *>(box->layout())) {
            auto buttons = box->buttons();
            auto rank = [box](QAbstractButton *button) {
                if (box->standardButton(button) == B::Cancel || button->property("cancelAction").toBool())
                    return 3;
                switch (box->buttonRole(button)) {
                case B::YesRole:
                case B::AcceptRole:
                case B::ApplyRole: return 0;
                case B::NoRole:
                case B::RejectRole: return 2;
                default: return 1;
                }
            };
            std::stable_sort(buttons.begin(), buttons.end(), [&](auto a, auto b) { return rank(a) < rank(b); });
            layout->setDirection(QBoxLayout::LeftToRight);
            while (auto item = layout->takeAt(0))
                delete item;
            layout->addStretch();
            for (auto button : buttons)
                layout->addWidget(button);
            layout->addStretch();
        }
        static const QMap<B::StandardButton, QString> captions{
            {B::Yes, "Да"}, {B::No, "Нет"}, {B::Ok, "ОК"}, {B::Cancel, "Отмена"},
            {B::Save, "Сохранить"}, {B::Open, "Открыть"}, {B::Close, "Закрыть"},
            {B::Discard, "Выйти без сохранения"},
            {B::Apply, "Применить"}, {B::Retry, "Повторить"}, {B::Reset, "Сбросить"}};
        for (auto button : box->buttons()) {
            button->setIcon({});
            auto key = box->standardButton(button);
            if (captions.contains(key) && !(key == B::Ok && button->text() == "Сохранить"))
                button->setText(captions.value(key));
            auto role = box->buttonRole(button);
            QString tone = "neutral";
            if (role == B::NoRole || role == B::DestructiveRole)
                tone = "negative";
            else if (role == B::YesRole || role == B::ApplyRole || key == B::Save ||
                     button->text() == "Сохранить")
                tone = "positive";
            else if (role == B::AcceptRole)
                tone = "confirm";
            if (button->property("deleteAction").toBool()) {
                button->setText("Удалить");
                tone = "negative";
            }
            button->setProperty("tone", tone);
            button->style()->unpolish(button);
            button->style()->polish(button);
        }
        return false;
    }
};
int main(int argc,char **argv) {
    QApplication app(argc,argv);
    app.setApplicationDisplayName("t-launcher");
    QApplication::setAttribute(Qt::AA_DontShowIconsInMenus, false);
    DialogLabels labels;
    app.installEventFilter(&labels);
    auto args=app.arguments().mid(1);
    if(args.value(0)=="--migration-check") {
        try { return ui::migrationCheck(); }
        catch(const QString &e) { qWarning() << e; return 9; }
        catch(const std::exception &e) { qWarning() << e.what(); return 10; }
    }
#if defined(TL_CHECK) && defined(Q_OS_LINUX)
    if(args.value(0)=="--sudo-check") return checkSudo();
#endif
    if (args.value(0) == "--update-check") {
        QWidget context;
        ui::checkUpdates(&context, [&](ui::Release r, QString error) {
            if (!error.isEmpty())
                qWarning().noquote() << error;
            else
                qInfo() << r.version << r.package << r.bytes << r.hash.toHex();
            app.exit(error.isEmpty() ? 0 : 1);
        });
        return app.exec();
    }
    bool safety=args.value(0)=="--safety-check";
    bool groups=args.value(0)=="--group-check";
    bool layout=args.value(0)=="--layout-check";
    bool transferView=args.value(0)=="--transfer-view-check";
    bool checkUI=transferView || layout || groups || safety || args.value(0)=="--ui-check";
#ifndef TL_CHECK
    if(args.isEmpty() || checkUI) {
#else
    if(checkUI) {
#endif
        app.setApplicationName("t-launcher-qt");
        app.setStyle("Fusion");
        QTemporaryDir sandbox;
        bool test=!args.isEmpty();
        if(test && !sandbox.isValid()) return 1;
        try {
        Workspace window(test?sandbox.path():QStandardPaths::writableLocation(QStandardPaths::AppDataLocation),test);
        window.show();
        if(transferView) return window.checkTransferView();
        if(layout) return window.checkLayout();
        if(groups) return window.checkGroups();
        if(safety) return window.checkSafety();
        if(test) return window.check();
        return app.exec();
        } catch(const std::exception &e) {
            QMessageBox::critical(nullptr,"t-launcher",QString::fromUtf8(e.what()));
            return 1;
        }
    }
    if(args.isEmpty()) {
#ifdef Q_OS_WIN
        args={"powershell.exe","-NoLogo"};
#else
        args={qEnvironmentVariable("SHELL","/bin/sh"),"-l"};
#endif
    } else if(args.first()=="--exec") args.removeFirst();
    else args=QStringList{"ssh","-tt","-o","BatchMode=yes"}+args;
    if(args.isEmpty()) return 2;
    Terminal term(args);
    term.show();
#ifdef TL_CHECK
    return check(term,app);
#endif
    QTimer probe;
    if(qEnvironmentVariableIsSet("TL_PROBE")) {
        QObject::connect(&probe,&QTimer::timeout,[&]{
            if(term.text().contains("READY-SSH")) { probe.stop(); term.send("pwd\r"); }
        });
        probe.start(30);
    }
    return app.exec();
}
