// SPDX-License-Identifier: GPL-3.0-or-later
// ferrix-viruscheck: "Check for viruses" (../CONTRACT.md).
//   ferrix-viruscheck PATH…    check these
//   ferrix-viruscheck          what should I check?
//   ferrix-viruscheck --how    how the virus check works
#include "activation.h"
#include "checkapp.h"
#include "ferrixapp.h"
#include "fullframes.h"
#include "themeicon.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QUrl>

#include <cstdio>

int main(int argc, char *argv[])
{
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-viruscheck"));
    app.setOrganizationName(QStringLiteral("Ferrix"));
    app.setApplicationDisplayName(QObject::tr("Check for viruses"));
    app.setDesktopFileName(QStringLiteral("org.ferrix.VirusCheck"));
    app.setQuitOnLastWindowClosed(false);                 // hidden, the check goes on
    QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));
    QIcon::setThemeName(QStringLiteral("Papirus"));
    ferrix::useActivationTokens();

    QStringList paths;
    bool how = false;
    for (const QString &a : app.arguments().mid(1)) {
        if (a == QLatin1String("--how")) {
            how = true;
            continue;
        }
        if (a.startsWith(QLatin1String("--"))) {
            std::fprintf(stderr, "usage: ferrix-viruscheck [--how] [PATH…]\n");
            return 2;
        }
        const QString path = a.startsWith(QLatin1String("file:")) ? QUrl(a).toLocalFile() : a;
        const QFileInfo info(path);
        if (!path.isEmpty() && info.exists()) paths << info.absoluteFilePath();
        else std::fprintf(stderr, "ferrix-viruscheck: %s isn't there\n", qPrintable(a));
    }
    // One that's checking this already, with its window away, comes back instead
    if (!how && qEnvironmentVariableIsEmpty("FERRIX_VIRUS_SAMPLE") && paths.size() <= 1) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.interface() && bus.interface()->isServiceRegistered(QStringLiteral("org.ferrix.VirusCheck"))) {
            QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.ferrix.VirusCheck"), QStringLiteral("/org/ferrix/VirusCheck"), QStringLiteral("org.ferrix.VirusCheck1"), QStringLiteral("Show"));
            m << paths.value(0) << qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
            const QDBusReply<bool> r = bus.call(m, QDBus::Block, 3000);
            if (r.isValid() && r.value()) return 0;
        }
    }
    CheckApp::setStart(paths, how);

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.addImageProvider(QStringLiteral("themeicon"), new ferrix::ThemeIconProvider);
    engine.loadFromModule("Ferrix.VirusCheck", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
