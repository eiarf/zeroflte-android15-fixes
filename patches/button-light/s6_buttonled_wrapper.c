// MagicOS8 S6 button LED wrapper (offline candidate, 2026-12-18).
// Replaces vendor.samsung.hardware.light-service entrypoint, forks the
// original HAL (-orig) unchanged, and enforces capacitive LED state from
// panel brightness because Honor framework never drives ILights BUTTONS
// (dumpsys lights id=2 color=00000000) while Samsung HAL already maps
// BUTTONS -> /sys/class/sec/sec_touchkey/brightness (strings, sha 72468db6).
// Runs in hal_light_default domain (same exec label), which policy allows
// sysfs_sec/sysfs_ss_writable + sysfs_lcd_writable. Poll 250ms, write only
// on change, reassert every 2s in case framework/HAL writes 0.
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef S6_PANEL_PATH
#define S6_PANEL_PATH "/sys/class/backlight/panel/brightness"
#endif
#ifndef S6_TOUCHKEY_PATH
#define S6_TOUCHKEY_PATH "/sys/class/sec/sec_touchkey/brightness"
#endif
#ifndef S6_ORIG_PATH
#define S6_ORIG_PATH "/vendor/bin/hw/vendor.samsung.hardware.light-service-orig"
#endif

static volatile sig_atomic_t stop_req = 0;
static void on_term(int sig) { (void)sig; stop_req = 1; }

static int read_int(const char *path, int *out) {
    char buf[32];
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return -1;
    buf[n] = 0;
    char *end = NULL;
    long v = strtol(buf, &end, 10);
    if (end == buf) return -1;
    *out = (int)v;
    return 0;
}

static int write_val(const char *path, int v) {
    char buf[4];
    int len = snprintf(buf, sizeof(buf), "%d\n", v);
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    ssize_t n = write(fd, buf, len);
    close(fd);
    return n == len ? 0 : -1;
}

int main(int argc, char **argv) {
    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);
    signal(SIGPIPE, SIG_IGN);

#ifdef S6_STANDALONE
    (void)argc; (void)argv;
    fprintf(stderr, "s6buttonled: standalone pid=%d panel=%s touchkey=%s\n",
            (int)getpid(), S6_PANEL_PATH, S6_TOUCHKEY_PATH);
#else
    pid_t child = fork();
    if (child < 0) { perror("s6buttonled fork"); return 1; }
    if (child == 0) {
        // Original HAL, same argv[0] semantics as init service.
        char **cargv = calloc(argc + 1, sizeof(char *));
        if (!cargv) _exit(127);
        cargv[0] = (char *)S6_ORIG_PATH;
        for (int i = 1; i < argc; i++) cargv[i] = argv[i];
        execv(S6_ORIG_PATH, cargv);
        perror("s6buttonled exec orig HAL");
        _exit(127);
    }

    fprintf(stderr, "s6buttonled: wrapper pid=%d hal pid=%d panel=%s touchkey=%s\n",
            (int)getpid(), (int)child, S6_PANEL_PATH, S6_TOUCHKEY_PATH);
#endif

    int last = -1, fail_streak = 0;
    unsigned tick = 0;
    while (!stop_req) {
#ifndef S6_STANDALONE
        int status;
        pid_t r = waitpid(child, &status, WNOHANG);
        if (r == child) {
            fprintf(stderr, "s6buttonled: HAL exited status=%d, wrapper exits for init restart\n", status);
            write_val(S6_TOUCHKEY_PATH, 0);
            return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
        }
#endif
        int panel = 0;
        if (read_int(S6_PANEL_PATH, &panel) == 0) {
            fail_streak = 0;
            int want = panel > 0 ? 1 : 0;
            if (want != last || (tick % 8) == 0) {  // change or 2s reassert
                if (write_val(S6_TOUCHKEY_PATH, want) == 0) {
                    if (want != last)
                        fprintf(stderr, "s6buttonled: panel=%d touchkey=%d\n", panel, want);
                    last = want;
                } else if (tick % 40 == 0) {
                    fprintf(stderr, "s6buttonled: write touchkey failed errno=%d\n", errno);
                }
            }
        } else if (++fail_streak == 20) {  // 5s unreadable panel: LED off, no drain
            fprintf(stderr, "s6buttonled: panel unreadable, touchkey=0\n");
            write_val(S6_TOUCHKEY_PATH, 0);
            last = 0;
        }
        tick++;
        usleep(250000);
    }
#ifndef S6_STANDALONE
    kill(child, SIGTERM);
#endif
    write_val(S6_TOUCHKEY_PATH, 0);
    return 0;
}
