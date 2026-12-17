#pragma once
#include "preferences.h"
#include <leveldb/db.h>

namespace ui::electron {
inline Obj readJson(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        throw file.errorString() + " · " + path;
    auto doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        throw "Не удалось прочитать " + path;
    return doc.object();
}
inline void writeJson(const QString &path, const Obj &value) {
    QSaveFile file(path);
    auto data = QJsonDocument(value).toJson(QJsonDocument::Compact);
    if (!file.open(QIODevice::WriteOnly) ||
        !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) ||
        file.write(data) != data.size() || !file.commit())
        throw "Не удалось сохранить " + path;
}
inline QString decode(QByteArrayView data) {
    if (data.isEmpty())
        return {};
    if (data.front() == 1)
        return QString::fromLatin1(data.sliced(1));
    if (data.front() != 0 || data.size() % 2 == 0)
        return {};
    QString value;
    for (qsizetype i = 1; i < data.size(); i += 2)
        value += QChar(qFromLittleEndian<quint16>(data.data() + i));
    return value;
}
inline Obj localStorage(const QString &source) {
    QDir src(source + "/Local Storage/leveldb");
    if (!src.exists("CURRENT"))
        return {};
    // LevelDB may replay its WAL and compact tables on open. Only open a private copy.
    QTemporaryDir snapshot;
    if (!snapshot.isValid())
        throw QString("Не удалось создать копию настроек Electron.");
    for (const auto &file : src.entryInfoList(QDir::Files | QDir::NoSymLinks)) {
        auto n = file.fileName();
        if (n != "CURRENT" && !n.startsWith("MANIFEST-") && !n.endsWith(".log") &&
            !n.endsWith(".ldb") && !n.endsWith(".sst"))
            continue;
        if (!QFile::copy(file.filePath(), snapshot.filePath(n)))
            throw QString("Закройте Electron и повторите перенос настроек.");
    }
    leveldb::DB *raw = nullptr;
    leveldb::Options options;
    options.paranoid_checks = true;
    auto status = leveldb::DB::Open(options, snapshot.path().toStdString(), &raw);
    if (!status.ok())
        throw QString("Не удалось открыть копию настроек Electron. Закройте старое приложение.");
    std::unique_ptr<leveldb::DB> database(raw);
    std::unique_ptr<leveldb::Iterator> it(database->NewIterator({}));
    Obj values;
    const std::string prefix("_file://\0", 9);
    for (it->Seek(prefix); it->Valid() && it->key().starts_with(prefix); it->Next()) {
        auto key = it->key(), data = it->value();
        key.remove_prefix(prefix.size());
        values[decode({key.data(), qsizetype(key.size())})] =
            decode({data.data(), qsizetype(data.size())});
    }
    if (!it->status().ok())
        throw QString("Не удалось прочитать настройки Electron.");
    return values;
}
inline QString shortcut(QString text) {
    if (text.isEmpty())
        return {};
    auto parts = text.split('+');
    auto code = parts.takeLast();
    static const QHash<QString, QString> names{
        {"Comma", ","}, {"Period", "."}, {"Slash", "/"}, {"Backslash", "\\"},
        {"Backquote", "`"}, {"BracketLeft", "["}, {"BracketRight", "]"}, {"Minus", "-"},
        {"Equal", "="}, {"Semicolon", ";"}, {"Quote", "'"}, {"Enter", "Return"},
        {"Escape", "Esc"}, {"PageUp", "PgUp"}, {"PageDown", "PgDown"}};
    code.remove(QRegularExpression("^(Key|Digit|Arrow)"));
    for (auto &part : parts) {
#ifdef Q_OS_MACOS
        if (part == "Meta") part = "Ctrl";
        else if (part == "Control") part = "Meta";
#else
        if (part == "Control") part = "Ctrl";
#endif
    }
    parts << names.value(code, code);
    return QKeySequence::fromString(parts.join('+')).toString();
}
inline Obj settings(const Obj &values, Obj profile) {
    auto parse = [&](QString key) {
        return QJsonDocument::fromJson(str(values, key).toUtf8());
    };
    profile["checkOnStartup"] = values["checkOnStartup"] != "off";
    profile["active"] = values["activeProjectId"];
    profile["accent"] = values["appAccent"];
    profile["commandSyntaxTheme"] = values["commandSyntaxTheme"];
    profile["hideSide"] = values["sidebar:projects:collapsed"] == "true";
    profile["legacyWidth"] = str(values, "sidebar:projects").toInt();
    for (auto v : parse("collapsedGroups").array()) {
        auto key = v.toString();
        if (key.startsWith("projects:") || key.startsWith("cards:"))
            profile["fold-" + key.section(':', 1)] = true;
    }
    auto projects = profile["projects"].toArray();
    for (int i = 0; i < projects.size(); ++i) {
        auto p = projects.at(i).toObject();
        auto id = str(p, "id");
        for (auto key : {"password", "secret", "auto", "credentialId", "useSudo"})
            p.remove(key);
        p["autoConnect"] = false;
        auto panel = "sidebar:commands:" + id;
        p["qtHideGroups"] = values[panel + ":collapsed"] == "true";
        p["legacyWidth"] = str(values, panel).toInt();
        Arr tabs;
        for (QJsonValue row : parse("terminalTabs:" + id).array()) {
            if (!row["name"].isString())
                continue;
            if (row["active"].toBool())
                p["qtIndex"] = tabs.size();
            tabs.append(Obj{{"name", row["name"]}, {"number", row["number"].toInt(int(tabs.size()) + 1)},
                            {"local", row["local"].toBool()}});
        }
        if (!tabs.isEmpty())
            p["qtTabs"] = tabs;
        auto layout = parse("workspace:" + id).object();
        if (p["rememberLayout"].toBool() && !layout.isEmpty()) {
            auto mode = str(layout, "terminalMode");
            p["qtMode"] = mode == "collapsed" ? "small" : mode == "expanded" ? "full" : "";
            p["qtHeight"] = qBound(130, layout["height"].toInt(260), 10000);
            p["qtGroup"] = layout["commandGroup"];
            p["qtExploring"] = layout["exploring"].toBool();
            auto panels = layout["panels"].toArray();
            if (!str(p, "host").isEmpty() && panels.isEmpty())
                panels.append(Obj{{"local", false}, {"folder", p["folder"]}});
            p["qtExplorer"] = Obj{{"two", layout["mode"] == 2}, {"panels", panels},
                                 {"ratio", layout["explorerSplit"]}};
        }
        projects[i] = p;
    }
    profile["projects"] = projects;
    auto shortcuts = parse("appShortcuts").object();
    Obj keys;
    QSet<QString> assigned;
    for (auto a : actionsFor(projects)) {
        if (!shortcuts.contains(a.id))
            continue;
        auto key = shortcut(str(shortcuts, a.id));
        if (!key.isEmpty() && !assigned.contains(key)) {
            keys[a.id] = key;
            assigned.insert(key);
        } else if (str(shortcuts, a.id).isEmpty())
            keys[a.id] = "";
    }
    for (auto a : actionsFor(projects))
        if (!keys.contains(a.id) && assigned.contains(a.initial))
            keys[a.id] = "";
    profile["shortcuts"] = keys;
    return profile;
}
inline Obj merge(Obj qt, const Obj &old) {
    if (qt.isEmpty())
        return old;
    // Existing Qt projects, credentials, commands and shortcuts take precedence.
    auto appendMissing = [](Arr dest, Arr src, bool groups) {
        auto key = [=](Obj o) { return groups ? groupId(o) : str(o, "id"); };
        QSet<QString> seen;
        for (auto v : dest)
            seen.insert(key(v.toObject()));
        for (auto v : src) {
            auto id = key(v.toObject());
            if (!id.isEmpty() && !seen.contains(id)) {
                dest.append(v);
                seen.insert(id);
            }
        }
        return dest;
    };
    auto groups = qt["groups"].toObject();
    auto projects = qt["projects"].toArray();
    for (int i = 0; i < projects.size(); ++i) {
        auto p = projects.at(i).toObject();
        for (QJsonValue v : old["projects"].toArray()) {
            auto incoming = v.toObject();
            if (str(p, "id") != str(incoming, "id"))
                continue;
            bool same = true;
            for (auto field : {"host", "port", "key", "folder"})
                same &= p.value(field).toVariant().toString() == incoming.value(field).toVariant().toString();
            if (!same)
                break;
            for (auto field : {"terminalTheme", "qtTabs", "qtIndex", "qtHeight", "qtGroup",
                               "qtMode", "qtExploring", "qtExplorer", "qtHideGroups", "legacyWidth"})
                if (!p.contains(field) && incoming.contains(field))
                    p[field] = incoming[field];
            projects[i] = p;
            break;
        }
    }
    qt["projects"] = projects;
    for (auto k : {"projects", "cards"}) {
        qt[k] = appendMissing(qt[k].toArray(), old[k].toArray(), false);
        groups[k] = appendMissing(groups[k].toArray(), old["groups"][k].toArray(), true);
    }
    qt["groups"] = groups;
    auto keys = qt["shortcuts"].toObject();
    auto incoming = old["shortcuts"].toObject();
    for (auto it = incoming.begin(); it != incoming.end(); ++it) {
        if (keys.contains(it.key()))
            continue;
        bool used = false;
        for (auto value : keys)
            used |= value == it.value();
        if (!used || it.value().toString().isEmpty())
            keys[it.key()] = it.value();
    }
    qt["shortcuts"] = keys;
    for (auto it = old.begin(); it != old.end(); ++it)
        if (!qt.contains(it.key()) && !(it.key() == "legacyWidth" && qt.contains("outer")))
            qt[it.key()] = it.value();
    return qt;
}

inline int migrate(const QString &source, const QString &target) {
    QLockFile lock(target + "/transfers.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock())
        throw QString("Закройте другое окно Qt и повторите перенос.");
    auto profile = target + "/projects.json";
    Obj previous = QFile::exists(profile) ? readJson(profile) : Obj{};
    if (previous.value("electronImported").toBool())
        return 0;
    if (QFile::exists(profile) && (previous.value("projects").toArray().isEmpty() ||
                                   !previous.value("cards").isArray()))
        throw QString("Проверьте существующий профиль Qt перед переносом.");
    auto data = readJson(source + "/projects.json");
    if (data["projects"].toArray().isEmpty() || !data["cards"].isArray())
        throw QString("Не удалось прочитать проекты Electron.");
    auto result = merge(previous, settings(localStorage(source), data));
    result["electronImported"] = true;
    auto queueFile = target + "/queue.json";
    auto oldQueue = source + "/queue.json";
    Obj queue = QFile::exists(queueFile) ? readJson(queueFile) : Obj{};
    Obj legacy = QFile::exists(oldQueue) ? readJson(oldQueue) : Obj{};
    auto order = queue.value("order").toVariant().toStringList();
    QDir from(source + "/transfers"), dest(target + "/transfers");
    if (!dest.mkpath(".") || QFileInfo(dest.path()).isSymLink())
        throw QString("Невозможно открыть папку очереди Qt.");
    auto ids = legacy.value("order").toVariant().toStringList();
    for (auto n : from.entryList({"*.json"}, QDir::Files | QDir::NoSymLinks))
        ids << n.chopped(5);
    ids.removeDuplicates();
    // Validate all records before publishing any job. Never open source or destination files here.
    QMap<QString, Obj> jobs;
    for (auto id : ids) {
        if (QUuid(id).isNull() || QUuid(id).toString(QUuid::WithoutBraces) != id)
            throw QString("Некорректный идентификатор передачи Electron.");
        auto file = id + ".json";
        if (!from.exists(file) || dest.exists(file))
            continue;
        auto record = readJson(from.filePath(file));
        auto name = str(record, "name");
        if (record["job"] != id || record["version"] != 1 || !record["fromLocal"].isBool() ||
            !record["toLocal"].isBool() || name.isEmpty() || name == "." || name == ".." ||
            name.contains('/') || str(record, "source").isEmpty() || str(record, "folder").isEmpty() ||
            record.value("endpoint")["id"].toString().isEmpty() || QFileInfo(from.filePath(file)).isSymLink())
            throw "Повреждена запись передачи " + file;
        jobs[file] = record;
        order << id;
    }
    if (!QFile::exists(queueFile))
        queue = legacy;
    order.removeDuplicates();
    queue["order"] = Arr::fromStringList(order);
    if (!previous.isEmpty() && !QFile::exists(profile + ".before-electron"))
        writeJson(profile + ".before-electron", previous);
    if (!jobs.isEmpty() || !legacy.isEmpty())
        writeJson(queueFile, queue);
    for (auto it = jobs.begin(); it != jobs.end(); ++it)
        writeJson(dest.filePath(it.key()), it.value());
    writeJson(profile, result);
    return jobs.size();
}
} // namespace ui::electron
