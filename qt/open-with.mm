#import <AppKit/AppKit.h>
#include "open-with.h"

void ui::applicationChoices(QMenu *menu, const QString &path) {
    auto workspace = NSWorkspace.sharedWorkspace;
    auto file = [NSURL fileURLWithPath:path.toNSString()];
    QFileIconProvider provider;
    QSet<QString> seen;
    auto launch = [path](QString app) {
        if (!app.isEmpty() && !QProcess::startDetached("/usr/bin/open", {"-a", app, path}))
            QMessageBox::warning(nullptr, "Проводник", "Не удалось запустить приложение.");
    };
    for (NSURL *url in [workspace URLsForApplicationsToOpenURL:file]) {
        auto app = QString::fromNSString(url.path);
        auto name = QFileInfo(app).completeBaseName();
        if (seen.contains(name))
            continue;
        seen.insert(name);
        menu->addAction(provider.icon(QFileInfo(app)), name.replace("&", "&&"), [=] { launch(app); });
    }
    menu->addSeparator();
    menu->addAction("Другое приложение…", [=] {
        launch(QFileDialog::getOpenFileName(menu->window(), "Выберите приложение", "/Applications",
                                            "Приложения (*.app)"));
    });
}
