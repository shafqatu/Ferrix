// ferrix-updated: Ferrix's update service (see updated.h). Runs as root,
// started by systemd (ferrix-updated.service) on sealed Ferrix.
#include "updated.h"

#include <QCoreApplication>
#include <QSocketNotifier>

#include <csignal>
#include <sys/socket.h>
#include <unistd.h>

namespace {
int g_signalFd[2] = {-1, -1};
void onSignal(int) { const char c = 1; (void)!::write(g_signalFd[0], &c, 1); }
}   // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-updated"));

    ::socketpair(AF_UNIX, SOCK_STREAM, 0, g_signalFd);
    QSocketNotifier notifier(g_signalFd[1], QSocketNotifier::Read);
    QObject::connect(&notifier, &QSocketNotifier::activated, &app, [] {
        char c;
        (void)!::read(g_signalFd[1], &c, 1);
        QCoreApplication::quit();
    });
    std::signal(SIGTERM, onSignal);
    std::signal(SIGINT, onSignal);

    Updates updates;
    if (!updates.start()) return 1;
    return app.exec();
}
