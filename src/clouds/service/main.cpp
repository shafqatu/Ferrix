// ferrix-clouds: cloud drives in Files (service.h). A user service
// (ferrix-clouds.service), started with the session when there are drives,
// and by its socket (ferrix-clouds.socket) when Files or Control Panel asks.
#include "service.h"

#include <QCoreApplication>
#include <QSocketNotifier>

#include <csignal>
#include <cstdio>
#include <sys/socket.h>
#include <unistd.h>

namespace
{
int g_signalPipe[2] = {-1, -1};
void onSignal(int) { const char c = 1; (void)!::write(g_signalPipe[1], &c, 1); }
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-clouds"));
    app.setOrganizationName(QStringLiteral("Ferrix"));

    // SIGTERM (systemd stopping the session): unmount cleanly first
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, g_signalPipe) == 0) {
        std::signal(SIGTERM, onSignal);
        std::signal(SIGINT, onSignal);
        auto *notifier = new QSocketNotifier(g_signalPipe[0], QSocketNotifier::Read, &app);
        QObject::connect(notifier, &QSocketNotifier::activated, &app, [&app] {
            char c;
            (void)!::read(g_signalPipe[0], &c, 1);
            app.quit();
        });
    }

    auto *service = new CloudsService(&app);
    QString error;
    if (!service->start(&error)) {
        std::fprintf(stderr, "ferrix-clouds: %s\n", qPrintable(error));
        return 1;
    }
    const int code = app.exec();
    delete service;   // stops rclone, which unmounts the drives
    return code;
}
