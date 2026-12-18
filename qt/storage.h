#pragma once
#include <QtCore>
#include "ssh-errors.h"
#include <cstring>
#ifndef Q_OS_WIN
#include <sys/stat.h>
#endif
namespace files {
using J = QJsonObject;
using A = QJsonArray;
inline QString s(const J &j, QString k) { return j[k].toString(); }
inline QByteArray json(A a) {
  return QJsonDocument(a).toJson(QJsonDocument::Compact);
}
inline void require(bool ok, QString why = "Некорректный ответ SFTP") {
  if (!ok)
    throw why;
}
inline QString join(QString a, QString b) {
  return b.isEmpty()   ? a
         : a.isEmpty() ? b
                       : a + (a.endsWith('/') ? "" : "/") + b;
}
inline QString parent(QString p) {
  return p.left(qMax(0, int(p.lastIndexOf('/'))));
}
inline QString checked(QString n) {
  require(!n.isEmpty() && n != "." && n != ".." && !n.contains('/') &&
              !n.contains(QChar::Null),
          "Недопустимое имя файла");
#ifdef Q_OS_WIN
  require(
      !n.contains(QRegularExpression(
          R"rx([\\:*?"<>|]|[. ]$|^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\.|$))rx",
          QRegularExpression::CaseInsensitiveOption)),
      "Недопустимое имя Windows");
#endif
  return n;
}
struct ListingEntry {
  bool dir;
  qint64 size, modified, created = -1;
  bool link = false;
};
struct Info {
  QString kind, stamp;
  qint64 size = 0;
  int mode = 0;
  qint64 modified = -1;
  bool dir() const { return kind == "папка"; }
  bool file() const { return kind == "файл"; }
  operator bool() const { return !kind.isEmpty(); }
};
inline Info describe(qint64 size, QJsonValue time, int mode,
                     QJsonValue changed = {}, QJsonValue inode = {}) {
  int type = mode & 0170000;
  return {type == 0040000   ? "папка"
          : type == 0100000 ? "файл"
          : type == 0120000 ? "ссылка"
                            : "спецфайл",
          QString::fromUtf8(json({size, time, changed, inode, mode})), size,
          mode};
}
// SFTP v3. Reject invalid field lengths before allocating buffers.
inline QByteArray word(quint32 n) {
  quint32 v = qToBigEndian(n);
  return QByteArray(reinterpret_cast<char *>(&v), 4);
}
inline QByteArray field(QByteArray b) { return word(b.size()) + b; }
inline QByteArray path(QString p) { return field(p.toUtf8()); }
struct Packet {
  QByteArray bytes;
  qsizetype pos = 0;
  QByteArray take(quint32 n) {
    require(n <= bytes.size() - pos);
    pos += n;
    return bytes.mid(pos - n, n);
  }
  quint32 num() { return qFromBigEndian<quint32>(take(4).constData()); }
  QByteArray string() { return take(num()); }
  QString text() {
    auto b = string();
    auto t = QString::fromUtf8(b);
    require(t.toUtf8() == b && !t.contains(QChar::Null),
            "Некорректное имя SFTP");
    return t;
  }
  Info attrs() {
    auto flags = num();
    qint64 size = 0;
    int mode = 0;
    QJsonValue time;
    if (flags & 1) {
      auto hi = num();
      require(hi <= 0x7fffffff);
      size = (qint64(hi) << 32) | num();
    }
    if (flags & 2)
      take(8);
    if (flags & 4)
      mode = num();
    if (flags & 8) {
      num();
      time = qint64(num());
    }
    if (flags & 0x80000000) {
      auto count = num();
      while (count--) {
        string();
        string();
      }
    }
    auto info = describe(size, time, mode);
    info.modified = time.toInteger(-1);
    return info;
  }
};
class Sftp {
  QProcess ssh;
  quint32 serial = 0;
  std::function<void()> check;
  QByteArray readExact(int n) {
    QByteArray b;
    QElapsedTimer timer;
    timer.start();
    while (b.size() < n) {
      check();
      if (ssh.bytesAvailable())
        b += ssh.read(n - b.size());
      else if (!ssh.waitForReadyRead(100) &&
               (ssh.state() == QProcess::NotRunning ||
                timer.elapsed() > 35000)) {
        auto err =
            QString::fromUtf8(ssh.readAllStandardError()).right(600).trimmed();
        if (err.isEmpty())
          throw timer.elapsed() > 35000
                    ? QString("Сервер SFTP не ответил вовремя. Проверьте сеть и VPN.")
                    : QString("Соединение SFTP прервано");
        auto hint = ssh::diagnose(err).hint;
        throw hint.isEmpty() ? err : hint + "\n" + err;
      }
    }
    return b;
  }
  quint32 submit(int type, const QByteArray &data) {
    check();
    auto id = type == 1 ? 3 : ++serial;
    auto b = QByteArray(1, char(type)) + word(id) + data;
    require(ssh.write(word(b.size()) + b) == b.size() + 4, "Ошибка записи SSH");
    return id;
  }
  // SFTP replies can arrive out of order. Only accept outstanding IDs.
  Packet receive(QSet<quint32> &ids, int expected, int allow, quint32 &id) {
    auto len = Packet{readExact(4)}.num();
    require(len >= 5 && len <= 4 * 1024 * 1024);
    Packet reply{readExact(len)};
    int tag = quint8(reply.take(1)[0]);
    id = reply.num();
    require(ids.remove(id));
    if (tag == 101) {
      auto status = reply.num();
      if (status == quint32(allow))
        return {};
      if (status != 0)
        throw QString("SFTP %1 · %2").arg(status).arg(reply.text());
    }
    require(tag == expected);
    return reply;
  }
  Packet request(int type, QByteArray data, int expected = 101,
                 int allow = -1) {
    QSet<quint32> ids{submit(type, data)};
    quint32 id;
    return receive(ids, expected, allow, id);
  }

public:
  Sftp(J p, std::function<void()> c) : check(c) {
    auto host = s(p, "host"), port = s(p, "port"), key = s(p, "key");
    require(host.contains(QRegularExpression("\\A(?!-)[a-zA-Z0-9_.@:-]+\\z")) &&
                (port.isEmpty() || port.toUShort() > 0) &&
                !key.contains(QChar::Null),
            "Проверьте адрес и порт SSH");
    QStringList args = {"-T", "-s",
                        "-o", "BatchMode=yes",
                        "-o", "ConnectTimeout=10",
                        "-o", "ServerAliveInterval=10",
                        "-o", "ServerAliveCountMax=2"};
#ifdef TL_CHECK
    require(host == "runner@127.0.0.1" &&
                port == qEnvironmentVariable("TL_TEST_PORT") && !port.isEmpty(),
            "Только тестовый SSH");
    args << "-F" << qEnvironmentVariable("TL_TEST_CONFIG");
#endif
    if (!port.isEmpty())
      args << "-p" << port;
    if (!key.isEmpty())
      args << "-i" << key;
    args << "--" << host << "sftp";
    ssh.start("ssh", args);
    require(ssh.waitForStarted(), "Не удалось запустить OpenSSH");
    request(1, {}, 2);
  }
  ~Sftp() {
    ssh.closeWriteChannel();
    if (!ssh.waitForFinished(300))
      ssh.kill();
  }
  Info stat(QString p) {
    auto r = request(7, path(p), 105, 2);
    return r.bytes.isEmpty() ? Info{} : r.attrs();
  }
  QString real(QString p) {
    auto r = request(16, path(p), 104);
    require(r.num() == 1);
    auto t = r.text();
    require(t.startsWith('/'));
    return t;
  }
  QMap<QString, ListingEntry> list(QString p) {
    auto h = field(request(11, path(p), 102).string());
    QMap<QString, ListingEntry> names;
    while (true) {
      auto r = request(12, h, 104, 1);
      if (r.bytes.isEmpty())
        break;
      auto count = r.num();
      require(count > 0);
      while (count--) {
        auto n = r.text();
        r.string();
        auto a = r.attrs();
        if (n != "." && n != "..")
          names.insert(checked(n), {a.dir(), a.size, a.modified < 0 ? -1 : a.modified * 1000, -1, a.kind == "ссылка"});
      }
    }
    request(4, h);
    return names;
  }
  void remove(QString p, bool dir) { request(dir ? 15 : 13, path(p)); }
  void rename(QString a, QString b) { request(18, path(a) + path(b)); }
  void mkdir(QString p) { request(14, path(p) + word(4) + word(0700)); }
  void chmod(QString p, int mode) {
    request(9, path(p) + word(4) + word(mode));
  }
  QByteArray open(QString p, bool write, bool resume) {
    return field(request(3,
                         path(p) +
                             word(!write   ? 1
                                  : resume ? 2
                                           : 42) +
                             (!write ? word(0) : word(4) + word(0600)),
                         102)
                     .string());
  }
  void close(QByteArray h) { request(4, h); }
  static constexpr int block = 32768;
  QByteArray read(QByteArray h, qint64 pos, int n) {
    QByteArray out(n, Qt::Uninitialized);
    QMap<quint32, QPair<int, int>> ranges;
    QSet<quint32> ids;
    auto enqueue = [&](int start, int count) {
      auto off = pos + start;
      auto id = submit(5, h + word(off >> 32) + word(off) + word(count));
      ranges.insert(id, {start, count});
      ids.insert(id);
    };
    for (int i = 0; i < n; i += block)
      enqueue(i, qMin(n - i, block));
    while (!ids.isEmpty()) {
      quint32 id;
      auto b = receive(ids, 103, -1, id).string();
      auto [start, count] = ranges.take(id);
      require(!b.isEmpty() && b.size() <= count);
      std::memcpy(out.data() + start, b.constData(), b.size());
      if (b.size() < count)
        enqueue(start + b.size(), count - b.size());
    }
    return out;
  }
  void write(QByteArray h, qint64 pos, const QByteArray &data) {
    QSet<quint32> ids;
    for (int i = 0; i < data.size(); i += block) {
      auto off = pos + i;
      ids.insert(submit(6, h + word(off >> 32) + word(off) +
                               field(data.mid(i, block))));
    }
    quint32 id;
    while (!ids.isEmpty())
      receive(ids, 101, -1, id);
  }
};
class Storage {
public:
  Sftp *remote = nullptr;
  std::function<void()> check;
  Info stat(QString p) {
    check();
    if (remote)
      return remote->stat(p);
#ifndef Q_OS_WIN
    struct stat st{};
    if (::lstat(QFile::encodeName(p).constData(), &st)) {
      require(errno == ENOENT, "Не удалось проверить " + p);
      return {};
    }
#ifdef Q_OS_MACOS
    auto m = st.st_mtimespec, c = st.st_ctimespec;
#else
    auto m = st.st_mtim, c = st.st_ctim;
#endif
    auto ms = [](auto t) {
      return double(t.tv_sec) * 1000 + double(t.tv_nsec) / 1e6;
    };
    return describe(st.st_size, ms(m), st.st_mode, ms(c), double(st.st_ino));
#else
    QFileInfo f(p);
    if (!f.exists() && !f.isSymLink())
      return {};
    return describe(f.size(), f.lastModified().toMSecsSinceEpoch(),
                    f.isSymLink() || f.isJunction() ? 0120000
                    : f.isDir()                     ? 0040000
                    : f.isFile()                    ? 0100000
                                                    : 0,
                    f.metadataChangeTime().toMSecsSinceEpoch());
#endif
  }
  QString real(QString p) {
    if (!remote)
      p = QDir::fromNativeSeparators(p);
    if (remote ? !p.startsWith('/') : !QDir::isAbsolutePath(p)) {
      if (p == "~" || p.startsWith("~/"))
        p = p.mid(2);
      p = join(remote ? remote->real(".") : QDir::homePath(), p);
    }
    auto r = remote ? remote->real(p) : QFileInfo(p).canonicalFilePath();
    require(!r.isEmpty(), "Не найден путь " + p);
    return r;
  }
  QMap<QString, ListingEntry> list(QString p) {
    check();
    if (remote)
      return remote->list(p);
    QDir d(p);
    require(d.exists() && d.isReadable(), "Не удалось открыть " + p);
    QMap<QString, ListingEntry> out;
    for (auto &f : d.entryInfoList(QDir::AllEntries | QDir::Hidden |
                                       QDir::System | QDir::NoDotAndDotDot,
                                   QDir::NoSort)) {
      const auto birth = f.birthTime();
      out.insert(checked(f.fileName()), {f.isDir() && !f.isSymLink(), f.size(),
                                        f.lastModified().toMSecsSinceEpoch(),
                                        birth.isValid() ? birth.toMSecsSinceEpoch() : -1,
                                        f.isSymLink()});
    }
    return out;
  }
  void remove(QString p) {
    auto a = stat(p);
    if (!a)
      return;
    if (a.dir())
      for (auto n : list(p).keys())
        remove(join(p, n));
    if (remote)
      remote->remove(p, a.dir());
    else
      require(a.dir() ? QDir().rmdir(p) : QFile::remove(p),
              "Не удалось удалить " + p);
  }
  void rename(QString a, QString b) {
    if (remote)
      remote->rename(a, b);
    else
      require(QDir().rename(a, b), "Не удалось переименовать " + a);
  }
  void mkdir(QString p) {
    if (remote)
      remote->mkdir(p);
    else
      require(QDir().mkdir(p, QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                  QFileDevice::ExeOwner),
              "Не удалось создать " + p);
  }
  void chmod(QString p, bool x) {
    if (remote)
      remote->chmod(p, x ? 0700 : 0600);
    else
      require(QFile::setPermissions(p, QFileDevice::ReadOwner |
                                           QFileDevice::WriteOwner |
                                           (x ? QFileDevice::ExeOwner
                                              : QFileDevice::Permissions())),
              "Ошибка прав доступа " + p);
  }
};
struct Stream {
  Storage &io;
  QFile local;
  QByteArray h;
  Stream(Storage &store, QString p, bool write, qint64 offset)
      : io(store), local(p) {
    if (io.remote)
      h = io.remote->open(p, write, offset);
    else {
      auto flags = !write   ? QIODevice::OpenMode(QIODevice::ReadOnly)
                   : offset ? QIODevice::ReadWrite | QIODevice::ExistingOnly
                            : QIODevice::WriteOnly | QIODevice::NewOnly;
      require(
          local.open(flags, QFileDevice::ReadOwner | QFileDevice::WriteOwner) &&
              local.seek(offset),
          "Не удалось открыть " + p);
    }
  }
  QByteArray read(qint64 pos, int n) {
    if (io.remote)
      return io.remote->read(h, pos, n);
    auto b = local.read(n);
    require(!b.isEmpty(), "Ошибка чтения " + local.fileName());
    return b;
  }
  void write(qint64 pos, QByteArray b) {
    if (io.remote)
      io.remote->write(h, pos, b);
    else
      require(local.write(b) == b.size(), "Ошибка записи " + local.fileName());
  }
  void close() {
    if (io.remote)
      io.remote->close(h);
    else {
      if (local.isWritable())
        require(local.flush(), "Ошибка записи");
      local.close();
    }
  }
};
} // namespace files
