#pragma once
#include "shell-highlight.h"
#include <cmath>
namespace ui {
inline QJsonArray palettes(QString key) {
    static const auto data = [] {
        QFile file(":/themes.json");
        file.open(QFile::ReadOnly);
        return QJsonDocument::fromJson(file.readAll()).object();
    }();
    return data[key].toArray();
}
inline QJsonObject theme(QString section, QString id) {
    auto entries = palettes(section);
    for (auto v : entries)
        if (v.toObject().value("id") == id)
            return v.toObject();
    return entries.first().toObject();
}
inline QString displayed(QString value) {
    QColor base(value);
    if (!base.isValid())
        return "#80c5ff";
    auto linear = [](int n) {
        return n <= 10 ? n / 3294.6 : std::pow((n / 255. + .055) / 1.055, 2.4);
    };
    for (int i = 0; i <= 100; ++i) {
        auto mix = [i](int n) { return n + qRound((255 - n) * i / 100.); };
        int r = mix(base.red()), g = mix(base.green()), b = mix(base.blue());
        if (.2126 * linear(r) + .7152 * linear(g) + .0722 * linear(b) >= .39)
            return QColor(r, g, b).name();
    }
    return "#ffffff";
}
inline QString accent = "#80c5ff";
inline QString syntax = "default";
inline QStringList colors(QString key, QString id, QString field) {
    auto list = theme(key, id)[field].toString().split(' ');
    for (auto &v : list)
        v.prepend('#');
    return list;
}
inline QComboBox *themeBox(QString section, QString selected) {
    auto box = new QComboBox;
    for (auto v : palettes(section)) {
        auto t = v.toObject();
        box->addItem(t["name"].toString(), t["id"].toString());
    }
    box->setCurrentIndex(qMax(0, box->findData(selected)));
    return box;
}
inline QString sheet(QString base) {
    auto blend = [](QColor a, QColor b, int percent) {
        auto mix = [&](int x, int y) { return x + (y - x) * percent / 100; };
        return QColor(mix(a.red(), b.red()), mix(a.green(), b.green()), mix(a.blue(), b.blue()))
            .name();
    };
    auto soft = blend("#15191f", QColor(accent), 19);
    for (auto token : {"#263849", "#28394a", "#28435f", "#32475a"})
        base.replace(token, soft);
    for (auto token : {"#315678", "#375576"})
        base.replace(token, blend("#15191f", QColor(accent), 36));
    base.replace("#b4dcff", blend(QColor(accent), "#ffffff", 22));
    for (auto token : {"#97d1ff", "#91caff", "#88c7ff", "#9dd4ff"})
        base.replace(token, accent);
    return base + QString("\nQFrame#code,QPlainTextEdit#shell {background:%1;color:%2;}")
                      .arg(ink[0], ink[1]);
}
} // namespace ui
