#pragma once
#include <QtCore>
#ifdef Q_OS_WIN
#include <windows.h>
#include <thread>
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef Q_OS_MACOS
#include <util.h>
#include <libproc.h>
#else
#include <pty.h>
#endif
#endif

class Pty {
#ifdef Q_OS_WIN
    std::thread readerThread;
    QMutex lock;
    QWaitCondition drained;
    QByteArray received;
    bool stopping=false;
    HPCON console{};
    HANDLE input{}, output{}, child{};
    static QString quote(QString value) {
        QString result = "\"";
        int slashes = 0;
        for (QChar c : value) {
            if (c == '\\') { ++slashes; continue; }
            result += QString(c == '"' ? slashes*2+1 : slashes, '\\') + c;
            slashes = 0;
        }
        return result + QString(slashes*2, '\\') + '"';
    }
#else
    int fd = -1;
    pid_t child = -1;
#endif
public:
    QString workingDirectory() const {
#ifdef Q_OS_MACOS
        struct proc_vnodepathinfo paths{};
        if (child > 0 && proc_pidinfo(child, PROC_PIDVNODEPATHINFO, 0, &paths, sizeof(paths)) == sizeof(paths))
            return QFile::decodeName(paths.pvi_cdir.vip_path);
#elif defined(Q_OS_LINUX)
        if (child > 0)
            return QFileInfo(QString("/proc/%1/cwd").arg(child)).symLinkTarget();
#endif
        return {};
    }
    int exitCode=-1;
    void start(QStringList args, short cols, short rows, QString folder) {
#ifdef Q_OS_WIN
        HANDLE reader, writer;
        if (!CreatePipe(&reader,&input,nullptr,0) || !CreatePipe(&output,&writer,nullptr,0))
            qFatal("CreatePipe failed");
        HRESULT hr = CreatePseudoConsole({cols,rows},reader,writer,0,&console);
        CloseHandle(reader);
        CloseHandle(writer);
        if (FAILED(hr)) qFatal("ConPTY failed: %lx",long(hr));
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof(si);
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
        QByteArray memory(bytes,0);
        si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());
        if (!InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&bytes) ||
            !UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
                                      console,sizeof(console),nullptr,nullptr)) qFatal("ConPTY attributes");
        PROCESS_INFORMATION pi{};
        if (args.first() == "powershell.exe")
            args[0] = qEnvironmentVariable("SystemRoot") + "/System32/WindowsPowerShell/v1.0/powershell.exe";
        auto exe = QDir::toNativeSeparators(QStandardPaths::findExecutable(args.first())).toStdWString();
        for (auto &arg : args) arg = quote(arg);
        auto command = args.join(' ').toStdWString();
        auto cwd = QDir::toNativeSeparators(folder).toStdWString();
        if (exe.empty() || !CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,
                  EXTENDED_STARTUPINFO_PRESENT,nullptr,folder.isEmpty()?nullptr:cwd.c_str(),&si.StartupInfo,&pi))
            qFatal("Cannot start terminal process: %lu",GetLastError());
        DeleteProcThreadAttributeList(si.lpAttributeList);
        CloseHandle(pi.hThread);
        child = pi.hProcess;
        // ConPTY can block ResizePseudoConsole or ClosePseudoConsole until its
        // output pipe is drained. Keep reading independently of the GUI thread.
        readerThread=std::thread([this] {
            char buf[16384];
            DWORD n;
            while(ReadFile(output,buf,sizeof(buf),&n,nullptr) && n) {
                QMutexLocker guard(&lock);
                while(!stopping && received.size()>4*1024*1024) drained.wait(&lock);
                if(!stopping) received.append(buf,n);
            }
        });
#else
        qputenv("TERM","xterm-256color");
        QList<QByteArray> strings;
        for (const auto &arg : args) strings << arg.toUtf8();
        std::vector<char*> argv;
        for (auto &s : strings) argv.push_back(s.data());
        argv.push_back(nullptr);
        winsize size{ushort(rows),ushort(cols),0,0};
        auto cwd = QFile::encodeName(folder);
        child = forkpty(&fd,nullptr,nullptr,&size);
        if (!child) {
            if (!cwd.isEmpty() && chdir(cwd.constData())) _exit(126);
            execvp(argv[0],argv.data());
            _exit(127);
        }
        if (child < 0 || fcntl(fd,F_SETFL,O_NONBLOCK)<0) qFatal("forkpty failed");
#endif
    }
    void resize(short cols, short rows) {
#ifdef Q_OS_WIN
        if (console) ResizePseudoConsole(console,{cols,rows});
#else
        winsize size{ushort(rows),ushort(cols),0,0};
        if (fd>=0) ioctl(fd,TIOCSWINSZ,&size);
#endif
    }
    QByteArray readData() {
#ifdef Q_OS_WIN
        QMutexLocker guard(&lock);
        QByteArray result;
        result.swap(received);
        drained.wakeOne();
        return result;
#else
        char data[16384];
        auto n = ::read(fd,data,sizeof(data));
        return n>0 ? QByteArray(data,n) : QByteArray();
#endif
    }
    // Do not queue a password behind unrelated shell input or leave it in the pending buffer.
    bool writeSecret(const QByteArray &bytes) {
        if (!pending.isEmpty() || bytes.isEmpty())
            return false;
#ifdef Q_OS_WIN
        DWORD n = 0;
        return WriteFile(input, bytes.constData(), DWORD(bytes.size()), &n, nullptr) && n == bytes.size();
#else
        return ::write(fd, bytes.constData(), bytes.size()) == bytes.size();
#endif
    }
    QByteArray pending;
    void flush() {
        if (pending.isEmpty()) return;
#ifdef Q_OS_WIN
        DWORD n = 0;
        if (!WriteFile(input,pending.constData(),qMin(512,int(pending.size())),&n,nullptr)) return;
#else
        auto n = ::write(fd,pending.constData(),pending.size());
#endif
        if (n>0) pending.remove(0,n);
    }
    bool finished() {
#ifdef Q_OS_WIN
        if (WaitForSingleObject(child,0)!=WAIT_OBJECT_0)return false;
        DWORD code=0;
        if(GetExitCodeProcess(child,&code))exitCode=int(code);
        return true;
#else
        int status=0;
        if (child>0 && waitpid(child,&status,WNOHANG)==child) {
            if(WIFEXITED(status))exitCode=WEXITSTATUS(status);
            child=-1;
        }
        return child<0;
#endif
    }
    ~Pty() {
#ifdef Q_OS_WIN
        {
            QMutexLocker guard(&lock);
            stopping=true;
            drained.wakeOne();
        }
        CloseHandle(input);
        if(console) ClosePseudoConsole(console);
        if(readerThread.joinable()) readerThread.join();
        CloseHandle(output);
        CloseHandle(child);
#else
        if (fd>=0) close(fd);
        if (child>0 && !finished()) kill(child,SIGHUP);
#endif
    }
};
