/*
 * su - unprivileged client for dfrootd.
 *
 * This binary never changes its own UID and carries no setuid bit.  It sends
 * a command or shell request over the local Unix socket and relays the result.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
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
#include <termios.h>
#include <unistd.h>

#include "wire.h"

static volatile sig_atomic_t g_winch;
static volatile sig_atomic_t g_stop_signal;

static void on_winch(int sig)
{
    (void)sig;
    g_winch = 1;
}

static void on_stop(int sig)
{
    g_stop_signal = sig;
}

static void usage(FILE *out)
{
    fprintf(out,
            "usage: su [-c COMMAND]\n"
            "  su             start an interactive root shell\n"
            "  su -c COMMAND  run COMMAND as root\n");
}

static int write_all(int fd, const void *buf, size_t len)
{
    const char *p = buf;
    while (len > 0) {
        ssize_t n = write(fd, p, len);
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

static int send_all(int fd, const void *buf, size_t len)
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

static int read_exact_fd(int fd, void *buf, size_t len)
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

static void ensure_standard_fds(void)
{
    for (int fd = 0; fd < 3; fd++) {
        if (fcntl(fd, F_GETFD) >= 0)
            continue;
        int flags = fd == 0 ? O_RDONLY : O_WRONLY;
        int nfd = open("/dev/null", flags);
        if (nfd >= 0 && nfd != fd) {
            (void)dup2(nfd, fd);
            close(nfd);
        }
    }
}

static int connect_server(void)
{
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -1;
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", DFROOT_SOCKET);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        return -1;
    }
    struct ucred cred;
    socklen_t len = sizeof(cred);
    memset(&cred, 0, sizeof(cred));
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) < 0 ||
        len != sizeof(cred) || cred.uid != 0 || cred.pid <= 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static int copy_term_safe(const char *src, char *dst, size_t cap)
{
    if (src == NULL || src[0] == '\0')
        return 0;
    size_t n = strlen(src);
    if (n >= cap)
        return 0;
    for (const unsigned char *p = (const unsigned char *)src; *p; p++) {
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
              (*p >= '0' && *p <= '9') || *p == '.' || *p == '_' ||
              *p == '-')) {
            dst[0] = '\0';
            return 0;
        }
    }
    memcpy(dst, src, n + 1);
    return 1;
}

static void get_safe_cwd(char *out, size_t cap)
{
    char buf[DFROOT_MAX_CWD + 1];
    if (getcwd(buf, sizeof(buf)) == NULL || strlen(buf) >= cap) {
        snprintf(out, cap, "%s", "/");
        return;
    }
    snprintf(out, cap, "%s", buf);
}

static int send_request(int fd, uint32_t mode, const char *cmd,
                        const char *cwd, const char *term, const int *fds,
                        int nfds)
{
    size_t cmd_len = cmd ? strlen(cmd) : 0;
    size_t cwd_len = strlen(cwd);
    size_t term_len = strlen(term);
    if (cmd_len > DFROOT_MAX_CMD || cwd_len > DFROOT_MAX_CWD ||
        term_len > DFROOT_MAX_TERM)
        return -1;

    struct dfroot_req_hdr hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = DFROOT_MAGIC;
    hdr.version = DFROOT_PROTO_VERSION;
    hdr.mode = mode;
    hdr.cmd_len = (uint32_t)cmd_len;
    hdr.cwd_len = (uint32_t)cwd_len;
    hdr.term_len = (uint32_t)term_len;

    char control[CMSG_SPACE(sizeof(int) * 4)];
    memset(control, 0, sizeof(control));
    struct iovec iov;
    iov.iov_base = &hdr;
    iov.iov_len = sizeof(hdr);
    struct msghdr msg;
    memset(&msg, 0, sizeof(msg));
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = control;
    msg.msg_controllen = CMSG_SPACE(sizeof(int) * (size_t)nfds);
    struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
    cmsg->cmsg_level = SOL_SOCKET;
    cmsg->cmsg_type = SCM_RIGHTS;
    cmsg->cmsg_len = CMSG_LEN(sizeof(int) * (size_t)nfds);
    memcpy(CMSG_DATA(cmsg), fds, sizeof(int) * (size_t)nfds);

    ssize_t n;
    do {
        n = sendmsg(fd, &msg, MSG_NOSIGNAL);
    } while (n < 0 && errno == EINTR);
    if (n <= 0)
        return -1;
    if ((size_t)n < sizeof(hdr)) {
        if (send_all(fd, (const char *)&hdr + n,
                     sizeof(hdr) - (size_t)n) < 0)
            return -1;
    }
    if (cmd_len > 0 && send_all(fd, cmd, cmd_len) < 0)
        return -1;
    if (send_all(fd, cwd, cwd_len) < 0)
        return -1;
    if (term_len > 0 && send_all(fd, term, term_len) < 0)
        return -1;
    return 0;
}

static int read_response_blocking(int fd, int *code)
{
    struct dfroot_rsp_hdr rsp;
    if (read_exact_fd(fd, &rsp, sizeof(rsp)) < 0 ||
        rsp.magic != DFROOT_MAGIC || rsp.version != DFROOT_PROTO_VERSION)
        return -1;
    if (rsp.kind == DFROOT_RSP_EXIT) {
        *code = (int)rsp.code;
        return 0;
    }
    if (rsp.kind == DFROOT_RSP_ERROR) {
        *code = (int)rsp.code;
        return 1;
    }
    return -1;
}

static const char *error_text(int code)
{
    switch (code) {
    case DFROOT_ERR_DENIED:
        return "permission denied for this uid";
    case DFROOT_ERR_PROTOCOL:
        return "request rejected by dfrootd";
    case DFROOT_ERR_EXEC:
        return "could not execute root shell";
    case DFROOT_ERR_CONTEXT:
        return "could not enter root shell context";
    default:
        return "dfrootd internal error";
    }
}

static int run_request(uint32_t mode, const char *cmd, const int *fds,
                       int nfds, int *exit_code)
{
    char cwd[DFROOT_MAX_CWD + 1];
    char term[DFROOT_MAX_TERM + 1];
    get_safe_cwd(cwd, sizeof(cwd));
    term[0] = '\0';
    (void)copy_term_safe(getenv("TERM"), term, sizeof(term));

    int fd = connect_server();
    if (fd < 0) {
        fprintf(stderr, "su: dfrootd is not available\n");
        return 1;
    }
    if (send_request(fd, mode, cmd, cwd, term, fds, nfds) < 0) {
        fprintf(stderr, "su: request to dfrootd failed\n");
        close(fd);
        return 1;
    }

    int code = 0;
    int rc = read_response_blocking(fd, &code);
    close(fd);
    if (rc < 0) {
        fprintf(stderr, "su: dfrootd closed the connection\n");
        return 1;
    }
    if (rc == 1) {
        fprintf(stderr, "su: %s\n", error_text(code));
        return 1;
    }
    *exit_code = code;
    return 0;
}

static int open_pty_master(char *slave_name, size_t cap, int *slave_out)
{
    int master = posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (master < 0)
        return -1;
    if (grantpt(master) < 0 || unlockpt(master) < 0 ||
        ptsname_r(master, slave_name, cap) != 0) {
        close(master);
        return -1;
    }
    int slave = open(slave_name, O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (slave < 0) {
        close(master);
        return -1;
    }
    *slave_out = slave;
    return master;
}

static void copy_terminal_settings(int master, int slave)
{
    struct termios tio;
    if (tcgetattr(STDIN_FILENO, &tio) == 0)
        (void)tcsetattr(slave, TCSANOW, &tio);
    struct winsize ws;
    if (ioctl(STDIN_FILENO, TIOCGWINSZ, &ws) == 0)
        (void)ioctl(master, TIOCSWINSZ, &ws);
}

static void apply_window_size(int master)
{
    struct winsize ws;
    if (ioctl(STDIN_FILENO, TIOCGWINSZ, &ws) == 0)
        (void)ioctl(master, TIOCSWINSZ, &ws);
}

static int run_interactive_pty(int *exit_code)
{
    ensure_standard_fds();
    char slave_name[128];
    int slave = -1;
    int master = open_pty_master(slave_name, sizeof(slave_name), &slave);
    if (master < 0) {
        fprintf(stderr, "su: cannot allocate a terminal\n");
        return 1;
    }
    copy_terminal_settings(master, slave);

    int fd = connect_server();
    if (fd < 0) {
        fprintf(stderr, "su: dfrootd is not available\n");
        close(slave);
        close(master);
        return 1;
    }
    char cwd[DFROOT_MAX_CWD + 1];
    char term[DFROOT_MAX_TERM + 1];
    get_safe_cwd(cwd, sizeof(cwd));
    term[0] = '\0';
    (void)copy_term_safe(getenv("TERM"), term, sizeof(term));
    if (send_request(fd, DFROOT_MODE_SHELL_TTY, NULL, cwd, term, &slave, 1) <
        0) {
        fprintf(stderr, "su: request to dfrootd failed\n");
        close(fd);
        close(slave);
        close(master);
        return 1;
    }
    close(slave);

    struct termios saved;
    int have_saved = tcgetattr(STDIN_FILENO, &saved) == 0;
    if (have_saved) {
        struct termios raw = saved;
        cfmakeraw(&raw);
        (void)tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_winch;
    sigemptyset(&sa.sa_mask);
    (void)sigaction(SIGWINCH, &sa, NULL);
    sa.sa_handler = on_stop;
    (void)sigaction(SIGTERM, &sa, NULL);
    (void)sigaction(SIGHUP, &sa, NULL);
    (void)sigaction(SIGINT, &sa, NULL);

    int flags = fcntl(master, F_GETFL, 0);
    if (flags >= 0)
        (void)fcntl(master, F_SETFL, flags | O_NONBLOCK);
    flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0)
        (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);

    unsigned char inbuf[4096];
    size_t in_off = 0;
    size_t in_len = 0;
    unsigned char rspbuf[sizeof(struct dfroot_rsp_hdr)];
    size_t rsp_got = 0;

    int status_got = 0;
    int status_kind = 0;
    int status_code = 0;
    int master_eof = 0;
    int stdin_eof = 0;
    int drain_cycles = 0;
    int rc = 0;

    for (;;) {
        if (g_stop_signal) {
            rc = 128 + g_stop_signal;
            break;
        }
        if (g_winch) {
            g_winch = 0;
            apply_window_size(master);
        }

        if (status_got && status_kind == DFROOT_RSP_ERROR) {
            rc = 1;
            break;
        }

        if (status_got && master_eof)
            break;

        if (status_got && !master_eof) {
            /* Shell has exited: consume bytes already buffered in the pty. */
            for (;;) {
                unsigned char out[4096];
                ssize_t n = read(master, out, sizeof(out));
                if (n > 0) {
                    if (write_all(STDOUT_FILENO, out, (size_t)n) < 0) {
                        rc = 1;
                        goto done;
                    }
                    continue;
                }
                if (n < 0 && errno == EINTR)
                    continue;
                if (n < 0 && errno == EAGAIN) {
                    if (++drain_cycles >= 2)
                        goto done_status;
                    usleep(20000);
                    continue;
                }
                master_eof = 1;
                break;
            }
            continue;
        }

        struct pollfd pfds[3];
        int nfds = 0;
        int p_stdin = -1;
        int p_master = -1;
        int p_conn = -1;

        if (!status_got && !stdin_eof && in_len == 0) {
            p_stdin = nfds;
            pfds[nfds].fd = STDIN_FILENO;
            pfds[nfds].events = POLLIN;
            pfds[nfds].revents = 0;
            nfds++;
        }
        if (!master_eof) {
            p_master = nfds;
            pfds[nfds].fd = master;
            pfds[nfds].events = POLLIN;
            if (in_len > 0)
                pfds[nfds].events |= POLLOUT;
            pfds[nfds].revents = 0;
            nfds++;
        }
        if (!status_got) {
            p_conn = nfds;
            pfds[nfds].fd = fd;
            pfds[nfds].events = POLLIN;
            pfds[nfds].revents = 0;
            nfds++;
        }
        if (nfds == 0) {
            if (status_got)
                break;
            rc = 1;
            break;
        }

        int prc = poll(pfds, (nfds_t)nfds, -1);
        if (prc < 0) {
            if (errno == EINTR)
                continue;
            rc = 1;
            break;
        }

        if (p_stdin >= 0 && (pfds[p_stdin].revents & POLLIN)) {
            ssize_t n = read(STDIN_FILENO, inbuf, sizeof(inbuf));
            if (n > 0) {
                in_off = 0;
                in_len = (size_t)n;
            } else if (n == 0 || (n < 0 && errno != EINTR && errno != EAGAIN)) {
                stdin_eof = 1;
            }
        }

        if (p_master >= 0) {
            short re = pfds[p_master].revents;
            if ((re & POLLOUT) && in_len > 0) {
                ssize_t n = write(master, inbuf + in_off, in_len);
                if (n > 0) {
                    in_off += (size_t)n;
                    in_len -= (size_t)n;
                    if (in_len == 0)
                        in_off = 0;
                } else if (n < 0 && errno != EAGAIN && errno != EINTR) {
                    in_len = 0;
                    master_eof = 1;
                }
            }
            if (re & (POLLIN | POLLHUP | POLLERR)) {
                unsigned char out[4096];
                ssize_t n = read(master, out, sizeof(out));
                if (n > 0) {
                    if (write_all(STDOUT_FILENO, out, (size_t)n) < 0) {
                        rc = 1;
                        break;
                    }
                } else if (n == 0 ||
                           (n < 0 && errno != EAGAIN && errno != EINTR)) {
                    master_eof = 1;
                }
            }
        }

        if (p_conn >= 0 && (pfds[p_conn].revents & (POLLIN | POLLHUP))) {
            if (rsp_got < sizeof(rspbuf)) {
                ssize_t n = read(fd, rspbuf + rsp_got,
                                 sizeof(rspbuf) - rsp_got);
                if (n > 0) {
                    rsp_got += (size_t)n;
                } else if (n == 0 ||
                           (n < 0 && errno != EAGAIN && errno != EINTR)) {
                    rc = 1;
                    break;
                }
            }
            if (rsp_got == sizeof(rspbuf)) {
                struct dfroot_rsp_hdr rsp;
                memcpy(&rsp, rspbuf, sizeof(rsp));
                if (rsp.magic != DFROOT_MAGIC ||
                    rsp.version != DFROOT_PROTO_VERSION) {
                    rc = 1;
                    break;
                }
                status_got = 1;
                status_kind = (int)rsp.kind;
                status_code = (int)rsp.code;
                if (status_kind == DFROOT_RSP_ERROR) {
                    rc = 1;
                    break;
                }
                if (status_kind != DFROOT_RSP_EXIT) {
                    rc = 1;
                    break;
                }
            }
        }
    }

done_status:
    if (status_got && status_kind == DFROOT_RSP_EXIT)
        *exit_code = status_code;

done:
    if (have_saved)
        (void)tcsetattr(STDIN_FILENO, TCSANOW, &saved);
    close(master);
    close(fd);

    if (rc != 0) {
        if (status_got && status_kind == DFROOT_RSP_ERROR)
            fprintf(stderr, "su: %s\n", error_text(status_code));
        else if (g_stop_signal == 0 && status_kind != DFROOT_RSP_EXIT)
            fprintf(stderr, "su: dfrootd is not available\n");
        return rc;
    }
    return 0;
}

int main(int argc, char **argv)
{
    signal(SIGPIPE, SIG_IGN);

    int command_mode = 0;
    const char *command = NULL;
    if (argc == 1) {
        command_mode = 0;
    } else if (argc == 3 && strcmp(argv[1], "-c") == 0) {
        command_mode = 1;
        command = argv[2];
        if (command[0] == '\0') {
            fprintf(stderr, "su: empty command\n");
            return 2;
        }
    } else if (argc == 2 &&
               (strcmp(argv[1], "-h") == 0 ||
                strcmp(argv[1], "--help") == 0)) {
        usage(stdout);
        return 0;
    } else {
        usage(stderr);
        return 2;
    }

    if (command_mode) {
        ensure_standard_fds();
        int fds[3] = {STDIN_FILENO, STDOUT_FILENO, STDERR_FILENO};
        int code = 0;
        if (run_request(DFROOT_MODE_COMMAND, command, fds, 3, &code) != 0)
            return 1;
        return code & 0xff;
    }

    if (isatty(STDIN_FILENO) && isatty(STDOUT_FILENO) &&
        isatty(STDERR_FILENO)) {
        int code = 0;
        int rc = run_interactive_pty(&code);
        if (rc != 0)
            return rc;
        return code & 0xff;
    }

    ensure_standard_fds();
    int fds[3] = {STDIN_FILENO, STDOUT_FILENO, STDERR_FILENO};
    int code = 0;
    if (run_request(DFROOT_MODE_SHELL_STDIO, NULL, fds, 3, &code) != 0)
        return 1;
    return code & 0xff;
}
