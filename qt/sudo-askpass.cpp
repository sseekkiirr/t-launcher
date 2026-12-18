// Linux only. No Qt dependency: sudo sanitizes the dynamic loader environment.
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#include <cstddef>
#include <cstring>

int main() {
    struct stat out{};
    if (fstat(STDOUT_FILENO, &out) || !S_ISFIFO(out.st_mode))
        return 1;
    const auto session = getsid(getppid());
    if (session <= 1)
        return 1;
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    const int len = snprintf(addr.sun_path + 1, sizeof(addr.sun_path) - 1, "tl-sudo-%ld", long(session));
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0 || connect(fd, reinterpret_cast<sockaddr *>(&addr),
                          offsetof(sockaddr_un, sun_path) + 1 + len))
        return 1;
    alarm(20);
    char bytes[512];
    bool complete = false;
    while (!complete) {
        auto n = read(fd, bytes, sizeof(bytes));
        if (n <= 0)
            return 1;
        complete = bytes[n - 1] == '\n';
        if (write(STDOUT_FILENO, bytes, n) != n)
            return 1;
        explicit_bzero(bytes, sizeof(bytes));
    }
    return 0;
}
