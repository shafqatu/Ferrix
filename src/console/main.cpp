// ferrix-console: the system's logs in plain words, and crash reports.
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
    if (bus.isConnected() && !bus.registerService("org.ferrix.Console")) return 0;   // already open

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.loadFromModule("Ferrix.Console", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
