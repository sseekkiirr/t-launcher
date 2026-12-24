#include "open-with.h"
#include <windows.h>
#include <shlobj.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;
void ui::applicationChoices(QMenu *menu, const QString &path) {
    auto native = QDir::toNativeSeparators(path).toStdWString();
    auto ext = L"." + QFileInfo(path).suffix().toStdWString();
    ComPtr<IEnumAssocHandlers> apps;
    if (SUCCEEDED(SHAssocEnumHandlers(ext.c_str(), ASSOC_FILTER_RECOMMENDED, &apps))) {
        ComPtr<IAssocHandler> app;
        ULONG fetched = 0;
        while (apps->Next(1, app.ReleaseAndGetAddressOf(), &fetched) == S_OK) {
            PWSTR title = nullptr, exe = nullptr;
            if (FAILED(app->GetUIName(&title)))
                continue;
            auto name = QString::fromWCharArray(title).replace("&", "&&");
            CoTaskMemFree(title);
            QIcon icon;
            if (SUCCEEDED(app->GetName(&exe))) {
                icon = QFileIconProvider().icon(QFileInfo(QString::fromWCharArray(exe)));
                CoTaskMemFree(exe);
            }
            menu->addAction(icon, name, [app, native] {
                ComPtr<IShellItem> item;
                ComPtr<IDataObject> data;
                if (FAILED(SHCreateItemFromParsingName(native.c_str(), nullptr, IID_PPV_ARGS(&item))) ||
                    FAILED(item->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&data))) ||
                    FAILED(app->Invoke(data.Get())))
                    QMessageBox::warning(nullptr, "Проводник", "Не удалось открыть файл.");
            });
        }
    }
    menu->addSeparator();
    menu->addAction("Другое приложение…", [native, menu] {
        OPENASINFO info{native.c_str(), nullptr, OAIF_EXEC};
        SHOpenWithDialog(reinterpret_cast<HWND>(menu->winId()), &info);
    });
}
