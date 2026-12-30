#include "copy.h"
#include <condition_variable>
#include <iostream>
#include <mutex>
#ifdef Q_OS_WIN
#include <io.h>
#else
#include <unistd.h>
#endif

namespace files {
using Lock = std::unique_lock<std::mutex>;
static void send(J msg) {
  static std::mutex output;
  Lock lock(output);
  std::cout << QJsonDocument(msg).toJson(QJsonDocument::Compact).constData()
            << std::endl;
}
static void event(QString name, J data) {
  send({{"event", name}, {"data", data}});
}
static J read(QString file) {
  QFile f(file);
  require(f.open(QIODevice::ReadOnly), f.errorString());
  auto doc = QJsonDocument::fromJson(f.readAll());
  require(doc.isObject(), "Ошибка чтения " + file);
  return doc.object();
}
static void save(QString file, J data) {
  QSaveFile f(file);
  auto b = QJsonDocument(data).toJson(QJsonDocument::Compact);
  require(f.open(QIODevice::WriteOnly) &&
              f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) &&
              f.write(b) == b.size() && f.commit(),
          "Ошибка сохранения " + file);
}
struct Job {
  J record;
  QString id, phase, reason;
  int request = 0;
  bool restored = false, running = false, scan = false, committing = false,
       cancel = false, stop = false;
  bool held() const {
    return restored || record["manual"].toBool() ||
           record["childrenHeld"].toBool() || !reason.isEmpty();
  }
  void notify(QString state) {
    phase = state;
    auto p = record["endpoint"].toObject();
    auto host = s(p, "host");
#ifdef Q_OS_MACOS
    QString local = "Mac";
#elif defined(Q_OS_WIN)
    QString local = "Windows";
#else
    QString local = "Linux";
#endif
    QString a = record["fromLocal"].toBool() ? local : host,
            b = record["toLocal"].toBool() ? local : host;
    J msg = record["progress"].toObject();
    msg["job"] = id;
    msg["phase"] = phase;
    msg["reason"] = reason;
    msg["restored"] = restored;
    msg["projectId"] = p["id"];
    msg["project"] = p["name"];
    msg["route"] = a == b ? a : a + " → " + b;
    msg["name"] = record["name"];
    msg["move"] = record["move"];
    msg["source"] = record["source"];
    msg["destination"] = join(s(record, "folder"), s(record, "name"));
    msg["directory"] = record["directory"];
    if (phase != "copying")
      msg["children"] = record.value("children");
    event("transfer-progress", msg);
  }
};
using Ptr = std::shared_ptr<Job>;
class Queue {
  QString dir, settings, historyFile;
  int speed = 0, days = 30;
  QElapsedTimer refill;
  double credit = 0;
  A history;
  void prune(bool changed = false) {
    auto cutoff = QDateTime::currentMSecsSinceEpoch() - days * 86400000LL;
    while (!history.isEmpty() && (!days || history.first().toObject()["time"].toInteger() <= cutoff)) {
      history.removeFirst();
      changed = true;
    }
    if (changed)
      save(historyFile, {{"entries", history}});
  }
  void archive(Ptr j) {
    if (!days || j->cancel)
      return;
    auto r = j->record;
    auto p = r["endpoint"].toObject();
    history.append(J{{"time", QDateTime::currentMSecsSinceEpoch()},
                     {"projectId", p["id"]}, {"project", p["name"]},
                     {"source", r["source"]}, {"destination", join(s(r,"folder"), s(r,"name"))},
                     {"fromLocal", r["fromLocal"]}, {"toLocal", r["toLocal"]},
                     {"move", r["move"]}, {"phase", j->phase == "interrupted" ? QString("failed") : j->phase}, {"reason", j->reason}});
    try {
      prune(true);
    } catch (QString e) {
      event("error", {{"title", "История передач"}, {"detail", e}});
    }
  }
  QMap<QString, J> projects;
  QMap<QString, Ptr> jobs;
  QStringList order;
  int limit = 2, serial = 0;
  bool started = false, paused = false, closing = false;
  std::mutex mutex;
  std::condition_variable answers;
  QMap<int, J> replies;
  QThreadPool pool;
  QString file(QString id) { return join(dir, id + ".json"); }
  void persist(Ptr j) { save(file(j->id), j->record); }
  bool valid(J p) {
    auto id = s(p, "id");
    if (!projects.contains(id))
      return false;
    for (auto k : {"host", "key", "port"})
      if (s(projects.value(id), k) != s(p, k))
        return false;
    return true;
  }
  void add(J record, int request = 0) {
    auto j = std::make_shared<Job>();
    j->record = record;
    j->id = s(record, "job");
    j->request = request;
    j->restored = !request && !record["manual"].toBool();
    if (request)
      persist(j);
    if (!order.contains(j->id))
      order << j->id;
    jobs.insert(j->id, j);
    j->notify(j->held() ? "paused" : "queued");
  }
  void restore() {
    if (QFile::exists(settings)) {
      auto q = read(settings);
      speed = qBound(0, q["speed"].toInt(), 10000000);
      days = qBound(0, q["days"].toInt(30), 3650);
      paused = q["paused"].toBool();
      limit = qBound(1, q["limit"].toInt(2), 8);
      order = q["order"].toVariant().toStringList();
      order.removeDuplicates();
    }
    try {
      if (QFile::exists(historyFile))
        history = read(historyFile)["entries"].toArray();
      prune();
    } catch (QString e) {
      event("error", {{"title", "История передач"}, {"detail", e}});
    }
    for (auto n : QDir(dir).entryList({"*.json"}, QDir::Files)) {
      try {
        auto r = read(join(dir, n));
        auto id = s(r, "job");
        require(!QUuid(id).isNull() && id + ".json" == n && r["version"] == 1,
                "Повреждено задание " + n);
        add(r);
      } catch (QString e) {
        event("error", {{"title", "Ошибка очереди"}, {"detail", e}});
      }
    }
    order.removeIf([&](QString id) { return !jobs.contains(id); });
    started = true;
    schedule();
  }
  void interrupt(Ptr j) {
    if (j->running && !j->committing && !j->cancel) {
      j->stop = true;
      j->notify("pausing");
      answers.notify_all();
    }
  }
  void schedule() {
    if (closing)
      return;
    int slotsLeft = paused ? 0 : limit;
    int active = 0;
    QStringList ready;
    for (auto id : order) {
      auto j = jobs.value(id);
      if (j->running)
        active++;
      if (j->cancel || j->scan)
        continue;
      if (!j->held() && slotsLeft-- > 0)
        ready << id;
      else if (j->running)
        interrupt(j);
    }
    for (auto id : order) {
      auto j = jobs.value(id);
      if (j->running)
        continue;
      if (!j->cancel && !j->scan && (!ready.contains(id) || active >= limit))
        continue;
      if (!valid(j->record["endpoint"].toObject()) && !j->cancel) {
        j->scan = false;
        j->reason = "Параметры подключения изменились";
        j->notify("interrupted");
        archive(j);
        continue;
      }
      j->running = true;
      j->stop = false;
      ++active;
      if (!j->scan && !j->cancel) {
        j->record["started"] = true;
        j->notify("planning");
      }
      pool.start([this, j] { work(j); });
    }
    A running;
    for (auto id : order)
      if (jobs.value(id)->running && !jobs.value(id)->scan)
        running.append(id);
    J state{{"paused", paused},
            {"limit", limit}, {"speed", speed}, {"days", days},
            {"order", A::fromStringList(order)}};
    save(settings, state);
    state["running"] = running;
    event("queue-state", state);
  }
  bool ask(Ptr j, QString dest, QString kind, Info old, int &policy) {
    Lock lock(mutex);
    if (j->stop || closing)
      throw QString();
    bool regular = kind == "файл" && old.file();
    if (regular && policy >= 0)
      return policy == 1;
    auto key = QString::fromUtf8(json({dest, kind, old.kind, old.stamp}));
    auto choices = j->record["choices"].toArray();
    for (auto v : choices)
      if (v.toArray().at(0) == key)
        return v.toArray().at(1).toObject()["response"] == 1;
    int number = ++serial;
    auto location = j->record["toLocal"].toBool()
                        ? QString("Этот компьютер")
                        : s(j->record["endpoint"].toObject(), "host");
    J data{{"key", number},
           {"message", regular ? "Файл уже существует" : "Совпадение имён"},
           {"detail",
            location + "\n" + dest + "\nИсточник — " + kind +
                ". Заменить объект (" + old.kind + ")?" +
                (old.dir() ? " Папка будет удалена со всем содержимым." : "")}};
    if (regular)
      data["checkboxLabel"] = "Применить ко всем оставшимся файлам";
    replies.insert(number, {});
    event("conflict", data);
    answers.wait(lock, [&] {
      return closing || j->stop || !replies.value(number).isEmpty();
    });
    auto answer = replies.take(number);
    if (closing || j->stop)
      throw QString();
    int response = answer["response"].toInt();
    if (response == 2) {
      j->stop = j->cancel = true;
      throw QString();
    }
    choices.append(A{key, answer});
    j->record["choices"] = choices;
    persist(j);
    if (regular && answer["checkboxChecked"].toBool())
      policy = response;
    return response == 1;
  }
  void work(Ptr j) {
    Lock guard(mutex);
    auto r = j->record;
    auto p = r["endpoint"].toObject();
    bool from = r["fromLocal"].toBool(), to = r["toLocal"].toBool(),
         scan = j->scan;
    bool cleanup = j->cancel;
    auto cache = join(s(r, "folder"), ".t-launcher-" + j->id);
    auto check = [&] {
      Lock lock(mutex);
      if (j->stop && !j->committing)
        throw QString();
    };
    Copy copy;
    copy.allowance = [this, j](int requested) {
      Lock lock(mutex);
      while (speed) {
        if (j->stop)
          throw QString();
        double rate = speed * 1024.0;
        credit = qMin(rate / 10, credit + rate * refill.nsecsElapsed() / 1e9);
        refill.restart();
        int chunk = qMin(requested, qMax(1, int(rate / 20)));
        if (credit >= chunk) {
          credit -= chunk;
          return chunk;
        }
        answers.wait_for(lock, std::chrono::milliseconds(10));
      }
      return requested;
    };
    copy.cache = cache;
    copy.offsets = r["offsets"].toObject();
    QString problem;
    guard.unlock();
    try {
      std::unique_ptr<Sftp> ssh;
      if (!cleanup) {
        if (!from || (!scan && !to))
          ssh = std::make_unique<Sftp>(p, check);
        copy.src = {from ? nullptr : ssh.get(), check};
        copy.dst = {to ? nullptr : ssh.get(), check};
        copy.source = s(r, "source");
        copy.folder = s(r, "folder");
        copy.name = checked(s(r, "name"));
        auto target = join(copy.folder, copy.name);
        if (from == to) {
          auto a = QDir::cleanPath(copy.source), b = QDir::cleanPath(target);
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
          if (from) {
            a = a.toCaseFolded();
            b = b.toCaseFolded();
          }
#endif
          require(a != b && a != "/" && !a.startsWith(b + "/") &&
                      !b.startsWith(a + "/"),
                  "Пути пересекаются");
        }
        if (r["move"].toBool()) {
          require(from && to && !scan, "Перемещение доступно только локально");
          {
            Lock lock(mutex);
            if (j->stop)
              throw QString();
            j->committing = true;
            j->notify("committing");
          }
          QFileInfo dest(target);
          require(!dest.exists() && !dest.isSymLink(), "Уже существует " + target);
          copy.src.rename(copy.source, target);
        } else {
          Tree tree;
          tree.scan(copy.src, copy.source);
          A children = tree.children();
          if (r["directory"].toBool()) {
            Lock lock(mutex);
            if (!j->record.value("children").isArray()) {
              j->record["children"] = children;
              persist(j);
              j->notify(j->phase);
            }
            children = j->record["children"].toArray();
          }
          if (!scan) {
            int policy = -1;
            QElapsedTimer timer;
            timer.start();
            copy.ask = [&](QString dest, QString kind, Info old) {
              return ask(j, dest, kind, old, policy);
            };
            copy.report = [&](J progress) {
              Lock lock(mutex);
              if (j->stop)
                throw QString();
              j->record["progress"] = progress;
              j->notify("copying");
              if (timer.elapsed() >= 1000) {
                j->record["offsets"] = copy.offsets;
                persist(j);
                timer.restart();
              }
            };
            copy.commit = [&] {
              Lock lock(mutex);
              if (j->stop)
                throw QString();
              j->committing = true;
              j->notify("committing");
            };
            copy.run(tree, children);
          }
        }
      }
    } catch (QString e) {
      problem = e;
    }
    guard.lock();
    try {
      j->record["offsets"] = copy.offsets;
      if (j->cancel || (!problem.isEmpty() && j->committing)) {
        if (!r["move"].toBool() && j->record["started"].toBool()) {
          bool permitted = to || valid(p);
          guard.unlock();
          try {
            require(permitted, "Изменились параметры проекта");
            std::unique_ptr<Sftp> remote;
            if (!to)
              remote = std::make_unique<Sftp>(p, [] {});
            Storage{remote.get(), [] {}}.remove(cache);
          } catch (QString e) {
            event("error",
                  {{"title", "Не удалось удалить " + cache}, {"detail", e}});
          }
          guard.lock();
        }
      }
      bool finished = j->committing;
      if (finished && problem.isEmpty() && r["directory"].toBool()) {
        auto children = j->record["children"].toArray();
        for (int i = 0; i < children.size(); ++i) {
          auto c = children[i].toObject();
          if (c["state"] == "paused")
            finished = false;
          if (c["state"] == "pending")
            c["state"] =
                copy.included.contains(s(c, "path")) ? "done" : "skipped";
          children[i] = c;
        }
        j->record["children"] = children;
        if (!finished) {
          j->record["childrenHeld"] = true;
          j->record["progress"] = J{};
        }
      }
      j->running = j->scan = j->committing = false;
      if (j->cancel || finished) {
        j->reason = problem;
        j->notify(j->cancel           ? "cancelled"
                  : problem.isEmpty() ? "complete"
                                      : "failed");
        archive(j);
        jobs.remove(j->id);
        order.removeAll(j->id);
        QFile::remove(file(j->id));
        if (j->request)
          send({{"id", j->request}, {"result", J{{"cancelled", j->cancel}}}});
      } else {
        if (!j->stop && !problem.isEmpty())
          j->reason = problem;
        persist(j);
        j->notify(!j->reason.isEmpty() ? "interrupted"
                  : j->held()          ? "paused"
                                       : "queued");
        if (!j->stop && !problem.isEmpty())
          archive(j);
      }
      schedule();
    } catch (QString e) {
      event("error", {{"title", "Ошибка очереди"}, {"detail", e}});
    }
  }
  void edit(Ptr j, A a) {
    auto op = a.at(1).toString();
    auto list = j->record["children"].toArray();
    int from = -1, to = -1;
    for (int i = 0; i < list.size(); ++i) {
      auto c = list[i].toObject();
      if (c["state"] != "pending" && c["state"] != "paused")
        continue;
      if (c["path"] == a.at(2))
        from = i;
      if (c["path"] == a.at(3))
        to = i;
    }
    if (from < 0)
      return;
    auto c = list[from].toObject();
    if (op == "move" && to >= 0) {
      auto v = list.takeAt(from);
      list.insert(to, v);
    } else {
      c["state"] = op == "cancel"  ? "cancelled"
                   : op == "pause" ? "paused"
                                   : "pending";
      list[from] = c;
    }
    bool pending = false, held = false;
    for (auto v : list) {
      auto state = v.toObject().value("state");
      pending |= state == "pending";
      held |= state == "paused";
    }
    j->record["children"] = list;
    j->record["childrenHeld"] = !pending && held;
    interrupt(j);
    if (!pending && !held)
      j->cancel = true;
  }

public:
  Queue(QString root)
      : dir(join(root, "transfers")), settings(join(root, "queue.json")),
        historyFile(join(root, "transfer-history.json")) {
    refill.start();
    require(QDir().mkpath(dir), "Не удалось создать каталог очереди");
    pool.setMaxThreadCount(16);
  }
  void shutdown() {
    {
      Lock lock(mutex);
      closing = true;
      for (auto j : jobs)
        interrupt(j);
      answers.notify_all();
    }
    pool.waitForDone();
  }
  void dispatch(J msg) {
    Lock lock(mutex);
    auto method = s(msg, "method");
    auto a = msg["args"].toArray();
    int id = msg["id"].toInt();
    auto key = a.at(0).toString();
    if (method == "projects") {
      projects.clear();
      for (auto v : a) {
        auto p = v.toObject();
        projects.insert(s(p, "id"), p);
      }
      if (!started)
        restore();
      return;
    }
    if (method == "answer") {
      int n = a.at(0).toInt();
      if (replies.contains(n))
        replies[n] = a.at(1).toObject();
      answers.notify_all();
      return;
    }
    require(started, "Очередь не готова");
    if (method == "files") {
      auto p = projects.value(key);
      require(key.isEmpty() || !s(p, "host").isEmpty(), "Проект закрыт");
      pool.start([=] {
        try {
          std::unique_ptr<Sftp> ssh;
          if (!key.isEmpty())
            ssh = std::make_unique<Sftp>(p, [] {});
          Storage io{ssh.get(), [] {}};
          auto dir = io.real(a.at(2).toString());
          J result;
          if (a.at(1) == "mkdir" || a.at(1) == "rename") {
            auto path = join(dir, checked(a.at(4).toString()));
            require(!io.stat(path), "Файл или папка с таким именем уже существует");
            if (a.at(1) == "mkdir")
              io.mkdir(path);
            else
              io.rename(join(dir, checked(a.at(3).toString())), path);
          } else if (a.at(1) == "delete")
            io.remove(join(dir, checked(a.at(4).toString())));
          else {
            A items;
            auto entries = io.list(dir);
            for (auto it = entries.begin(); it != entries.end(); ++it)
              items.append(J{{"name", it.key()},
                             {"dir", it->dir},
                             {"size", it->dir ? 0 : it->size},
                             {"modified", it->modified},
                             {"created", it->created},
                             {"link", it->link},
                             {"path", join(dir, it.key())}});
            result = {{"path", dir},
                      {"parent", QDir::cleanPath(join(dir, ".."))},
                      {"items", items}};
          }
          send({{"id", id}, {"result", result}});
        } catch (QString e) {
          send({{"id", id}, {"error", e}});
        }
      });
      return;
    }
    if (method == "pruneHistory") {
      prune();
      return;
    }
    if (method == "history") {
      prune();
      send({{"id", id}, {"result", J{{"entries", history}}}});
      return;
    }
    if (method == "transfer") {
      bool move = a.at(7).toBool();
      require(!move || (a.at(1).toBool() && a.at(5).toBool()), "Только локальное перемещение");
      auto p = projects.value(key);
      require(!p.isEmpty(), "Проект закрыт");
      require((a.at(1).toBool() && a.at(5).toBool()) || !s(p, "host").isEmpty(),
              "Нет подключения");
      add({{"version", 1},
           {"job", uuid()},
           {"endpoint", p},
           {"fromLocal", a.at(1)},
           {"source", a.at(2)},
           {"folder", a.at(3)},
           {"name", checked(a.at(4).toString())},
           {"toLocal", a.at(5)},
           {"move", move}, {"directory", !move && a.at(6).toBool()}},
          id);
    } else if (method == "configureQueue") {
      if (key == "preferences") {
        speed = qBound(0, a.at(1).toInt(), 10000000);
        limit = qBound(1, a.at(2).toInt(limit), 8);
        credit = 0;
        refill.restart();
      }
      if (key == "historyDays") {
        days = qBound(0, a.at(1).toInt(days), 3650);
        prune();
      }
      if (key == "limit")
        limit = qBound(1, a.at(1).toInt(), 8);
      if (key == "pause")
        paused = true;
      if (key == "run") {
        paused = false;
        for (auto j : jobs)
          if (j->restored) {
            j->restored = false;
            j->notify(j->held() ? "paused" : "queued");
          }
      }
      if (key == "move") {
        int i = order.indexOf(a.at(1).toString()),
            k = order.indexOf(a.at(2).toString());
        if (i >= 0 && k >= 0)
          order.move(i, k);
      }
    } else if (auto j = jobs.value(key)) {
      if (j->committing || j->cancel)
        return;
      if (method == "folderFiles") {
        if (j->running || j->record.value("children").isArray())
          return;
        j->scan = true;
      } else if (method == "editChild")
        edit(j, a);
      else if (method == "cancelTransfer") {
        interrupt(j);
        j->cancel = true;
      } else if (method == "pauseTransfer") {
        j->record["manual"] = true;
        j->restored = false;
        interrupt(j);
      } else if (method == "resumeTransfer") {
        j->record["manual"] = false;
        j->restored = false;
        j->reason.clear();
        if (j->record["childrenHeld"].toBool()) {
          auto list = j->record["children"].toArray();
          for (int i = 0; i < list.size(); ++i) {
            auto c = list[i].toObject();
            if (c["state"] == "paused") {
              c["state"] = "pending";
              list[i] = c;
            }
          }
          j->record["children"] = list;
          j->record["childrenHeld"] = false;
        }
      }
      persist(j);
      if (!j->running)
        j->notify(j->held() ? "paused" : "queued");
    }
    schedule();
  }
};
} // namespace files
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  using namespace files;
  if (argc != 2)
    return 1;
  try {
    Queue queue(app.arguments().at(1));
    // On macOS the SIGCHLD from OpenSSH can interrupt a blocking pipe
    // read. Retry without discarding any partial JSON frame.
    QByteArray buffer;
    char chunk[16384];
    bool stop = false;
    while (!stop) {
#ifdef Q_OS_WIN
      auto n = ::_read(0, chunk, sizeof chunk);
#else
      auto n = ::read(STDIN_FILENO, chunk, sizeof chunk);
#endif
      if (n < 0 && errno == EINTR)
        continue;
      if (n <= 0)
        break;
      buffer.append(chunk, n);
      qsizetype end;
      while ((end = buffer.indexOf('\n')) >= 0) {
        auto msg = QJsonDocument::fromJson(buffer.left(end)).object();
        buffer.remove(0, end + 1);
        if (msg["method"] == "stop") {
          stop = true;
          break;
        }
        try {
          queue.dispatch(msg);
        } catch (QString e) {
          send({{"id", msg["id"]}, {"error", e}});
        }
      }
    }
    queue.shutdown();
  } catch (QString e) {
    std::cerr << e.toStdString();
    return 1;
  }
}
