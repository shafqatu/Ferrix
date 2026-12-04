// ferrix-console: the system's logs in plain words, and crash reports.
#include "appactivation.h"
#include "ferrixapp.h"
#include "fullframes.h"

#include <QDBusConnection>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-console");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Console"));
    app.setDesktopFileName("org.ferrix.Console");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QDBusConnection bus = QDBusConnection::sessionBus();
    // Already open: that window comes forward with this start's token (src/common/appactivation.h)
    if (bus.isConnected() && !ferrix::claimOrActivate("org.ferrix.Console", "/org/ferrix/Console")) return 0;

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.loadFromModule("Ferrix.Console", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
