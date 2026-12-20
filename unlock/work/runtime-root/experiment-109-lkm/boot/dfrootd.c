/*
 * dfrootd - local root request service for the REDMI G Pro 27U experiment.
 *
 * The daemon runs as UID 0 in the caller-supplied SELinux domain (the boot
 * bootstrap starts it in u:r:init:s0).  It exposes one AF_UNIX socket.  It
 * never accepts a path to execute, never opens files on a caller's behalf,
 * and switches every executed shell to u:r:shell:s0 before exec.
 *
 * Authorization is per connection from SO_PEERCRED: UID 0 and 2000 are
 * allowed; other UIDs must be listed in a root-owned 0600 allow.uids file.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <sys/xattr.h>
#include <unistd.h>

#include "wire.h"

#define DFROOT_MAX_FDS 8
#define DFROOT_ALLOWLIST_MAX 65536u

static int g_dirfd = -1;
static int g_listen_fd = -1;
static int g_log_fd = -1;
static const char *g_su_context = "u:r:shell:s0";

static void log_line(const char *fmt, ...)
{
    if (g_log_fd < 0)
        return;
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n <= 0)
        return;
    size_t len = (size_t)n < sizeof(line) ? (size_t)n : sizeof(line) - 1;
    if (len == sizeof(line) - 1)
        line[len - 1] = '\n';
    (void)write(g_log_fd, line, len);
}

static int write_all(int fd, const void *buf, size_t len)
{
    const char *p = buf;
    while (len > 0) {
        ssize_t n = send(fd, p, len, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0)
            return -1;
        p += n;
        len -= (size_t)n;
    }
    return 0;
}

static int read_exact(int fd, void *buf, size_t len)
{
    char *p = buf;
    while (len > 0) {
        ssize_t n = recv(fd, p, len, 0);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0)
            return -1;
        p += n;
        len -= (size_t)n;
    }
    return 0;
}

static void send_response(int fd, uint32_t kind, uint32_t code)
{
    struct dfroot_rsp_hdr rsp;
    memset(&rsp, 0, sizeof(rsp));
    rsp.magic = DFROOT_MAGIC;
    rsp.version = DFROOT_PROTO_VERSION;
    rsp.kind = kind;
    rsp.code = code;
    (void)write_all(fd, &rsp, sizeof(rsp));
}


static int set_selinux_label(const char *path, const char *context)
{
    size_t len = strlen(context) + 1;
    if (setxattr(path, "security.selinux", context, len, 0) < 0)
        return -1;
    char buf[160];
    ssize_t n = getxattr(path, "security.selinux", buf, sizeof(buf) - 1);
    if (n < 0)
        return -1;
    buf[n] = '\0';
    return strcmp(buf, context) == 0 ? 0 : -1;
}

static int ensure_root_dir(void)
{
    int parent = open("/data/local/tmp",
                      O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (parent < 0)
        return -1;

    if (mkdirat(parent, DFROOT_NAME, 0755) < 0 && errno != EEXIST) {
        close(parent);
        return -1;
    }

    int dfd = openat(parent, DFROOT_NAME,
                     O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    close(parent);
    if (dfd < 0)
        return -1;

    struct stat st;
    if (fstat(dfd, &st) < 0 || !S_ISDIR(st.st_mode) || st.st_uid != 0 ||
        (st.st_mode & 0777) != 0755) {
        close(dfd);
        return -1;
    }
    return dfd;
}

static int open_audit_log(void)
{
    int fd = openat(g_dirfd, "audit.log",
                    O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC | O_NOFOLLOW,
                    0600);
    if (fd < 0)
        return -1;
    struct stat st;
    if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_uid != 0 ||
        (st.st_mode & 0077) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static int uid_in_allowlist(uid_t wanted)
{
    int fd = openat(g_dirfd, "allow.uids",
                    O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0)
        return 0;

    struct stat st;
    if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode) || st.st_uid != 0 ||
        (st.st_mode & 0777) != 0600 || st.st_size <= 0 ||
        (uint64_t)st.st_size > DFROOT_ALLOWLIST_MAX) {
        close(fd);
        return 0;
    }

    size_t size = (size_t)st.st_size;
    char *buf = malloc(size + 1);
    if (buf == NULL) {
        close(fd);
        return 0;
    }
    size_t got = 0;
    while (got < size) {
        ssize_t n = read(fd, buf + got, size - got);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        got += (size_t)n;
    }
    close(fd);
    if (got != size) {
        free(buf);
        return 0;
    }
    buf[size] = '\0';

    int found = 0;
    char *line = buf;
    while (line < buf + size) {
        char *end = memchr(line, '\n', (size_t)(buf + size - line));
        if (end != NULL)
            *end = '\0';
        char *p = line;
        while (*p == ' ' || *p == '\t' || *p == '\r')
            p++;
        if (*p != '\0' && *p != '#') {
            errno = 0;
            char *tail = NULL;
            unsigned long value = strtoul(p, &tail, 10);
            if (tail != p && errno == 0 && value <= 0x7ffffffful) {
                while (*tail == ' ' || *tail == '\t' || *tail == '\r')
                    tail++;
                if (*tail == '\0' || *tail == '#') {
                    if ((uid_t)value == wanted) {
                        found = 1;
                        break;
                    }
                }
            }
        }
        if (end == NULL)
            break;
        line = end + 1;
    }

    free(buf);
    return found;
}

static int uid_allowed(uid_t uid)
{
    if (uid == 0 || uid == 2000)
        return 1;
    return uid_in_allowlist(uid);
}

static int bind_socket(int trusted)
{
    const char *name = "ctl.sock";
    struct stat st;
    if (fstatat(g_dirfd, name, &st, AT_SYMLINK_NOFOLLOW) == 0) {
        if (!S_ISSOCK(st.st_mode) || st.st_uid != 0) {
            log_line("refusing unsafe existing socket path\n");
            return -1;
        }

        int probe = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (probe >= 0) {
            struct sockaddr_un addr;
            memset(&addr, 0, sizeof(addr));
            addr.sun_family = AF_UNIX;
            snprintf(addr.sun_path, sizeof(addr.sun_path), "%s",
                     DFROOT_SOCKET);
            int rc = connect(probe, (struct sockaddr *)&addr, sizeof(addr));
            int saved = errno;
            close(probe);
            if (rc == 0)
                return 1; /* another instance is already serving */
            if (saved != ECONNREFUSED && saved != ENOENT) {
                log_line("existing socket probe failed errno=%d\n", saved);
                return -1;
            }
        }
        if (unlinkat(g_dirfd, name, 0) < 0) {
            log_line("stale socket unlink failed errno=%d\n", errno);
            return -1;
        }
    }

    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -1;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", DFROOT_SOCKET);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        log_line("socket bind failed errno=%d\n", errno);
        close(fd);
        return -1;
    }
    if (chmod(DFROOT_SOCKET, 0666) < 0 || chown(DFROOT_SOCKET, 0, 0) < 0) {
        log_line("socket permissions failed errno=%d\n", errno);
        close(fd);
        (void)unlinkat(g_dirfd, name, 0);
        return -1;
    }
    if (trusted && set_selinux_label(DFROOT_SOCKET, DFROOT_SOCKET_CONTEXT) < 0) {
        log_line("socket label failed errno=%d\n", errno);
        close(fd);
        (void)unlinkat(g_dirfd, name, 0);
        return -1;
    }
    if (listen(fd, 16) < 0) {
        log_line("socket listen failed errno=%d\n", errno);
        close(fd);
        (void)unlinkat(g_dirfd, name, 0);
        return -1;
    }
    g_listen_fd = fd;
    return 0;
}

static int recv_request_header(int fd, struct dfroot_req_hdr *hdr,
                               int *fds, int maxfds, int *nfds)
{
    size_t got = 0;
    *nfds = 0;
    while (got < sizeof(*hdr)) {
        char control[CMSG_SPACE(sizeof(int) * DFROOT_MAX_FDS)];
        struct iovec iov;
        iov.iov_base = (char *)hdr + got;
        iov.iov_len = sizeof(*hdr) - got;
        struct msghdr msg;
        memset(&msg, 0, sizeof(msg));
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_control = control;
        msg.msg_controllen = sizeof(control);

        ssize_t n = recvmsg(fd, &msg, MSG_CMSG_CLOEXEC);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0)
            return -1;
        if (msg.msg_flags & MSG_CTRUNC)
            return -1;

        for (struct cmsghdr *c = CMSG_FIRSTHDR(&msg); c != NULL;
             c = CMSG_NXTHDR(&msg, c)) {
            if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS)
                continue;
            size_t bytes = c->cmsg_len - CMSG_LEN(0);
            size_t count = bytes / sizeof(int);
            int *p = (int *)CMSG_DATA(c);
            for (size_t i = 0; i < count; i++) {
                if (*nfds >= maxfds) {
                    close(p[i]);
                    return -1;
                }
                fds[(*nfds)++] = p[i];
            }
        }
        got += (size_t)n;
    }
    return 0;
}

static int move_fds_high(int *fds, int nfds, int *out)
{
    for (int i = 0; i < nfds; i++) {
        int fd = fcntl(fds[i], F_DUPFD_CLOEXEC, 10);
        if (fd < 0)
            return -1;
        out[i] = fd;
    }
    return 0;
}

static int valid_term(const char *term)
{
    if (term[0] == '\0')
        return 0;
    for (const unsigned char *p = (const unsigned char *)term; *p; p++) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
              (*p >= '0' && *p <= '9') || *p == '.' || *p == '_' ||
              *p == '-'))
            return 0;
    }
    return 1;
}

static int switch_exec_context(const char *context)
{
    int fd = open("/proc/self/attr/exec", O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    size_t len = strlen(context);
    ssize_t n = write(fd, context, len);
    int saved = errno;
    close(fd);
    errno = saved;
    return n == (ssize_t)len ? 0 : -1;
}

static int setup_tty_stdio(int fd)
{
    if (setsid() < 0)
        return -1;
    if (ioctl(fd, TIOCSCTTY, 0) < 0)
        return -1;
    if (dup2(fd, STDIN_FILENO) < 0 || dup2(fd, STDOUT_FILENO) < 0 ||
        dup2(fd, STDERR_FILENO) < 0)
        return -1;
    if (fd > STDERR_FILENO)
        close(fd);
    return 0;
}

static int setup_stdio_fds(const int *fds)
{
    for (int i = 0; i < 3; i++) {
        if (dup2(fds[i], i) < 0)
            return -1;
    }
    for (int i = 0; i < 3; i++) {
        if (fds[i] > STDERR_FILENO)
            close(fds[i]);
    }
    return 0;
}

static void child_run(uint32_t mode, const char *cmd, const char *cwd,
                      const char *term, const int *iofds, int niofds,
                      int errpipe, int conn_fd)
{
    signal(SIGCHLD, SIG_DFL);
    signal(SIGPIPE, SIG_IGN);
    umask(077);

    /* Close descriptors not needed by the shell. */
    close(conn_fd);
    if (g_listen_fd >= 0)
        close(g_listen_fd);
    if (g_log_fd >= 0)
        close(g_log_fd);
    if (g_dirfd >= 0)
        close(g_dirfd);

    if (mode == DFROOT_MODE_SHELL_TTY) {
        if (niofds != 1 || setup_tty_stdio(iofds[0]) < 0) {
            char e = 'T';
            (void)write(errpipe, &e, 1);
            _exit(126);
        }
    } else {
        if (niofds != 3 || setup_stdio_fds(iofds) < 0) {
            char e = 'T';
            (void)write(errpipe, &e, 1);
            _exit(126);
        }
    }

    if (cwd[0] != '\0' && chdir(cwd) < 0)
        (void)chdir("/");
    else if (cwd[0] == '\0')
        (void)chdir("/");

    if (setgroups(0, NULL) < 0 || setgid(0) < 0 || setuid(0) < 0) {
        char e = 'G';
        (void)write(errpipe, &e, 1);
        _exit(126);
    }

    char term_env[DFROOT_MAX_TERM + 8];
    char *envp[8];
    int envc = 0;
    envp[envc++] =
        "PATH=/data/local/tmp/dfroot:/system/bin:/system/xbin:"
        "/vendor/bin:/product/bin";
    envp[envc++] = "HOME=/";
    envp[envc++] = "USER=root";
    envp[envc++] = "SHELL=/system/bin/sh";
    if (term[0] != '\0' && valid_term(term)) {
        snprintf(term_env, sizeof(term_env), "TERM=%s", term);
        envp[envc++] = term_env;
    }
    envp[envc] = NULL;

    if (switch_exec_context(g_su_context) < 0) {
        char e = 'C';
        (void)write(errpipe, &e, 1);
        _exit(126);
    }

    if (mode == DFROOT_MODE_COMMAND) {
        char *const argv[] = {(char *)"sh", (char *)"-c", (char *)cmd, NULL};
        execve("/system/bin/sh", argv, envp);
    } else if (mode == DFROOT_MODE_SHELL_TTY) {
        char *const argv[] = {(char *)"sh", (char *)"-i", NULL};
        execve("/system/bin/sh", argv, envp);
    } else {
        char *const argv[] = {(char *)"sh", NULL};
        execve("/system/bin/sh", argv, envp);
    }

    char e = 'E';
    (void)write(errpipe, &e, 1);
    _exit(126);
}

static int wait_child(pid_t pid)
{
    int status = 0;
    for (;;) {
        pid_t r = waitpid(pid, &status, 0);
        if (r == pid)
            break;
        if (r < 0 && errno == EINTR)
            continue;
        return -1;
    }
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128 + WTERMSIG(status);
    return 1;
}

static void serve_connection(int cfd, struct ucred cred)
{
    signal(SIGCHLD, SIG_DFL);
    signal(SIGPIPE, SIG_IGN);
    if (g_listen_fd >= 0) {
        close(g_listen_fd);
        g_listen_fd = -1;
    }

    struct dfroot_req_hdr hdr;
    int rawfds[DFROOT_MAX_FDS];
    int nraw = 0;
    if (recv_request_header(cfd, &hdr, rawfds, DFROOT_MAX_FDS, &nraw) < 0) {
        for (int i = 0; i < nraw; i++)
            close(rawfds[i]);
        return;
    }

    int iofds[DFROOT_MAX_FDS];
    memset(iofds, -1, sizeof(iofds));
    int nio = 0;
    int protocol_ok = 1;

    if (hdr.magic != DFROOT_MAGIC || hdr.version != DFROOT_PROTO_VERSION)
        protocol_ok = 0;
    if (hdr.cmd_len > DFROOT_MAX_CMD || hdr.cwd_len > DFROOT_MAX_CWD ||
        hdr.term_len > DFROOT_MAX_TERM)
        protocol_ok = 0;
    if (hdr.mode == DFROOT_MODE_COMMAND) {
        if (hdr.cmd_len == 0 || nraw != 3)
            protocol_ok = 0;
    } else if (hdr.mode == DFROOT_MODE_SHELL_TTY) {
        if (hdr.cmd_len != 0 || nraw != 1)
            protocol_ok = 0;
    } else if (hdr.mode == DFROOT_MODE_SHELL_STDIO) {
        if (hdr.cmd_len != 0 || nraw != 3)
            protocol_ok = 0;
    } else {
        protocol_ok = 0;
    }

    size_t payload_len = (size_t)hdr.cmd_len + hdr.cwd_len + hdr.term_len;
    if (!protocol_ok || payload_len > DFROOT_MAX_PAYLOAD) {
        send_response(cfd, DFROOT_RSP_ERROR, DFROOT_ERR_PROTOCOL);
        log_line("proto reject uid=%u pid=%d mode=%u\n", (unsigned)cred.uid,
                 (int)cred.pid, hdr.mode);
        goto out;
    }

    char *payload = malloc(payload_len + 1);
    if (payload == NULL) {
        send_response(cfd, DFROOT_RSP_ERROR, DFROOT_ERR_INTERNAL);
        goto out;
    }
    if (payload_len > 0 && read_exact(cfd, payload, payload_len) < 0) {
        free(payload);
        goto out;
    }
    payload[payload_len] = '\0';

    char *cmd = NULL;
    char *cwd = NULL;
    char *term = NULL;
    for (size_t i = 0; i < payload_len; i++) {
        if (payload[i] == '\0') {
            protocol_ok = 0;
            break;
        }
    }
    if (protocol_ok) {
        char *strings = malloc(payload_len + 3);
        if (strings == NULL) {
            free(payload);
            send_response(cfd, DFROOT_RSP_ERROR, DFROOT_ERR_INTERNAL);
            goto out;
        }
        cmd = strings;
        memcpy(cmd, payload, hdr.cmd_len);
        cmd[hdr.cmd_len] = '\0';
        cwd = cmd + hdr.cmd_len + 1;
        memcpy(cwd, payload + hdr.cmd_len, hdr.cwd_len);
        cwd[hdr.cwd_len] = '\0';
        term = cwd + hdr.cwd_len + 1;
        memcpy(term, payload + hdr.cmd_len + hdr.cwd_len, hdr.term_len);
        term[hdr.term_len] = '\0';
        free(payload);
        payload = strings;
    }
    if (hdr.mode == DFROOT_MODE_SHELL_TTY && !isatty(rawfds[0]))
        protocol_ok = 0;
    if (!protocol_ok) {
        free(payload);
        send_response(cfd, DFROOT_RSP_ERROR, DFROOT_ERR_PROTOCOL);
        goto out;
    }

    if (move_fds_high(rawfds, nraw, iofds) < 0) {
        free(payload);
        send_response(cfd, DFROOT_RSP_ERROR, DFROOT_ERR_INTERNAL);
        goto out;
    }
    nio = nraw;
    for (int i = 0; i < nraw; i++) {
        close(rawfds[i]);
        rawfds[i] = -1;
    }

    int errpipe[2] = {-1, -1};
    if (pipe2(errpipe, O_CLOEXEC) < 0) {
        free(payload);
        send_response(cfd, DFROOT_RSP_ERROR, DFROOT_ERR_INTERNAL);
        goto out;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(errpipe[0]);
        close(errpipe[1]);
        free(payload);
        send_response(cfd, DFROOT_RSP_ERROR, DFROOT_ERR_INTERNAL);
        goto out;
    }
    if (pid == 0) {
        close(errpipe[0]);
        child_run(hdr.mode, cmd, cwd, term, iofds, nio, errpipe[1], cfd);
        _exit(126);
    }

    close(errpipe[1]);
    errpipe[1] = -1;
    for (int i = 0; i < nio; i++) {
        close(iofds[i]);
        iofds[i] = -1;
    }
    free(payload);

    char errbyte = 0;
    ssize_t en = 0;
    for (;;) {
        en = read(errpipe[0], &errbyte, 1);
        if (en < 0 && errno == EINTR)
            continue;
        break;
    }
    close(errpipe[0]);

    if (en > 0) {
        (void)wait_child(pid);
        uint32_t code = DFROOT_ERR_EXEC;
        if (errbyte == 'C')
            code = DFROOT_ERR_CONTEXT;
        else if (errbyte != 'E')
            code = DFROOT_ERR_INTERNAL;
        log_line("spawn fail uid=%u pid=%d err=%u\n", (unsigned)cred.uid,
                 (int)cred.pid, code);
        send_response(cfd, DFROOT_RSP_ERROR, code);
        goto out;
    }

    int status = wait_child(pid);
    if (status < 0)
        status = 1;
    log_line("exec ok uid=%u pid=%d mode=%u exit=%d\n", (unsigned)cred.uid,
             (int)cred.pid, hdr.mode, status);
    send_response(cfd, DFROOT_RSP_EXIT, (uint32_t)status);

out:
    for (int i = 0; i < nraw; i++) {
        if (rawfds[i] >= 0)
            close(rawfds[i]);
    }
    for (int i = 0; i < nio; i++) {
        if (iofds[i] >= 0)
            close(iofds[i]);
    }
    close(cfd);
}

int main(int argc, char **argv)
{
    int trusted = 0;
    if (argc == 2 && strcmp(argv[1], "--trusted") == 0) {
        trusted = 1;
        g_su_context = DFROOT_SU_DOMAIN;
    } else if (argc != 1) {
        dprintf(STDERR_FILENO, "usage: dfrootd [--trusted]\n");
        return 2;
    }

    umask(022);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGCHLD, SIG_IGN);

    g_dirfd = ensure_root_dir();
    if (g_dirfd < 0) {
        dprintf(STDERR_FILENO, "dfrootd: unsafe or missing root directory\n");
        return 1;
    }
    g_log_fd = open_audit_log();
    if (g_log_fd < 0) {
        dprintf(STDERR_FILENO, "dfrootd: cannot open audit log\n");
        return 1;
    }

    int brc = bind_socket(trusted);
    if (brc == 1) {
        log_line("daemon already running\n");
        return 0;
    }
    if (brc < 0)
        return 1;

    log_line("daemon started pid=%d trusted=%d\n", (int)getpid(), trusted);

    for (;;) {
        int cfd = accept4(g_listen_fd, NULL, NULL, SOCK_CLOEXEC);
        if (cfd < 0) {
            if (errno == EINTR)
                continue;
            log_line("accept failed errno=%d\n", errno);
            if (errno == EMFILE || errno == ENFILE)
                sleep(1);
            continue;
        }

        struct ucred cred;
        socklen_t credlen = sizeof(cred);
        memset(&cred, 0, sizeof(cred));
        if (getsockopt(cfd, SOL_SOCKET, SO_PEERCRED, &cred, &credlen) < 0 ||
            credlen != sizeof(cred)) {
            close(cfd);
            continue;
        }

        if (!uid_allowed(cred.uid)) {
            log_line("denied uid=%u gid=%u pid=%d\n", (unsigned)cred.uid,
                     (unsigned)cred.gid, (int)cred.pid);
            send_response(cfd, DFROOT_RSP_ERROR, DFROOT_ERR_DENIED);
            close(cfd);
            continue;
        }

        pid_t pid = fork();
        if (pid < 0) {
            send_response(cfd, DFROOT_RSP_ERROR, DFROOT_ERR_INTERNAL);
            close(cfd);
            continue;
        }
        if (pid == 0) {
            close(g_dirfd);
            /* g_log_fd is append-only and shared with the parent. */
            serve_connection(cfd, cred);
            _exit(0);
        }
        close(cfd);
    }
}
