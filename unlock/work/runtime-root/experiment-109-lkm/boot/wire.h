#ifndef DFROOT_WIRE_H
#define DFROOT_WIRE_H

#include <stdint.h>

/*
 * Private protocol between the unprivileged su client and dfrootd.
 * Both binaries are built from the same tree and are byte-verified by the
 * bootstrap before they are published.
 */
#define DFROOT_MAGIC 0x44465254u /* "DFRT" */
#define DFROOT_PROTO_VERSION 1u

#ifndef DFROOT_NAME
#define DFROOT_NAME "dfroot"
#endif
#define DFROOT_DIR "/data/local/tmp/" DFROOT_NAME
#define DFROOT_SOCKET DFROOT_DIR "/ctl.sock"
#define DFROOT_ALLOWLIST DFROOT_DIR "/allow.uids"
#define DFROOT_AUDIT DFROOT_DIR "/audit.log"
#define DFROOT_SU_PATH DFROOT_DIR "/su"
#define DFROOT_DAEMON_PATH DFROOT_DIR "/dfrootd"
#define DFROOT_POLICY_PATH DFROOT_DIR "/policy.bin"
#define DFROOT_ENFORCE_FLAG DFROOT_DIR "/enforce"

/* SELinux contexts installed by bootstrap v15 and used by dfrootd. */
#define DFROOT_DAEMON_DOMAIN "u:r:dfrootd:s0"
#define DFROOT_SU_DOMAIN "u:r:dfroot_su:s0"
#define DFROOT_DAEMON_CONTEXT "u:object_r:dfrootd_exec:s0"
#define DFROOT_CLIENT_CONTEXT "u:object_r:dfroot_client_exec:s0"
#define DFROOT_SOCKET_CONTEXT "u:object_r:dfroot_socket:s0"
#define DFROOT_STOCK_CONTEXT "u:object_r:shell_data_file:s0"
#define DFROOT_SELINUX_LOAD "/sys/fs/selinux/load"
#define DFROOT_SELINUX_ENFORCE "/sys/fs/selinux/enforce"

/* Request modes. The server always executes /system/bin/sh; no path is sent. */
enum {
    DFROOT_MODE_COMMAND = 1,     /* sh -c CMD, three stdio descriptors */
    DFROOT_MODE_SHELL_TTY = 2,   /* sh -i on a controlling pty, one descriptor */
    DFROOT_MODE_SHELL_STDIO = 3  /* sh reading stdin, three stdio descriptors */
};

/* Response kinds. */
enum {
    DFROOT_RSP_EXIT = 1,  /* code is the shell/command exit status */
    DFROOT_RSP_ERROR = 2  /* code is a DFROOT_ERR_* value */
};

enum {
    DFROOT_ERR_DENIED = 1,
    DFROOT_ERR_PROTOCOL = 2,
    DFROOT_ERR_EXEC = 3,
    DFROOT_ERR_CONTEXT = 4,
    DFROOT_ERR_INTERNAL = 5
};

/* All fields are native-endian; client and server always run on one device. */
struct dfroot_req_hdr {
    uint32_t magic;
    uint32_t version;
    uint32_t mode;
    uint32_t cmd_len;
    uint32_t cwd_len;
    uint32_t term_len;
};

struct dfroot_rsp_hdr {
    uint32_t magic;
    uint32_t version;
    uint32_t kind;
    uint32_t code;
};

#define DFROOT_MAX_CMD 32768u
#define DFROOT_MAX_CWD 4096u
#define DFROOT_MAX_TERM 64u
#define DFROOT_MAX_PAYLOAD \
    (DFROOT_MAX_CMD + DFROOT_MAX_CWD + DFROOT_MAX_TERM)

#endif
