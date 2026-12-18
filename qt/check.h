// Compiled only in the CI test target. Exercise the widget's real keyboard path.
static int check(Terminal &term, QApplication &app) {
    QTemporaryDir tmp;
    if(!tmp.isValid()) return 1;
    QElapsedTimer clock;
    auto settle=[&]{
        QElapsedTimer delay;
        delay.start();
        while(delay.elapsed()<350) {
            app.processEvents();
            QThread::msleep(10);
        }
    };
    auto wait=[&](QString needle,bool present=true,int bottomRows=0){
        QFile trace("terminal-check.log");
        if(trace.open(QIODevice::Append)) {
            trace.write(needle.toUtf8()+" ");
            trace.close();
        }
        clock.restart();
        do {
            app.processEvents();
            // Wrapped screen rows can share one logical line in libvterm's text export.
            auto text=term.text(bottomRows);
            if(text.contains(needle,Qt::CaseInsensitive)==present) return;
            QThread::msleep(20);
        } while(clock.elapsed()<12000);
        if(trace.open(QIODevice::Append)) trace.write("screen=["+term.text().simplified().right(550).toUtf8()+"]");
        qCritical().noquote()<<"::error::Expected"<<needle<<present<<term.text().simplified().left(650)<<term.text().simplified().right(250);
        throw 1;
    };
    auto key=[&](int k,QString text={},bool ctrl=false){
#ifdef Q_OS_MACOS
        auto control=Qt::MetaModifier;
#else
        auto control=Qt::ControlModifier;
#endif
        QKeyEvent e(QEvent::KeyPress,k,ctrl?control:Qt::NoModifier,text);
        app.sendEvent(&term,&e);
    };
    auto type=[&](QString s){ for(auto c:s) key(c.toUpper().unicode(),QString(c)); };
    auto line=[&](QString s){ type(s); key(Qt::Key_Return); };
    try {
        term.grid(88,24);
#ifdef Q_OS_WIN
        wait("PS");
        settle();
        line("Write-Output (123*456)");
        wait("56088");
        line("$Host.UI.RawUI.WindowSize");
        wait("88");
        line("wsl.exe -d tl-test --exec /bin/sh -i");
        wait("# ");
        line("export TERM=xterm-256color; cd /tmp");
#else
        line("cd '"+tmp.path()+"'");
#endif
        line("stty size");
        wait("24 88");
        line("vim -Nu NONE -n tl-vim && grep -q '^QtVim$' tl-vim && echo VIM''SAVED");
        wait("[New");
        type("iQtVim");
        wait("QtVim");
        term.grid(104,28);
        wait("INSERT");
        key(Qt::Key_Escape);
        line(":echo &columns . 'x' . &lines");
        wait("104x28");
        line(":wq");
        wait("INSERT",false);
        wait("VIMSAVED");
        line("nano -I tl-nano && grep -q '^QtNano$' tl-nano && echo NANO''SAVED");
        wait("GNU nano");
        type("QtNano");
        wait("QtNano");
        term.grid(92,26);
        wait("Write Out",true,2);
        settle();
        key(Qt::Key_O,{},true);
        wait("tl-nano",true,4);
        key(Qt::Key_Return);
        wait("Wrote");
        key(Qt::Key_X,{},true);
        wait("NANOSAVED");
        line("htop; stty size");
        wait("F10",true,1);
        settle();
        term.grid(110,30);
        wait("Quit",true,1);
        settle();
        type("q");
        wait("F10",false);
        wait("30 110");
        QFile("terminal-check.log").copy("checks-passed.log");
        qInfo()<<"Local shell, Vim, nano, htop and PTY resize passed";
        return 0;
    } catch(int) { return 1; }
}
