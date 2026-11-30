// ferrix-files: the Ferrix file manager.
#include "ferrixapp.h"
#include "fullframes.h"
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-files");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Files"));
    // The app id Wayfire sees: the frame plugin gives org.ferrix.* windows
    // the theme's outline, shadow and resize margin around their own title area.
    app.setDesktopFileName("org.ferrix.Files");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.loadFromModule("Ferrix.Files", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    return app.exec();
}
