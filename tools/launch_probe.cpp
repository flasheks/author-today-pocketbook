// Tiny launcher probe: does the firmware start a sideloaded .app at all?
//
// It links only libc, writes one line to /mnt/ext1/system/launch_probe.log and exits.
// If the log appears after tapping the app, the exec path works and the problem is in
// our app's dependencies. If not, the launcher never ran it.
//
// Build: bash scripts/build_probe.sh
#include <cstdio>
#include <cstring>
#include <sys/utsname.h>
#include <unistd.h>

int main(int argc, char **argv) {
    struct utsname u;
    if (uname(&u) != 0) {
        memset(&u, 0, sizeof(u));
    }
    char cwd[512];
    if (!getcwd(cwd, sizeof(cwd))) cwd[0] = 0;

    const char *paths[] = {"/mnt/ext1/system/launch_probe.log", "/tmp/launch_probe.log"};
    FILE *f = nullptr;
    for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
        f = fopen(paths[i], "a");
        if (f) break;
    }
    if (!f) return 1;

    fprintf(f, "--- probe started ---\n");
    fprintf(f, "pid=%d exe=%s cwd=%s argc=%d\n", (int)getpid(),
            argv && argv[0] ? argv[0] : "?", cwd, argc);
    fprintf(f, "uname=%s %s %s\n", u.sysname, u.release, u.machine);
    fflush(f);
    fclose(f);
    return 0;
}
