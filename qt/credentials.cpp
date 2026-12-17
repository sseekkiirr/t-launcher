#include <QtCore>
#ifdef Q_OS_MACOS
#include <Security/Security.h>
#elif defined(Q_OS_WIN)
#include <windows.h>

// wincred.h uses the Windows SDK types above.
#include <wincred.h>
#endif

// No fallback to project JSON, environment variables or process arguments.
namespace ui {
bool credential(QString id, QString operation, QByteArray &secret) {
    if (QUuid(id).isNull())
        return false;
#ifdef Q_OS_MACOS
    auto query = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
                                           &kCFTypeDictionaryValueCallBacks);
    auto account = id.toCFString();
    CFDictionarySetValue(query, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(query, kSecAttrAccount, account);
    CFDictionarySetValue(query, kSecAttrService, CFSTR("t-launcher-qt.sudo"));
    CFRelease(account);
    OSStatus status = errSecParam;
    if (operation == "get") {
        CFDictionarySetValue(query, kSecReturnData, kCFBooleanTrue);
        CFTypeRef result = nullptr;
        status = SecItemCopyMatching(query, &result);
        if (status == errSecSuccess) {
            secret = QByteArray::fromCFData(static_cast<CFDataRef>(result));
            CFRelease(result);
        }
    } else if (operation == "delete") {
        status = SecItemDelete(query);
        if (status == errSecItemNotFound)
            status = errSecSuccess;
    } else if (operation == "set") {
        auto value = secret.toCFData();
        auto attrs = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks,
                                               &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(attrs, kSecValueData, value);
        status = SecItemUpdate(query, attrs);
        if (status == errSecItemNotFound) {
            CFDictionarySetValue(query, kSecValueData, value);
            status = SecItemAdd(query, nullptr);
        }
        CFRelease(attrs);
        CFRelease(value);
    }
    CFRelease(query);
    return status == errSecSuccess;
#elif defined(Q_OS_WIN)
    auto target = ("t-launcher-qt/sudo/" + id).toStdWString();
    if (operation == "delete")
        return CredDeleteW(target.c_str(), CRED_TYPE_GENERIC, 0) ||
               GetLastError() == ERROR_NOT_FOUND;
    if (operation == "get") {
        PCREDENTIALW entry = nullptr;
        if (!CredReadW(target.c_str(), CRED_TYPE_GENERIC, 0, &entry))
            return false;
        secret =
            QByteArray(reinterpret_cast<char *>(entry->CredentialBlob), entry->CredentialBlobSize);
        CredFree(entry);
        return true;
    }
    CREDENTIALW entry{};
    entry.Type = CRED_TYPE_GENERIC;
    entry.Persist = CRED_PERSIST_LOCAL_MACHINE;
    entry.TargetName = target.data();
    entry.CredentialBlob = reinterpret_cast<BYTE *>(secret.data());
    entry.CredentialBlobSize = secret.size();
    return CredWriteW(&entry, 0);
#else
    QStringList args;
    if (operation == "get")
        args << "lookup";
    else if (operation == "set")
        args << "store" << "--label=t-launcher Qt sudo";
    else
        args << "clear";
    args << "application" << "t-launcher-qt" << "project" << id;
    QProcess tool;
    tool.start("/usr/bin/secret-tool", args);
    if (!tool.waitForStarted())
        return false;
    if (operation == "set")
        tool.write(secret);
    tool.closeWriteChannel();
    if (!tool.waitForFinished() || tool.exitStatus() != QProcess::NormalExit ||
        tool.exitCode() != 0)
        return false;
    if (operation == "get") {
        secret = tool.readAllStandardOutput();
        if (secret.endsWith('\n'))
            secret.chop(1);
    }
    return true;
#endif
}
} // namespace ui
