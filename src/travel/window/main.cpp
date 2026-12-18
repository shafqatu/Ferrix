// SPDX-License-Identifier: GPL-3.0-or-later
// ferrix-travel: pack for a trip, and unpack again (../CONTRACT.md).
//   ferrix-travel             the next step: pack, or the pass while away
//   ferrix-travel --unpack    "Welcome home"
//   ferrix-travel --copy      a trip's copy from another computer, on a drive here
//   ferrix-travel --fetch     one file from what waits on a computer or in a cloud drive
#include "activation.h"
#include "ferrixapp.h"
#include "fullframes.h"
#include "themeicon.h"
#include "travelstart.h"

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>

#include <cstdio>

QString TravelStart::s_page;

int main(int argc, char *argv[])
{
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-travel"));
    app.setOrganizationName(QStringLiteral("Ferrix"));
    app.setApplicationDisplayName(QObject::tr("Travel"));
    app.setDesktopFileName(QStringLiteral("org.ferrix.Travel"));
    QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));
    QIcon::setThemeName(QStringLiteral("Papirus"));
    ferrix::useActivationTokens();
    for (const QString &a : app.arguments().mid(1)) {
        if (a == QLatin1String("--unpack")) TravelStart::s_page = QStringLiteral("home");
        else if (a == QLatin1String("--copy")) TravelStart::s_page = QStringLiteral("copy");
        else if (a == QLatin1String("--fetch")) TravelStart::s_page = QStringLiteral("inside");
        else if (a == QLatin1String("--pack")) TravelStart::s_page = QStringLiteral("new");
        else {
            std::fprintf(stderr, "usage: ferrix-travel [--pack | --unpack | --copy | --fetch]\n");
            return 2;
        }
    }

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.addImageProvider(QStringLiteral("themeicon"), new ferrix::ThemeIconProvider);
    engine.loadFromModule("Ferrix.Travel", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
