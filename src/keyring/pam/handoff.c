#define _GNU_SOURCE
#include "handoff.h"

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int write_all(int fd, const char *p, size_t n)
{
    while (n) {
        ssize_t w = write(fd, p, n);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return -1;
        p += w;
        n -= (size_t)w;
    }
    return 0;
}

int ferrix_handoff_run(const struct ferrix_handoff *h)
{
    if (!h || !h->helper || !h->mode || !h->secret1 || !h->home || !h->user || !h->runtime_dir) return -1;

    /* Everything the children need is made now, before fork. */
    char env_home[4096], env_user[512], env_logname[512], env_runtime[4096];
    if (snprintf(env_home, sizeof env_home, "HOME=%s", h->home) >= (int)sizeof env_home
        || snprintf(env_user, sizeof env_user, "USER=%s", h->user) >= (int)sizeof env_user
        || snprintf(env_logname, sizeof env_logname, "LOGNAME=%s", h->user) >= (int)sizeof env_logname
        || snprintf(env_runtime, sizeof env_runtime, "XDG_RUNTIME_DIR=%s", h->runtime_dir) >= (int)sizeof env_runtime)
        return -1;
    char env_path[] = "PATH=/usr/bin:/bin";
    char env_lang[] = "LANG=C.UTF-8";
    char *const envp[] = {env_home, env_user, env_logname, env_runtime, env_path, env_lang, NULL};
    char arg_flag[] = "--pam-helper";
    char *const argv[] = {(char *)h->helper, arg_flag, (char *)h->mode, NULL};

    int data[2];
    if (pipe2(data, O_CLOEXEC) != 0) return -1;

    pid_t child = fork();
    if (child < 0) {
        close(data[0]);
        close(data[1]);
        return -1;
    }
    if (child == 0) {
        /* From here on only async-signal-safe calls: the login manager may
           have threads. Detach: the middle child exits at once and the
           grandchild is reparented, so nobody waits for it. */
        if (h->wait_ms == 0) {
            pid_t grand = fork();
            if (grand < 0) _exit(1);
            if (grand > 0) _exit(0);
            setsid();
        }
        /* Restore default signal handling the login manager may have changed. */
        struct sigaction dfl;
        memset(&dfl, 0, sizeof dfl);
        dfl.sa_handler = SIG_DFL;
        for (int sig = 1; sig < 32; ++sig)
            if (sig != SIGKILL && sig != SIGSTOP) sigaction(sig, &dfl, NULL);
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, NULL);

        /* Become the user for good: groups, then gid, then uid (all three). */
        if (geteuid() == 0) {
            if (setgroups((size_t)h->ngroups, h->groups) != 0) _exit(10);
            if (setresgid(h->gid, h->gid, h->gid) != 0) _exit(11);
            if (setresuid(h->uid, h->uid, h->uid) != 0) _exit(12);
        }
        uid_t r, e, s;
        if (getresuid(&r, &e, &s) != 0 || r != h->uid || e != h->uid || s != h->uid) _exit(13);
        /* Changing ids already made us non-dumpable; say so anyway. */
        prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);

        /* A pipe holds 64 KiB, far more than a password: this can't block. */
        if (write_all(data[1], h->secret1, h->len1) != 0) _exit(14);
        if (h->secret2 && (write_all(data[1], "", 1) != 0 || write_all(data[1], h->secret2, h->len2) != 0)) _exit(14);
        close(data[1]);
        if (dup2(data[0], 0) != 0) _exit(15);
        int null = open("/dev/null", O_RDWR | O_CLOEXEC);
        if (null >= 0) {
            dup2(null, 1);
            dup2(null, 2);
        }
        /* Nothing else of the login manager's leaks into the helper. */
        close_range(3, ~0U, 0);
        execve(h->helper, argv, envp);
        _exit(127);
    }
    close(data[0]);
    close(data[1]);

    /* The middle child (or the helper itself, with wait_ms) */
    int status = 0;
    long waited = 0;
    const long limit = h->wait_ms > 0 ? h->wait_ms : 5000;
    for (;;) {
        pid_t w = waitpid(child, &status, WNOHANG);
        if (w == child) break;
        if (w < 0 && errno != EINTR) return errno == ECHILD ? 0 : -1;   /* reaped by the login manager */
        if (waited >= limit) return -1;   /* still running: leave it, it has its own timeouts */
        struct timespec ts = {0, 20 * 1000 * 1000};
        nanosleep(&ts, NULL);
        waited += 20;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : -1;
}
