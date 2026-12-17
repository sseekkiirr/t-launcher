#pragma once
#include "storage.h"

namespace ui {
inline int migrationCheck() {
    QTemporaryDir old, target;
    if (!old.isValid() || !target.isValid())
        return 1;
    auto dir = old.filePath("Local Storage/leveldb");
    QDir().mkpath(dir);
    leveldb::Options options;
    options.create_if_missing = true;
    leveldb::DB *raw = nullptr;
    if (!leveldb::DB::Open(options, dir.toStdString(), &raw).ok())
        return 2;
    std::unique_ptr<leveldb::DB> db(raw);
    auto put = [&](QString key, QString value, bool wide = false) {
        QByteArray bytes(1, wide ? 0 : 1);
        if (wide) {
            for (auto ch : value) {
                bytes.append(char(ch.unicode() & 255));
                bytes.append(char(ch.unicode() >> 8));
            }
        } else
            bytes += value.toLatin1();
        if (!db->Put({}, std::string("_file://\0\1", 10) + key.toStdString(), bytes.toStdString()).ok())
            throw QString("LevelDB write");
    };
    put("activeProjectId", "p");
    put("appAccent", "#123456");
    put("checkOnStartup", "off");
    put("commandSyntaxTheme", "forest");
    put("appShortcuts", R"({"newTab":"F8","project:p":"Shift+F6","closeTab":""})");
    put("collapsedGroups", R"(["cards:alpha"])");
    put("sidebar:commands:p", "290");
    put("sidebar:projects:collapsed", "true");
    put("workspace:p", R"({"terminalMode":"collapsed","height":312,"commandGroup":"alpha",
        "mode":2,"exploring":true,"explorerSplit":0.65,"panels":[{"folder":"/tmp"}]})");
    put("terminalTabs:p", R"([{"name":"Сборка","active":true,"number":3}])", true);
    db->CompactRange(nullptr, nullptr);
    db.reset();
    Obj project{{"id", "p"}, {"name", "Test"}, {"rememberLayout", true}, {"secret", "test"},
                {"autoConnect", true}, {"useSudo", true}};
    electron::writeJson(old.filePath("projects.json"), {{"projects", Arr{project}}, {"cards", Arr{}}});
    auto job = id();
    auto source = old.filePath("source.txt"), folder = old.filePath("dest");
    auto cache = folder + "/.t-launcher-" + job;
    QDir().mkpath(cache);
    QDir().mkpath(old.filePath("transfers"));
    QFile src(source);
    if (!src.open(QIODevice::WriteOnly) || src.write("hello world") != 11)
        return 3;
    src.close();
    auto stamp = files::Storage{nullptr, [] {}}.stat(source).stamp;
    auto key = QString::fromLatin1(QCryptographicHash::hash(
        files::json({"", stamp}), QCryptographicHash::Sha256).toHex());
    QFile part(cache + "/" + key);
    if (!part.open(QIODevice::WriteOnly) || part.write("hello") != 5)
        return 4;
    part.close();
    Obj record{{"job", job}, {"version", 1}, {"endpoint", Obj{{"id","p"},{"name","Test"}}},
               {"fromLocal", true}, {"toLocal", true}, {"source", source}, {"folder", folder},
               {"name", "source.txt"}, {"offsets", Obj{{key, 5}}}, {"started", true},
               {"progress", Obj{{"done", 5}, {"total", 11}}}};
    auto jobFile = "transfers/" + job + ".json";
    electron::writeJson(old.filePath(jobFile), record);
    electron::writeJson(old.filePath("queue.json"), {{"limit", 3}, {"order", Arr{job}}});
    if (electron::migrate(old.path(), target.path()) != 1 ||
        electron::migrate(old.path(), target.path()) != 0 ||
        electron::readJson(target.filePath(jobFile)) != record ||
        electron::readJson(old.filePath(jobFile)) != record)
        return 5;
    const auto data = electron::readJson(target.filePath("projects.json"));
    if (electron::readJson(target.filePath("queue.json")).value("limit") != 3)
        return 11;
    auto p = data["projects"].toArray().first().toObject();
    if (p.contains("secret") || p.contains("useSudo") || p["autoConnect"].toBool() ||
        p["qtTabs"].toArray().first()["name"] != "Сборка" || p["qtMode"] != "small" ||
        p["legacyWidth"] != 290 || !p.value("qtExplorer")["two"].toBool() ||
        data["shortcuts"]["newTab"] != "F8" || data["shortcuts"]["project:p"] != "Shift+F6" ||
        !data["hideSide"].toBool() || data["checkOnStartup"].toBool() ||
        !data["fold-alpha"].toBool() || data["accent"] != "#123456")
        return 6;
    Obj existing{{"id", "p"}, {"name", "Qt"}, {"terminalTheme", "ember"}};
    auto combined = electron::merge({{"projects", Arr{existing}}, {"accent", "#654321"}}, data);
    auto kept = combined["projects"].toArray().first().toObject();
    if (combined["projects"].toArray().size() != 1 || kept["name"] != "Qt" ||
        kept["terminalTheme"] != "ember" || kept["qtTabs"] != p["qtTabs"] ||
        combined["accent"] != "#654321")
        return 12;
    QWidget owner;
    FileBridge worker(&owner, target.path());
    QString phase;
    int firstOffset = -1;
    worker.update = [&](QString event, Obj msg) {
        if (event != "transfer-progress")
            return;
        phase = str(msg, "phase");
        if (phase == "copying" && firstOffset == -1)
            firstOffset = msg["done"].toInt();
    };
    auto wait = [&](QString expected) {
        QElapsedTimer clock;
        clock.start();
        while (phase != expected && clock.elapsed() < 5000) {
            QApplication::processEvents();
            QThread::msleep(10);
        }
        return phase == expected;
    };
    worker.sync(data["projects"].toArray());
    if (!wait("paused") || QFile::exists(folder + "/source.txt"))
        return 7;
    worker.call("configureQueue", {"run"});
    bool done = wait("complete");
    worker.shutdown();
    QFile result(folder + "/source.txt");
    return done && firstOffset == 5 && result.open(QIODevice::ReadOnly) &&
           result.readAll() == "hello world" ? 0 : 8;
}
} // namespace ui
