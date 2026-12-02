// ferrix-files: the Ferrix file manager.
#include "ferrixapp.h"
#include "fullframes.h"
#include "themeicon.h"
#include "thumbnails.h"
#include "quicklook.h"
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
    // Apps' icons in Applications, and the generic one for packages without their own
    engine.addImageProvider("themeicon", new ferrix::ThemeIconProvider);
    // Previews of pictures and PDFs (image://thumb/…)
    engine.addImageProvider("thumb", new ThumbnailProvider);
    engine.addImageProvider("page", new PageProvider);   // Quick Look's PDF pages
    engine.loadFromModule("Ferrix.Files", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
