#pragma once
#include "widgets.h"

namespace ui {
class FileBridge : public QObject {
    QProcess worker;
    QLockFile lock;
    QByteArray buffer;
    int serial = 0;
    bool stopping = false;
    using Reply = std::function<void(Obj, QString)>;
    QHash<int, Reply> replies;

    void receive(Obj msg) {
        auto event = str(msg, "event");
        auto data = msg["data"].toObject();
        if (event == "conflict") {
            questions.append(data);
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
        if (!lock.tryLock())
            throw std::runtime_error("Очередь уже открыта в другом окне.");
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
        QString node = QStandardPaths::findExecutable("node");
        QString script = bin + "/services/qt/file-worker.cjs";
#ifdef Q_OS_MACOS
        if (QFileInfo::exists(bin + "/../Resources/services/qt/file-worker.cjs")) {
            node = bin + "/node";
            script = bin + "/../Resources/services/qt/file-worker.cjs";
        }
#endif
        auto env = QProcessEnvironment::systemEnvironment();
        env.remove("NODE_OPTIONS");
        env.remove("NODE_PATH");
        worker.setProcessEnvironment(env);
        worker.start(node, {script, dir});
        if (!worker.waitForStarted(5000))
            throw std::runtime_error("Не удалось запустить Node.js для проводника.");
    }
    void sync(Arr projects) {
        Arr endpoints;
        for (auto v : projects) {
            Obj p;
            for (QString key : {"id", "name", "host", "key", "port"})
                p[key] = v.toObject()[key];
            endpoints.append(p);
        }
        call("projects", endpoints);
    }
    void call(QString method, Arr args = {}, Reply callback = {}) {
        if (stopping || worker.state() == QProcess::NotRunning) {
            if (callback)
                callback({}, "Файловый процесс остановлен");
            return;
        }
        int request = ++serial;
        if (callback)
            replies.insert(request, callback);
        worker.write(QJsonDocument(Obj{{"id", request}, {"method", method}, {"args", args}})
                         .toJson(QJsonDocument::Compact) +
                     "\n");
    }
    void shutdown() {
        if (stopping)
            return;
        call("stop");
        stopping = true;
        if (worker.state() != QProcess::NotRunning) {
            worker.closeWriteChannel();
            if (!worker.waitForFinished(12000)) {
                worker.kill();
                worker.waitForFinished();
            }
        }
        lock.unlock();
    }
    ~FileBridge() override { shutdown(); }
};
} // namespace ui
