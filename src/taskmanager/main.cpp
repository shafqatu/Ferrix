// ferrix-task-manager: what runs on this computer, how busy it is, and the
// system's services. One window per session.
#include "appactivation.h"
#include "ferrixapp.h"
#include "fullframes.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

int main(int argc, char *argv[])
{
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-task-manager");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Task Manager"));
    app.setDesktopFileName("org.ferrix.TaskManager");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QDBusConnection bus = QDBusConnection::sessionBus();
    // Already open: that window comes forward with this start's token (src/common/appactivation.h)
    if (bus.isConnected() && !ferrix::claimOrActivate("org.ferrix.TaskManager", "/org/ferrix/TaskManager")) return 0;

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.loadFromModule("Ferrix.TaskManager", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
