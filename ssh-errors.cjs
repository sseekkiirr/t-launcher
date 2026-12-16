// Match OpenSSH diagnostics before login, never arbitrary interactive shell output.
const hints = [
  [
    /REMOTE HOST IDENTIFICATION HAS CHANGED/i,
    "Ключ сервера изменился. Остановитесь и сверьте новый отпечаток с администратором.",
  ],
  [
    /Host key verification failed|host key is known/i,
    "Не удалось подтвердить ключ сервера. Сверьте отпечаток с администратором и подключитесь в терминале.",
  ],
  [
    /timed out|timeout, server|ETIMEDOUT/i,
    "Сервер не ответил вовремя. Если это рабочая сеть, проверьте VPN. Уточните адрес и порт, затем повторите подключение.",
  ],
  [
    /No route to host|Network is unreachable|Network is down/i,
    "Нет маршрута к серверу. Проверьте подключение к сети и VPN.",
  ],
  [
    /Could not resolve hostname|Name or service not known|nodename nor servname/i,
    "Не удалось найти сервер. Проверьте имя хоста, псевдоним в ~/.ssh/config и доступ к DNS через VPN.",
  ],
  [
    /Connection refused/i,
    "Сервер отклонил соединение. Проверьте порт и доступность службы SSH.",
  ],
  [
    /Too many authentication failures/i,
    "Сервер отклонил слишком много попыток входа. Укажите нужный ключ в настройках проекта и проверьте настройки ssh-agent.",
  ],
  [
    /identity file .*not accessible|load key .*:|unprotected private key/i,
    "Не удалось загрузить ключ SSH. Проверьте путь, формат файла и права доступа к ключу.",
  ],
  [
    /permission denied|authentication failed/i,
    "Сервер не принял данные для входа. Проверьте имя пользователя и ключ SSH. Для SFTP нужен вход без запроса пароля.",
  ],
  [
    /subsystem request failed/i,
    "Сервер не разрешил запуск SFTP. Уточните, доступна ли эта подсистема вашей учётной записи.",
  ],
  [
    /connection (?:closed|reset)|broken pipe|disconnected from/i,
    "Соединение прервано. Проверьте сеть и VPN, затем подключитесь снова.",
  ],
  [
    /bad configuration option|terminating, .*bad configuration/i,
    "Ошибка в настройках OpenSSH. Проверьте файл и номер строки в сообщении выше.",
  ],
];
function sshHint(text) {
  return hints.find(([pattern]) => pattern.test(text))?.[1];
}
module.exports = { sshHint };
