#pragma once
#include <QtCore>

namespace ssh {
struct Diagnosis {
    QString hint;
    bool network = false;
};

// Only classify OpenSSH diagnostics captured before the interactive shell starts.
inline Diagnosis diagnose(const QString &output) {
    struct Rule {
        QRegularExpression match;
        QString hint;
        bool network = false;
    };
    static const Rule rules[] = {
        {QRegularExpression("remote host identification has changed"),
         "Ключ сервера изменился. Остановитесь и сверьте новый отпечаток с администратором."},
        {QRegularExpression("host key verification failed|host key is known"),
         "Не удалось подтвердить ключ сервера. Сверьте отпечаток с администратором."},
        {QRegularExpression("bad configuration option|terminating, .*bad configuration"),
         "Ошибка в настройках OpenSSH. Проверьте файл и номер строки в сообщении SSH."},
        {QRegularExpression("timed out|timeout, server|etimedout"),
         "Сервер не ответил вовремя. Проверьте VPN, адрес и порт.", true},
        {QRegularExpression("no route to host|network is (unreachable|down)"),
         "Нет маршрута к серверу. Проверьте сеть и VPN.", true},
        {QRegularExpression("could not resolve hostname|name or service not known|nodename nor servname"),
         "Не удалось найти сервер. Проверьте имя, псевдоним в ~/.ssh/config и доступ к DNS через VPN.", true},
        {QRegularExpression("connection refused"),
         "Сервер отклонил соединение. Проверьте порт и доступность службы SSH.", true},
        {QRegularExpression("too many authentication failures"),
         "Слишком много попыток входа. Укажите нужный ключ в проекте и проверьте ssh-agent."},
        {QRegularExpression("identity file .*not accessible|load key .*:|unprotected private key"),
         "Не удалось загрузить ключ SSH. Проверьте путь, формат и права доступа к файлу ключа."},
        {QRegularExpression("permission denied|authentication failed"),
         "Вход отклонён. Проверьте имя пользователя и ключ SSH."},
        {QRegularExpression("subsystem request failed"),
         "Сервер не разрешил запуск SFTP. Проверьте доступность подсистемы для вашей учётной записи."},
        {QRegularExpression("connection (closed|reset)|broken pipe|disconnected from"),
         "Соединение прервано. Проверьте сеть и VPN.", true},
    };
    const auto text = output.toLower();
    for (const auto &rule : rules)
        if (text.contains(rule.match))
            return {rule.hint, rule.network};
    return {};
}
} // namespace ssh
