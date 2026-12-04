// ferrix-downloads-bridge: the Ferrix Downloads add-on's native-messaging
// host. Firefox starts it (/usr/lib/mozilla/native-messaging-hosts/
// org.ferrix.downloads.json) when the add-on connects, talks to it on stdin
// and stdout, and closes stdin when the add-on goes away. It passes big
// downloads on to Ferrix Downloads (org.ferrix.Downloads on the session bus).
// It has no network code and logs nothing.
//
// Downloads takes a hand-over only from this program (by /proc/PID/exe) whose
// parent is Firefox, so the bridge makes the D-Bus calls itself, stays
// dumpable (other programs of the same user can't read /proc/PID/exe of a
// process that isn't), and refuses to run under anything but Firefox.
//
// Test builds (the ferrix-downloads-bridge-test target, never installed) also
// read FERRIX_DOWNLOADS_TEST_PARENT (the program to accept as the parent) and
// FERRIX_DOWNLOADS_TEST_TIMEOUT_MS (one call's wait; then no waiting for a
// slow start unless FERRIX_DOWNLOADS_TEST_WAIT_MS says how long). The
// installed program has none of them.
#include "bridge.h"
#include "framing.h"
#include "look.h"

#include <QCoreApplication>
#include <QString>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>

#ifndef FERRIX_FIREFOX_EXE
#define FERRIX_FIREFOX_EXE "/usr/lib/firefox-esr/firefox-esr"
#endif

namespace
{
constexpr const char *kAddonId = "downloads@ferrix";

void quiet(QtMsgType type, const QMessageLogContext &, const QString &)
{
    // Firefox copies a host's stderr into its Browser Console: say nothing.
    if (type == QtFatalMsg) std::abort();
}

QByteArray exeOf(pid_t pid)
{
    char path[64];
    std::snprintf(path, sizeof path, "/proc/%d/exe", int(pid));
    char target[4096];
    const ssize_t n = ::readlink(path, target, sizeof target - 1);
    return n > 0 ? QByteArray(target, qsizetype(n)) : QByteArray();
}

/** Our parent is Firefox's own program (or, after Firefox was updated while running, its replaced file). */
bool parentIsFirefox()
{
    QByteArray firefox = FERRIX_FIREFOX_EXE;
#ifdef FERRIX_DOWNLOADS_BRIDGE_TEST
    if (const char *test = std::getenv("FERRIX_DOWNLOADS_TEST_PARENT"); test && *test) firefox = test;
#endif
    const QByteArray parent = exeOf(::getppid());
    return !parent.isEmpty() && (parent == firefox || parent == firefox + " (deleted)");
}

int callTimeout()
{
#ifdef FERRIX_DOWNLOADS_BRIDGE_TEST
    if (const char *test = std::getenv("FERRIX_DOWNLOADS_TEST_TIMEOUT_MS"); test && std::atoi(test) > 0) return std::atoi(test);
#endif
    return ferrix::downloads::Bridge::kCallTimeoutMs;
}

int startWait()
{
#ifdef FERRIX_DOWNLOADS_BRIDGE_TEST
    if (const char *test = std::getenv("FERRIX_DOWNLOADS_TEST_WAIT_MS"); test && std::atoi(test) > 0) return std::atoi(test);
    if (const char *test = std::getenv("FERRIX_DOWNLOADS_TEST_TIMEOUT_MS"); test && std::atoi(test) > 0) return std::atoi(test);
#endif
    return ferrix::downloads::Bridge::kStartWaitMs;
}
}

int main(int argc, char *argv[])
{
    qInstallMessageHandler(quiet);
    if (::isatty(0) || ::isatty(1)) {
        std::fputs("ferrix-downloads-bridge: Firefox starts this for the Ferrix Downloads add-on; it isn't run by hand.\n", stderr);
        return 2;
    }
    // Firefox passes the host manifest's path and the id of the add-on that
    // connected. The manifest already allows only ours; check anyway.
    if (argc < 3 || std::strcmp(argv[2], kAddonId) != 0) return 2;
    if (!parentIsFirefox()) {
        std::fputs("ferrix-downloads-bridge: only Firefox (" FERRIX_FIREFOX_EXE ") may start this.\n", stderr);
        return 2;
    }

    // No core files (one could hold a site's cookies). This doesn't make the
    // process non-dumpable, which Downloads needs it not to be.
    const struct rlimit none{0, 0};
    ::setrlimit(RLIMIT_CORE, &none);
    std::signal(SIGPIPE, SIG_IGN);
    const int flags = ::fcntl(0, F_GETFL);
    if (flags < 0 || ::fcntl(0, F_SETFL, flags | O_NONBLOCK) < 0) return 1;

    QCoreApplication app(argc, argv);
    app.setApplicationName("ferrix-downloads-bridge");

    ferrix::downloads::Framing io(0, 1);
    ferrix::passwords::LookWatcher look;
    ferrix::downloads::Bridge bridge(io, look, callTimeout(), startWait());

    io.onMessage = [&bridge](QByteArray &json) { bridge.handle(json); };
    io.onOversized = [&bridge](quint32 length) { bridge.oversized(length); };
    io.onClosed = [&app] { app.quit(); };
    look.onChanged = [&bridge] { bridge.lookChanged(); };

    return app.exec();
}
