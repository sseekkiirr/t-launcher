#pragma once
#include "widgets.h"

namespace ui {
inline Obj readProfile(const QString &path) {
    Obj db;
    Arr projects, cards;
    QFile f(path);
    if (f.open(QFile::ReadOnly)) {
        db = QJsonDocument::fromJson(f.readAll()).object();
        projects = db["projects"].toArray();
        cards = db["cards"].toArray();
        for (int i = 0; i < cards.size(); ++i) {
            auto card = cards.at(i).toObject();
            card.remove("validateSudo");
            cards[i] = card;
        }
        if (projects.isEmpty() || !db["cards"].isArray())
            throw std::runtime_error("Invalid projects.json");
        for (int i = 0; i < projects.size(); ++i) {
            auto p = projects.at(i).toObject();
            p.remove("secret");
            p.remove("password");
            p.remove("auto");
            p.remove("useSudo");
            projects[i] = p;
        }
    } else if (f.exists())
        throw std::runtime_error("Cannot read projects.json");
    else {
        projects.append(Obj{{"id", "mac"}, {"name", "Мой компьютер"}, {"folder", "~"}});
        auto add = [&](QString title, QString desc, QString code, QString glyph, bool local) {
            cards.append(Obj{{"id", id()},
                             {"name", title},
                             {"desc", desc},
                             {"code", code},
                             {"icon", glyph},
                             {"pid", local ? "mac" : ""}});
        };
        add("Текущая папка", "Показать полный путь", "pwd", "Folder", true);
#ifdef Q_OS_WIN
        add("Содержимое папки", "Включая скрытые файлы", "Get-ChildItem -Force", "Files", true);
        add("Свободное место", "Проверить место на диске", "Get-PSDrive -PSProvider FileSystem",
            "HardDrive", true);
#else
        add("Содержимое папки", "Включая скрытые файлы", "ls -lah", "Files", true);
        add("Свободное место", "Проверить место на диске", "df -h .", "HardDrive", false);
        add("Система", "Узнать версию ядра", "uname -a", "Monitor", false);
#endif
    }
    auto groups = db["groups"].toObject();
    for (QString kind : {"projects", "cards"}) {
        auto list = groups[kind].toArray();
        for (auto item : kind == "projects" ? projects : cards) {
            auto g = item.toObject();
            QString key = groupId(g);
            if (key.isEmpty())
                continue;
            bool exists = false;
            for (auto other : list)
                if (groupId(other.toObject()) == key)
                    exists = true;
            if (!exists)
                list.append(Obj{{"group", g["group"]},
                                {"groupId", key},
                                {"pid", g["pid"]},
                                {"groupColor", g["groupColor"]}});
        }
        groups[kind] = list;
    }
    db["groups"] = groups;
    db["projects"] = projects;
    db["cards"] = cards;
    return db;
}

inline bool writeProfile(const QString &path, const Obj &db) {
    QSaveFile out(path);
    const auto bytes = QJsonDocument(db).toJson();
    return out.open(QFile::WriteOnly) && out.write(bytes) == bytes.size() && out.commit();
}
} // namespace ui
