#pragma once
#include "storage.h"
namespace files {
inline QString uuid() {
  return QUuid::createUuid().toString(QUuid::WithoutBraces);
}
struct Tree {
  QList<QString> dirs;
  QMap<QString, Info> files;
  void scan(Storage &src, QString root, QString rel = {}) {
    auto p = join(root, rel);
    auto a = src.stat(p);
    require(a, "Файл отсутствует: " + p);
    if (a.dir()) {
      dirs << rel;
      for (auto n : src.list(p).keys())
        scan(src, root, join(rel, n));
    } else {
      require(a.file(), "Ссылки и специальные файлы не поддерживаются: " + p);
      files.insert(rel, a);
    }
  }
  A children() const {
    A out;
    for (auto it = files.begin(); it != files.end(); ++it)
      out.append(
          J{{"path", it.key()}, {"size", it->size}, {"state", "pending"}});
    return out;
  }
};
struct Item {
  QString dest;
  Info old;
  QString rel, key, tmp;
  Info info;
  qint64 offset = 0;
};
struct Copy {
  Storage src, dst;
  QString source, folder, name, cache;
  J offsets;
  std::function<bool(QString, QString, Info)> ask;
  std::function<void(J)> report;
  std::function<void()> commit;
  QSet<QString> included;
  void run(const Tree &tree, A children) {
    QString target = join(folder, name);
    QList<Item> plan, dirs;
    QSet<QString> blocked, fresh;
    for (auto rel : tree.dirs) {
      if (!rel.isEmpty() && blocked.contains(parent(rel))) {
        blocked.insert(rel);
        continue;
      }
      auto dest = join(target, rel);
      auto old = !rel.isEmpty() && fresh.contains(parent(rel)) ? Info{}
                                                               : dst.stat(dest);
      if (old.dir())
        continue;
      if (old && !ask(dest, "папка", old)) {
        blocked.insert(rel);
        continue;
      }
      fresh.insert(rel);
      dirs.append(Item{dest, old});
    }
    bool held = false;
    for (auto value : children) {
      auto c = value.toObject();
      held |= c["state"] == "paused";
      if (c["state"] != "pending")
        continue;
      auto rel = s(c, "path");
      require(tree.files.contains(rel), "Исходный файл отсутствует: " + rel);
      if (blocked.contains(parent(rel)))
        continue;
      auto info = tree.files.value(rel);
      auto dest = join(target, rel);
      auto old = fresh.contains(parent(rel)) ? Info{} : dst.stat(dest);
      if (old && !ask(dest, "файл", old))
        continue;
      auto key = QString::fromLatin1(
          QCryptographicHash::hash(json({rel, info.stamp}),
                                   QCryptographicHash::Sha256)
              .toHex());
      plan.append(Item{dest, old, rel, key, join(cache, key), info});
      included.insert(rel);
    }
    // Resolve all conflicts before opening any file for transfer.
    auto prior = dst.stat(cache);
    if (!prior)
      dst.mkdir(cache);
    else
      require(prior.dir(), "Недопустимый каталог временных данных");
    qint64 total = 0, done = 0;
    for (auto &item : plan) {
      auto a = dst.stat(item.tmp);
      auto saved = offsets[item.key].toInteger();
      if (a.file() && saved > 0 && a.size >= saved && a.size <= item.info.size)
        item.offset = saved;
      else if (a) {
        require(a.file(), "Некорректная временная копия");
        dst.remove(item.tmp);
      }
      total += item.info.size;
      done += item.offset;
    }
    QElapsedTimer timer;
    timer.start();
    for (auto &item : plan) {
      src.check();
      auto publish = [&] {
        report(J{
            {"file", join(name, item.rel)}, {"done", done}, {"total", total}});
        timer.restart();
      };
      publish();
      auto input = join(source, item.rel);
      Stream in(src, input, false, item.offset),
          out(dst, item.tmp, true, item.offset);
      while (item.offset < item.info.size) {
        src.check();
        auto b = in.read(
            item.offset,
            int(qMin<qint64>(8 * Sftp::block, item.info.size - item.offset)));
        out.write(item.offset, b);
        item.offset += b.size();
        done += b.size();
        offsets[item.key] = item.offset;
        if (done == b.size() || timer.elapsed() >= 120 || done == total)
          publish();
      }
      in.close();
      out.close();
      require(src.stat(input).stamp == item.info.stamp,
              "Исходный файл изменился: " + input);
      auto tmp = dst.stat(item.tmp);
      require(tmp.file() && tmp.size == item.info.size,
              "Неверный размер копии: " + input);
      dst.chmod(item.tmp, item.info.mode & 0100);
    }
    src.check();
    commit();
    dirs.append(plan);
    for (auto &item : dirs) {
      auto dest = item.dest;
      auto backup = join(folder, ".t-launcher-backup-" + uuid());
      require(dst.stat(dest).stamp == item.old.stamp,
              "Объект изменился: " + dest);
      if (item.old)
        dst.rename(dest, backup);
      try {
        if (item.tmp.isEmpty())
          dst.mkdir(dest);
        else
          dst.rename(item.tmp, dest);
      } catch (...) {
        if (item.old)
          dst.rename(backup, dest);
        throw;
      }
      if (item.old)
        dst.remove(backup);
    }
    if (!held)
      dst.remove(cache);
  }
};
} // namespace files
