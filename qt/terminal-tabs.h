#pragma once
#include "widgets.h"

namespace ui::session {
inline void removeTerminal(QStackedWidget *page) {
    auto terminal = page->currentWidget();
    page->removeWidget(terminal);
    terminal->deleteLater();
}

inline QString tabPrefix(bool remote, QVariant local) {
    return !local.isValid() ? "Вкладка " : remote && !local.toBool() ? "SSH " : "Терминал ";
}
inline int nextNumber(QTabWidget *tabs) {
    QSet<int> used;
    for (int i = 0; i < tabs->count(); ++i)
        used.insert(tabs->widget(i)->property("tabNumber").toInt());
    int n = 1;
    while (used.contains(n))
        ++n;
    return n;
}
inline QString automaticName(QTabWidget *tabs, QWidget *page) {
    return tabPrefix(tabs->property("remote").toBool(), page->property("local")) +
           QString::number(page->property("tabNumber").toInt());
}
inline void setTabName(QTabWidget *tabs, int index, QString name) {
    auto page = tabs->widget(index);
    if (!page)
        return;
    name = name.trimmed();
    page->setProperty("customName", name);
    tabs->setTabText(index, name.isEmpty() ? automaticName(tabs, page) : name);
}
inline void normalizeSingleTab(QTabWidget *tabs) {
    if (tabs->count() == 1) {
        auto page = tabs->widget(0);
        page->setProperty("tabNumber", 1);
        setTabName(tabs, 0, page->property("customName").toString());
    }
}

inline Arr saveTabs(QTabWidget *t) {
    Arr rows;
    for (int i = 0; i < t->count(); ++i) {
        auto page = t->widget(i);
        Obj tab{{"name", page->property("customName").toString()},
                {"number", page->property("tabNumber").toInt()}};
        auto local = page->property("local");
        if (local.isValid())
            tab["local"] = local.toBool();
        rows.append(tab);
    }
    return rows;
}

struct SavedTab {
    QString name;
    QVariant local;
    int number;
};
inline QList<SavedTab> restoreTabs(const Obj &p) {
    const bool remote = !str(p, "host").isEmpty();
    QList<SavedTab> rows;
    QSet<int> reserved;
    for (auto v : p["qtTabs"].toArray()) {
        auto tab = v.toObject();
        QVariant local;
        if (tab["local"].isBool())
            local = tab["local"].toBool();
        else if (!remote)
            local = false;
        QString name = v.isString() ? v.toString() : str(tab, "name");
        int number = tab["number"].toInt();
        // Older Qt profiles stored only the displayed title. Never infer the host from it.
        if (number <= 0 && local.isValid()) {
            auto prefix = tabPrefix(remote, local);
            int suffix = name.mid(prefix.size()).toInt();
            if (suffix > 0 && name == prefix + QString::number(suffix)) {
                number = suffix;
                name.clear();
            }
        }
        if (number <= 0 || reserved.contains(number))
            number = 0;
        else
            reserved.insert(number);
        rows.append({name, local, number});
    }
    // Reserve known numbers before filling gaps left by legacy custom names or duplicates.
    int available = 1;
    for (auto &row : rows) {
        if (!row.number) {
            while (reserved.contains(available))
                ++available;
            row.number = available++;
        }
    }
    return rows;
}

// Prefer a connecting session, then a live one, then an idle SSH tab.
inline int sshTarget(QTabWidget *tabs) {
    int best = -1, priority = 0;
    for (int i = 0; tabs && i < tabs->count(); ++i) {
        auto page = static_cast<QStackedWidget *>(tabs->widget(i));
        auto local = page->property("local");
        if (!local.isValid() || local.toBool())
            continue;
        auto term = dynamic_cast<Terminal *>(page->currentWidget());
        int rank = term && !term->property("closed").toBool()
                       ? (term->connected.isValid() ? 3 : 4)
                       : (page->property("pending").toBool() ? 2 : 1);
        if (rank > priority || (rank == priority && i == tabs->currentIndex())) {
            best = i;
            priority = rank;
        }
    }
    return best;
}
inline int autoTarget(QTabWidget *tabs) {
    if (!tabs->currentWidget() || !tabs->currentWidget()->property("local").isValid())
        return -1;
    // An all-local project needs a separate SSH tab. Never reuse an ambiguous legacy tab.
    int target = -1;
    bool onlyLocal = true;
    for (int i = 0; i < tabs->count(); ++i) {
        auto page = static_cast<QStackedWidget *>(tabs->widget(i));
        auto local = page->property("local");
        onlyLocal &= local.toBool();
        if (!local.isValid() || local.toBool())
            continue;
        if (page->property("pending").toBool() ||
            (page->count() > 1 && !page->currentWidget()->property("closed").toBool()))
            return -1;
        if (target < 0 || i == tabs->currentIndex())
            target = i;
    }
    return onlyLocal ? tabs->count() : target;
}
} // namespace ui::session
