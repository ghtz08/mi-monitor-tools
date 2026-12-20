#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/system_properties.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "dfroot_blobs.h"
#include "wire.h"

/*
 * v14 bootstrap for the REDMI G Pro 27U runtime-root experiment.
 *
 * The exploit's shell worker starts this binary in the shell domain.  The
 * visible adbd properties and ctl.* nodes are writable by init, not by
 * shell/toolbox, so this binary re-execs itself in the init domain through
 * runcon and sets the properties directly with __system_property_set().
 *
 * The init-domain process keeps the TCP 5555 watchdog.  It also installs the
 * root request daemon and its unprivileged client, then starts the daemon in
 * the init domain.  The daemon switches every executed shell to
 * u:r:shell:s0 before exec.  The old unauthenticated 127.0.0.1:2323 shell is
 * not started by this version.  A short-lived shell-domain child still sets
 * the framework adb_enabled setting while the framework is starting.
 */

static const char kBootstrapPath[] = "/data/user_de/0/df.rootmin/boot";
static const char kBootMarkerPath[] = "/dev/df_boot";
static const char kAdbMarkerPath[] = "/dev/df_adb";
static const char kStatusPath[] =
    "/data/user_de/0/df.rootmin/adbd-watchdog.log";

static const char kAdbEnableCommand[] =
    "(i=0; while [ $i -lt 120 ]; do "
    "v=$(/system/bin/settings get global adb_enabled 2>/dev/null); "
    "if [ \"$v\" = \"1\" ]; then break; fi; "
    "/system/bin/settings put global adb_enabled 1 >/dev/null 2>&1; "
    "sleep 5; i=$((i+1)); "
    "done) >/dev/null 2>&1";

static int g_log_fd = -1;

static void touch_file(const char *path)
{
    int fd = open(path, O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
    if (fd >= 0)
        close(fd);
}

static void log_line(const char *fmt, ...)
{
    if (g_log_fd < 0)
        return;
    char line[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n <= 0)
        return;
    size_t len = (size_t)n;
    if (len > sizeof(line) - 2)
        len = sizeof(line) - 2;
    line[len++] = '\n';
    (void)write(g_log_fd, line, len);
}

static int read_context(char *buf, size_t cap)
{
    int fd = open("/proc/self/attr/current", O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    ssize_t n = read(fd, buf, cap - 1);
    close(fd);
    if (n <= 0)
        return -1;
    buf[n] = '\0';
    char *end = strpbrk(buf, "\r\n");
    if (end)
        *end = '\0';
    return 0;
}

static void log_context(void)
{
    char buf[128];
    if (read_context(buf, sizeof(buf)) != 0) {
        log_line("context read failed");
        return;
    }
    log_line("context=%s", buf);
}

static int set_property(const char *name, const char *value)
{
    int rc = __system_property_set(name, value);
    log_line("setprop %s=%s rc=%d", name, value, rc);
    return rc;
}

static int switch_exec_context(const char *context)
{
    int fd = open("/proc/self/attr/exec", O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    size_t len = strlen(context);
    ssize_t n = write(fd, context, len);
    close(fd);
    return n == (ssize_t)len ? 0 : -1;
}

/*
 * Return 1 when /proc/net/tcp or /proc/net/tcp6 has a listening socket whose
 * local port is 5555 (0x15B3).  adbd uses a tcp6 wildcard socket on this
 * device, so checking only /proc/net/tcp made the old watchdog restart adbd
 * forever even while TCP 5555 was healthy.
 */
static int scan_proc_net(const char *path)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return 0;
    char buf[16384];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0)
        return 0;
    buf[n] = '\0';

    char *save = NULL;
    for (char *line = strtok_r(buf, "\n", &save); line;
         line = strtok_r(NULL, "\n", &save)) {
        char *first_colon = strchr(line, ':');
        if (!first_colon)
            continue;
        char *local = first_colon + 1;
        while (*local == ' ' || *local == '\t')
            local++;
        char *port_colon = strchr(local, ':');
        if (!port_colon)
            continue;
        const char *port = port_colon + 1;
        if (strncmp(port, "15B3", 4) == 0 &&
            (port[4] == ' ' || port[4] == '\t' || port[4] == '\0'))
            return 1;
    }
    return 0;
}

static int adb_port_listening(void)
{
    return scan_proc_net("/proc/net/tcp") ||
           scan_proc_net("/proc/net/tcp6");
}

static int write_regular(int fd, const unsigned char *data, size_t len)
{
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, data + off, len - off);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0)
            return -1;
        off += (size_t)n;
    }
    return 0;
}

static int compare_blob_fd(int fd, const unsigned char *data, size_t len)
{
    unsigned char buf[4096];
    size_t off = 0;
    while (off < len) {
        size_t want = len - off;
        if (want > sizeof(buf))
            want = sizeof(buf);
        ssize_t n;
        do {
            n = read(fd, buf, want);
        } while (n < 0 && errno == EINTR);
        if (n <= 0 || memcmp(buf, data + off, (size_t)n) != 0)
            return -1;
        off += (size_t)n;
    }
    unsigned char extra;
    ssize_t n;
    do {
        n = read(fd, &extra, 1);
    } while (n < 0 && errno == EINTR);
    return n == 0 ? 0 : -1;
}

static int blob_matches_at(int dfd, const char *name,
                           const unsigned char *data, size_t len, mode_t mode)
{
    struct stat st;
    if (fstatat(dfd, name, &st, AT_SYMLINK_NOFOLLOW) != 0)
        return 0;
    if (!S_ISREG(st.st_mode) || st.st_uid != 0 || (st.st_mode & 0777) != mode ||
        (uint64_t)st.st_size != (uint64_t)len)
        return 0;
    int fd = openat(dfd, name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0)
        return 0;
    int ok = compare_blob_fd(fd, data, len) == 0;
    close(fd);
    return ok;
}

static int install_blob(int dfd, const char *name,
                        const unsigned char *data, size_t len, mode_t mode)
{
    struct stat st;
    if (fstatat(dfd, name, &st, AT_SYMLINK_NOFOLLOW) == 0) {
        if (!S_ISREG(st.st_mode)) {
            log_line("refusing non-regular install path %s", name);
            return -1;
        }
    } else if (errno != ENOENT) {
        log_line("install path stat failed %s errno=%d", name, errno);
        return -1;
    }

    if (blob_matches_at(dfd, name, data, len, mode))
        return 0;

    char tmp[64];
    snprintf(tmp, sizeof(tmp), "%s.tmp", name);
    if (unlinkat(dfd, tmp, 0) < 0 && errno != ENOENT) {
        log_line("install temp cleanup failed %s errno=%d", name, errno);
        return -1;
    }

    int fd = openat(dfd, tmp,
                    O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0700);
    if (fd < 0) {
        log_line("install temp open failed %s errno=%d", name, errno);
        return -1;
    }
    int ok = write_regular(fd, data, len) == 0;
    if (ok && fchmod(fd, mode) < 0)
        ok = 0;
    if (ok && fsync(fd) < 0)
        ok = 0;
    if (close(fd) < 0)
        ok = 0;
    if (!ok) {
        (void)unlinkat(dfd, tmp, 0);
        log_line("install write failed %s", name);
        return -1;
    }
    if (renameat(dfd, tmp, dfd, name) < 0) {
        (void)unlinkat(dfd, tmp, 0);
        log_line("install rename failed %s errno=%d", name, errno);
        return -1;
    }
    (void)fsync(dfd);

    if (!blob_matches_at(dfd, name, data, len, mode)) {
        log_line("install verification failed %s", name);
        return -1;
    }
    log_line("installed %s mode=%o len=%zu", name, (unsigned)mode, len);
    return 0;
}

static int ensure_dfroot_dir(void)
{
    int parent = open("/data/local/tmp",
                      O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (parent < 0) {
        log_line("dfroot parent open failed errno=%d", errno);
        return -1;
    }
    if (mkdirat(parent, "dfroot", 0755) < 0 && errno != EEXIST) {
        log_line("dfroot mkdir failed errno=%d", errno);
        close(parent);
        return -1;
    }
    int dfd = openat(parent, "dfroot",
                     O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    close(parent);
    if (dfd < 0) {
        log_line("dfroot open failed errno=%d", errno);
        return -1;
    }
    struct stat st;
    if (fstat(dfd, &st) < 0 || !S_ISDIR(st.st_mode) || st.st_uid != 0) {
        log_line("refusing unsafe dfroot directory");
        close(dfd);
        return -1;
    }
    if ((st.st_mode & 0777) != 0755 && fchmod(dfd, 0755) < 0) {
        log_line("dfroot chmod failed errno=%d", errno);
        close(dfd);
        return -1;
    }
    return dfd;
}

static void install_dfroot(void)
{
    int dfd = ensure_dfroot_dir();
    if (dfd < 0)
        return;
    int rc = 0;
    rc |= install_blob(dfd, "su", kSuBlob, kSuBlob_len, 0755);
    rc |= install_blob(dfd, "dfrootd", kDaemonBlob, kDaemonBlob_len, 0700);
    close(dfd);
    if (rc == 0)
        log_line("dfroot components ready");
}

static void start_adb_enable_helper(void)
{
    pid_t mid = fork();
    if (mid < 0) {
        log_line("adb enable helper fork failed errno=%d", errno);
        return;
    }
    if (mid == 0) {
        pid_t child = fork();
        if (child != 0)
            _exit(child < 0 ? 1 : 0);
        if (switch_exec_context("u:r:shell:s0") != 0)
            _exit(1);
        execl("/system/bin/sh", "sh", "-c", kAdbEnableCommand, (char *)NULL);
        _exit(1);
    }
    int st;
    while (waitpid(mid, &st, 0) < 0 && errno == EINTR) {
    }
}

static void dfroot_supervisor_loop(void)
{
    signal(SIGCHLD, SIG_DFL);
    int failures = 0;
    for (;;) {
        time_t started = time(NULL);
        pid_t pid = fork();
        if (pid < 0) {
            log_line("dfrootd fork failed errno=%d", errno);
            failures++;
        } else if (pid == 0) {
            execl(DFROOT_DAEMON_PATH, "dfrootd", (char *)NULL);
            _exit(127);
        } else {
            int st = 0;
            while (waitpid(pid, &st, 0) < 0) {
                if (errno != EINTR)
                    break;
            }
            time_t ran = time(NULL) - started;
            if (WIFEXITED(st) && WEXITSTATUS(st) == 0) {
                log_line("dfrootd exited cleanly; supervisor stopping");
                _exit(0);
            }
            if (ran >= 60)
                failures = 0;
            failures++;
            log_line("dfrootd stopped; failure=%d ran=%lds", failures,
                     (long)ran);
        }
        if (failures > 5) {
            log_line("dfrootd restart limit reached; supervisor stopping");
            _exit(1);
        }
        int delay = 1 << (failures > 5 ? 5 : failures);
        if (delay > 30)
            delay = 30;
        sleep((unsigned)delay);
    }
}

static void start_dfroot_supervisor(void)
{
    pid_t mid = fork();
    if (mid < 0) {
        log_line("dfroot supervisor fork failed errno=%d", errno);
        return;
    }
    if (mid == 0) {
        pid_t sup = fork();
        if (sup != 0)
            _exit(sup < 0 ? 1 : 0);
        (void)setsid();
        dfroot_supervisor_loop();
        _exit(0);
    }
    int st;
    while (waitpid(mid, &st, 0) < 0 && errno == EINTR) {
    }
}

static void configure_adb(void)
{
    (void)set_property("persist.service.adb.enable", "1");
    (void)set_property("persist.adb.tcp.port", "5555");
    (void)set_property("service.adb.tcp.port", "5555");
    (void)set_property("persist.sys.usb.config", "adb");
    (void)set_property("sys.usb.config", "adb");
    (void)set_property("ctl.start", "adbd");
}

static void adbd_watchdog(void)
{
    int listener_seen = 0;
    int missing_seconds = 0;

    log_line("init-domain watchdog started");
    configure_adb();

    for (;;) {
        if (adb_port_listening()) {
            if (!listener_seen) {
                touch_file(kAdbMarkerPath);
                log_line("adbd listener detected on TCP 5555");
            }
            listener_seen = 1;
            missing_seconds = 0;
        } else {
            if (listener_seen)
                log_line("adbd listener disappeared");
            listener_seen = 0;
            if (missing_seconds >= 10) {
                log_line("adbd listener absent; requesting restart");
                (void)set_property("service.adb.tcp.port", "5555");
                (void)set_property("sys.usb.config", "adb");
                (void)set_property("ctl.restart", "adbd");
                missing_seconds = 0;
            } else {
                missing_seconds++;
            }
        }
        sleep(1);
    }
}

int main(int argc, char **argv)
{
    /*
     * Non-rebooting diagnostic mode used after installing this bootstrap:
     *   boot --probe
     * re-execs the same binary in the init domain, prints its real context,
     * and verifies that the already-current service.adb.tcp.port value can
     * be written through the property service.  It does not install
     * components, start the watchdog, or create/change the /dev markers.
     */
    if (argc >= 2 && strcmp(argv[1], "--probe") == 0) {
        char *const runcon_argv[] = {
            (char *)"runcon", (char *)"u:r:init:s0",
            (char *)kBootstrapPath, (char *)"--probe-init", NULL
        };
        execv("/system/bin/runcon", runcon_argv);
        return 1;
    }
    if (argc >= 2 && strcmp(argv[1], "--probe-init") == 0) {
        char buf[128];
        if (read_context(buf, sizeof(buf)) != 0) {
            printf("context=unavailable\n");
            return 1;
        }
        printf("context=%s\n", buf);
        int rc = __system_property_set("service.adb.tcp.port", "5555");
        printf("setprop service.adb.tcp.port=5555 rc=%d\n", rc);
        return rc == 0 ? 0 : 1;
    }

    /*
     * Unblock the app's exploit cleanup as soon as the bootstrap is actually
     * running.  Keeping this marker before the re-exec is intentional: the
     * old bootstrap also created it at entry.
     */
    touch_file(kBootMarkerPath);

    if (argc < 2 || strcmp(argv[1], "--init") != 0) {
        char *const runcon_argv[] = {
            (char *)"runcon", (char *)"u:r:init:s0",
            (char *)kBootstrapPath, (char *)"--init", NULL
        };
        execv("/system/bin/runcon", runcon_argv);
        return 1;
    }

    g_log_fd = open(kStatusPath,
                    O_CREAT | O_WRONLY | O_TRUNC | O_CLOEXEC, 0600);
    log_context();
    log_line("bootstrap v14 entered init mode");
    install_dfroot();
    start_adb_enable_helper();
    start_dfroot_supervisor();
    adbd_watchdog();
    return 0;
}
