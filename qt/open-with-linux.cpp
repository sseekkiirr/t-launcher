#include <gio/gio.h>
#include "open-with.h"

void ui::applicationChoices(QMenu *menu, const QString &path) {
    auto mime = QMimeDatabase().mimeTypeForFile(path).name().toUtf8();
    auto apps = g_app_info_get_all_for_type(mime.constData());
    for (auto node = apps; node; node = node->next) {
        auto app = G_APP_INFO(node->data);
        if (!g_app_info_should_show(app))
            continue;
        auto icon = g_app_info_get_icon(app);
        QIcon symbol;
        if (icon && G_IS_THEMED_ICON(icon))
            symbol = QIcon::fromTheme(g_themed_icon_get_names(G_THEMED_ICON(icon))[0]);
        auto name = QString::fromUtf8(g_app_info_get_display_name(app)).replace("&", "&&");
        auto ref = QSharedPointer<GAppInfo>(G_APP_INFO(g_object_ref(app)), g_object_unref);
        menu->addAction(symbol, name, [ref, path] {
            auto file = g_file_new_for_path(QFile::encodeName(path).constData());
            GList files{file, nullptr, nullptr};
            bool ok = g_app_info_launch(ref.data(), &files, nullptr, nullptr);
            g_object_unref(file);
            if (!ok)
                QMessageBox::warning(nullptr, "Проводник", "Не удалось открыть файл.");
        });
    }
    g_list_free_full(apps, g_object_unref);
    menu->addSeparator();
    menu->addAction("Другое приложение…", [=] {
        auto app = QFileDialog::getOpenFileName(menu, "Выберите приложение", "/usr/bin");
        if (!app.isEmpty() && !QProcess::startDetached(app, {path}))
            QMessageBox::warning(menu, "Проводник", "Не удалось запустить приложение.");
    });
}
