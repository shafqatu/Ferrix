// SPDX-License-Identifier: GPL-3.0-or-later
// ferrix-once-window: the windows of "Open it just this once" (oncewindow.h).
// Started by ferrix-once only.
#include "activation.h"
#include "ferrixapp.h"
#include "fullframes.h"
#include "oncewindow.h"
#include "themeicon.h"

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>

#include <cstdio>

int main(int argc, char *argv[])
{
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-once-window"));
    app.setOrganizationName(QStringLiteral("Ferrix"));
    app.setApplicationDisplayName(QObject::tr("Just this once"));
    app.setDesktopFileName(QStringLiteral("org.ferrix.Once"));
    QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));
    QIcon::setThemeName(QStringLiteral("Papirus"));
    ferrix::useActivationTokens();

    const QStringList args = app.arguments().mid(1);
    const QString mode = args.value(0), what = args.value(1);
    const bool byId = mode == QLatin1String("opening") || mode == QLatin1String("gone");
    if (what.isEmpty() || (mode != QLatin1String("ask") && !byId) || (byId && !ferrix::once::validId(what))) {
        std::fprintf(stderr, "usage: ferrix-once-window ask FILE|URL | opening ID | gone ID   (started by ferrix-once)\n");
        return 2;
    }
    OnceWindow::setStart(mode, what);

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.addImageProvider(QStringLiteral("themeicon"), new ferrix::ThemeIconProvider);
    engine.loadFromModule("Ferrix.Once", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
