#ifndef FERRIX_KEYRING_HANDOFF_H
#define FERRIX_KEYRING_HANDOFF_H
/*
 * Handing the login password from PAM to the user's keyring, without PAM
 * headers so it can be tested on its own.
 *
 * The PAM module runs as root inside the login manager (greetd). It forks; the
 * child forks again and exits, so the grandchild belongs to nobody and the
 * login never waits for it. The grandchild drops to the user (groups, gid,
 * uid: all three ids, no way back), makes itself non-dumpable, writes the
 * password into a pipe and execs the keyring's helper with that pipe as
 * stdin and a fixed, minimal environment. The helper connects to the
 * keyring's control socket in /run/user/UID (retrying while the user's
 * service manager starts) and passes the password on.
 *
 * Why this is safe:
 *   - The password is never on disk: it goes PAM → pipe → helper → Unix
 *     socket → daemon, all in memory, all between processes of this user.
 *   - Nothing runs as root with the user's files: the drop happens before the
 *     socket is touched, so a symlink or a planted socket in the user's
 *     runtime folder gets nothing root could do.
 *   - The helper and the daemon aren't dumpable, so the user's other
 *     programs can't read them through ptrace or /proc/PID/mem; the control
 *     socket is 0600 in a 0700 folder, and the daemon checks the peer's uid.
 *   - A program of the same user that had replaced the socket could receive
 *     the password; that program could equally watch the user type it, so
 *     this adds no new exposure (see FORMAT.md, "Limits").
 *   - Login never depends on any of it: every failure here is ignored.
 */
#include <stddef.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

struct ferrix_handoff {
    const char *helper;        /* /usr/libexec/ferrix/ferrix-keyring */
    const char *mode;          /* "unlock" or "change" */
    uid_t uid;
    gid_t gid;
    const gid_t *groups;       /* supplementary groups, from getgrouplist() */
    int ngroups;
    const char *user, *home, *runtime_dir;
    const char *secret1;       /* the password, or the old one */
    size_t len1;
    const char *secret2;       /* the new password (change), or NULL */
    size_t len2;
    int wait_ms;               /* 0: don't wait for the helper; otherwise up to this long */
};

/*
 * Start the helper. Returns 0 when it was started (and, with wait_ms, exited
 * with status 0 in time), -1 otherwise. Async-signal-safe after fork: every
 * allocation happens before.
 */
int ferrix_handoff_run(const struct ferrix_handoff *h);

#ifdef __cplusplus
}
#endif
#endif
