// Legacy Electron replaces the entire bundle before spawning its helper.
// Acknowledge the relaunch pipe, wait for the profile lock to be released,
// then start only our sibling executable, never a path supplied by the caller.
#include <mach-o/dyld.h>
#include <limits.h>
#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv) {
    if (argc < 2 || strcmp(argv[1], "--type=relauncher") != 0)
        return 2;
    char path[PATH_MAX], resolved[PATH_MAX], app[PATH_MAX];
    uint32_t size = sizeof(path);
    if (_NSGetExecutablePath(path, &size) || !realpath(path, resolved))
        return 3;
    // Contents/Frameworks/<helper>.app/Contents/MacOS/<helper>
    char *dir = resolved;
    for (int i = 0; i < 5; ++i)
        dir = dirname(dir);
    if (snprintf(app, sizeof(app), "%s/MacOS/t-launcher", dir) >= (int)sizeof(app))
        return 4;
    pid_t parent = getppid();
    if (write(3, "1", 1) != 1)
        return 5;
    close(3);
    for (int i = 0; parent > 1 && getppid() == parent; ++i) {
        if (i >= 600)
            return 6;
        usleep(50000);
    }
    execl(app, app, (char *)NULL);
    return 7;
}
