#pragma once
#include "widgets.h"

namespace ui {
class FileBridge : public QObject {
    QProcess worker;
    QLockFile lock;
    QByteArray buffer;
    QJsonValue sentProjects; // Null until the first snapshot, even if it is empty.
    int serial = 0;
    bool stopping = false;
    static constexpr int stopTimeout = 12000;
    void requestStop() {
        if (stopping)
            return;
        call("stop");
        stopping = true;
        worker.closeWriteChannel();
    }
    using Reply = std::function<void(Obj, QString)>;
    QHash<int, Reply> replies;

    void receive(Obj msg) {
        auto event = str(msg, "event");
        auto data = msg["data"].toObject();
        if (event == "conflict") {
            questions.append(data);
            if (update)
                update("conflicts", {{"count", int(questions.size()) + int(asking)}});
            prompt();
        } else if (event == "error") {
            error(str(data, "title") + " · " + str(data, "detail"));
        } else if (!event.isEmpty()) {
            if (update)
                update(event, data);
        } else {
            auto callback = replies.take(msg["id"].toInt());
            auto problem = str(msg, "error");
            if (callback)
                callback(msg["result"].toObject(), problem);
            else if (!problem.isEmpty())
                error(problem);
        }
    }
    QList<Obj> questions;
    bool asking = false;
    void prompt() {
        if (asking || questions.isEmpty() || stopping)
            return;
        asking = true;
        auto data = questions.takeFirst();
        auto box = new QMessageBox(QMessageBox::Question, "Копирование", str(data, "message"),
                                   QMessageBox::NoButton, window);
        box->setTextFormat(Qt::PlainText);
        box->setInformativeText(str(data, "detail"));
        auto skip = box->addButton("Пропустить", QMessageBox::RejectRole);
        auto replace = box->addButton("Заменить", QMessageBox::DestructiveRole);
        auto cancel = box->addButton("Отменить копирование", QMessageBox::ActionRole);
        cancel->setProperty("cancelAction", true);
        box->setDefaultButton(skip);
        box->setEscapeButton(skip);
        if (data.contains("checkboxLabel"))
            box->setCheckBox(new QCheckBox(str(data, "checkboxLabel")));
        connect(box, &QDialog::finished, this, [=] {
            int choice = box->clickedButton() == replace ? 1 : box->clickedButton() == cancel ? 2 : 0;
            bool apply = box->checkBox() && box->checkBox()->isChecked();
            call("answer", {data["key"], Obj{{"response", choice}, {"checkboxChecked", apply}}});
            box->deleteLater();
            asking = false;
            if (update)
                update("conflicts", {{"count", int(questions.size())}});
            prompt();
        });
        box->open();
    }
    QWidget *window;
    void error(QString text) {
        if (stopping)
            return;
        auto box = new QMessageBox(QMessageBox::Warning, "Проводник", "", QMessageBox::Ok, window);
        box->setTextFormat(Qt::PlainText);
        box->setText(text);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->open();
    }

  public:
    std::function<void(QString, Obj)> update;
    FileBridge(QWidget *owner, QString dir)
        : QObject(owner), lock(dir + "/transfers.lock"), window(owner) {
        lock.setStaleLockTime(0);
        if (!lock.tryLock()) {
            QString problem;
            if (lock.error() == QLockFile::LockFailedError) {
                qint64 pid = 0;
                QString host, application;
                problem = QString("Очередь уже открыта в другом окне.\nЕсли приложение только что "
                                  "закрыто, дождитесь завершения файловой службы (до %1 с) "
                                  "и повторите запуск.").arg(stopTimeout / 1000);
                if (lock.getLockInfo(&pid, &host, &application))
                    problem += QString("\nПроцесс: %1 · PID: %2 · компьютер: %3")
                                   .arg(application).arg(pid).arg(host);
            } else {
                problem = "Не удалось создать блокировку очереди. Проверьте права доступа и свободное место.";
            }
            throw std::runtime_error((problem + "\n" + dir + "/transfers.lock").toStdString());
        }
        connect(&worker, &QProcess::readyReadStandardOutput, this, [this] {
            buffer += worker.readAllStandardOutput();
            while (true) {
                auto pos = buffer.indexOf('\n');
                if (pos < 0)
                    break;
                auto msg = QJsonDocument::fromJson(buffer.left(pos)).object();
                buffer.remove(0, pos + 1);
                if (!stopping)
                    receive(msg);
            }
        });
        connect(&worker, &QProcess::finished, this, [this] {
            if (!stopping)
                error("Файловый процесс остановлен. Перезапустите приложение.\n" +
                      QString::fromUtf8(worker.readAllStandardError()).right(600));
        });
        auto bin = QCoreApplication::applicationDirPath();
        QString binary = bin + "/tl-files";
#ifdef Q_OS_WIN
        binary += ".exe";
#endif
        worker.start(binary, {dir});
        if (!worker.waitForStarted(5000))
            throw std::runtime_error("Не удалось запустить файловую службу.");
    }
    bool sync(const Arr &projects) {
        Arr endpoints;
        for (auto v : projects) {
            Obj p;
            for (QString key : {"id", "name", "host", "key", "port"})
                p[key] = v.toObject()[key];
            endpoints.append(p);
        }
        if (sentProjects == endpoints || !call("projects", endpoints))
            return false;
        sentProjects = endpoints;
        return true;
    }
    bool call(QString method, Arr args = {}, Reply callback = {}) {
        if (stopping || worker.state() == QProcess::NotRunning) {
            if (callback)
                callback({}, "Файловый процесс остановлен");
            return false;
        }
        int request = ++serial;
        if (callback)
            replies.insert(request, callback);
        const auto message = QJsonDocument(Obj{{"id", request}, {"method", method}, {"args", args}})
                                 .toJson(QJsonDocument::Compact) + '\n';
        if (worker.write(message) == message.size())
            return true;
        if (callback)
            replies.take(request)({}, "Не удалось отправить запрос файловому процессу");
        return false;
    }
    bool isStopping() const { return stopping; }
    bool stopForClose() {
        if (worker.state() == QProcess::NotRunning) {
            lock.unlock();
            return true;
        }
        if (!stopping) {
            // Retry closing only after the worker has finished writing the queue.
            connect(&worker, &QProcess::finished, window, &QWidget::close, Qt::QueuedConnection);
            QTimer::singleShot(stopTimeout, Qt::PreciseTimer, &worker, &QProcess::kill);
            requestStop();
        }
        return false;
    }
    // Destruction and tests may run without an event loop.
    void shutdown() {
        requestStop();
        if (worker.state() != QProcess::NotRunning && !worker.waitForFinished(stopTimeout)) {
            worker.kill();
            worker.waitForFinished();
        }
        lock.unlock();
    }
    ~FileBridge() override { shutdown(); }
};
} // namespace ui
