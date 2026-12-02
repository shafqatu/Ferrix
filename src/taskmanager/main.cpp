// ferrix-task-manager: what runs on this computer, how busy it is, and the
// system's services. One window per session.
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

    // Already open: let that window be the one
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && !bus.registerService("org.ferrix.TaskManager")) return 0;

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.loadFromModule("Ferrix.TaskManager", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
