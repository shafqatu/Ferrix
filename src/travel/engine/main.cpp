// SPDX-License-Identifier: GPL-3.0-or-later
// ferrix-travel-engine: travel mode, window or not (engine.h, ../CONTRACT.md).
//   (nothing)   org.ferrix.Travel on the session bus
//   --sign-in   at sign-in while there's a trip: tells the one above, and leaves
#include "engine.h"

#include "../../capture/trust.hpp"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>

#include <QSocketNotifier>

#include <csignal>
#include <fcntl.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    // (Not "undumpable": the keyring couldn't tell then that it's this program asking. No core
    // dumps: the unit's LimitCORE. Attaching to it: ptrace_scope.)
    ::signal(SIGPIPE, SIG_IGN);
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-travel-engine"));
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (app.arguments().contains(QStringLiteral("--sign-in"))) {
        const QDBusMessage r = bus.call(QDBusMessage::createMethodCall(QStringLiteral("org.ferrix.Travel"), QStringLiteral("/org/ferrix/Travel"), QStringLiteral("org.ferrix.Travel1"),
                                                                       QStringLiteral("SignIn")), QDBus::Block, 30000);
        return r.type() == QDBusMessage::ErrorMessage;
    }
    // Recognised after an add-on has joined /usr too (src/capture/trust.hpp)
    for (const char *p : {"/usr/bin/ferrix-travel", "/usr/bin/ferrix-control-panel"}) ferrix_trust::remember_system_file(p);
    Engine engine;
    if (!bus.registerObject(QStringLiteral("/org/ferrix/Travel"), &engine, QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals)
        || !bus.registerService(QStringLiteral("org.ferrix.Travel"))) {
        qWarning("ferrix-travel-engine: the session bus: %s", qPrintable(bus.lastError().message()));
        return 1;
    }
    // Ended with the session: what programs wrote as they closed is looked at once more (~Engine)
    int ends[2] = {-1, -1};
    if (::pipe2(ends, O_CLOEXEC | O_NONBLOCK) == 0) {
        static int to = ends[1];
        auto *ended = new QSocketNotifier(ends[0], QSocketNotifier::Read, &app);
        QObject::connect(ended, &QSocketNotifier::activated, &app, &QCoreApplication::quit);
        for (int s : {SIGTERM, SIGINT, SIGHUP}) ::signal(s, [](int) { const char c = 1; (void)!::write(to, &c, 1); });
    }
    return app.exec();
}
