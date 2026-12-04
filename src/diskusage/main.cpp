// ferrix-disk-usage: what fills the disk, and ways to free space.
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
    app.setApplicationName("ferrix-disk-usage");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Disk Usage"));
    app.setDesktopFileName("org.ferrix.DiskUsage");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QDBusConnection bus = QDBusConnection::sessionBus();
    // Already open: that window comes forward with this start's token (src/common/appactivation.h)
    if (bus.isConnected() && !ferrix::claimOrActivate("org.ferrix.DiskUsage", "/org/ferrix/DiskUsage")) return 0;

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.loadFromModule("Ferrix.DiskUsage", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
