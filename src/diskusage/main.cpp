// ferrix-disk-usage (Disks): what fills the disk, ways to free space, and its parts.
// --parts [/dev/DISK] opens on the Parts tab.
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
    app.setApplicationDisplayName(QObject::tr("Disks"));
    app.setDesktopFileName("org.ferrix.DiskUsage");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QDBusConnection bus = QDBusConnection::sessionBus();
    // Already open: that window comes forward with this start's token (src/common/appactivation.h)
    if (bus.isConnected() && !ferrix::claimOrActivate("org.ferrix.DiskUsage", "/org/ferrix/DiskUsage")) return 0;

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    // --parts [/dev/DISK]: open on the Parts tab, at that disk
    const QStringList args = app.arguments();
    const int partsAt = args.indexOf(QStringLiteral("--parts"));
    QVariantMap initial{{QStringLiteral("tab"), partsAt > 0 ? QStringLiteral("parts") : QStringLiteral("space")}};
    if (partsAt > 0 && partsAt + 1 < args.size() && args.at(partsAt + 1).startsWith(QLatin1String("/dev/")))
        initial.insert(QStringLiteral("partsPath"), args.at(partsAt + 1));
    engine.setInitialProperties(initial);
    engine.loadFromModule("Ferrix.DiskUsage", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
