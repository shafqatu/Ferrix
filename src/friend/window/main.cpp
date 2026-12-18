// SPDX-License-Identifier: GPL-3.0-or-later
// ferrix-friend: the windows of "Get help from a friend" (../CONTRACT.md).
//   ferrix-friend              asks the desktop to open "Get help from a friend"
//   ferrix-friend --asked      that window, started by the desktop with its socket
//   ferrix-friend --give       "Help a friend"
#include "activation.h"
#include "askedapp.h"
#include "ferrixapp.h"
#include "fullframes.h"
#include "giveapp.h"
#include "pictures.h"
#include "themeicon.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>

#include <cstdio>

int main(int argc, char *argv[])
{
    const QByteArray first = argc > 1 ? argv[1] : "";
    const QString sample = qEnvironmentVariable("FERRIX_FRIEND_SAMPLE");
    const bool asked = first == "--asked", give = first == "--give";
    if (argc > 2 || (argc == 2 && !asked && !give)) {
        std::fprintf(stderr, "usage: ferrix-friend [--give]\n");
        return 2;
    }
    if (asked && !AskedApp::takeSocket() && sample.isEmpty()) {
        std::fprintf(stderr, "ferrix-friend --asked is started by the desktop only\n");
        return 2;
    }
    if (argc == 1) {
        QCoreApplication app(argc, argv);
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.ferrix.Shell"), QStringLiteral("/org/ferrix/Shell"), QStringLiteral("org.ferrix.Shell"), QStringLiteral("HelpFromAFriend"));
        const QDBusMessage r = QDBusConnection::sessionBus().call(m, QDBus::Block, 5000);
        if (r.type() != QDBusMessage::ErrorMessage) return 0;
        std::fprintf(stderr, "ferrix-friend: the desktop doesn't answer: %s\n", qPrintable(r.errorMessage()));
        return 1;
    }

    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-friend"));
    app.setOrganizationName(QStringLiteral("Ferrix"));
    app.setApplicationDisplayName(asked ? QObject::tr("Get help from a friend") : QObject::tr("Help a friend"));
    app.setDesktopFileName(asked ? QStringLiteral("org.ferrix.Friend") : QStringLiteral("org.ferrix.FriendGive"));
    QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));
    QIcon::setThemeName(QStringLiteral("Papirus"));
    ferrix::useActivationTokens();
    AskedApp::setSample(sample);
    GiveApp::setSample(sample);

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.addImageProvider(QStringLiteral("themeicon"), new ferrix::ThemeIconProvider);
    engine.addImageProvider(QStringLiteral("friendpicture"), new friendpictures::Provider);
    engine.loadFromModule("Ferrix.Friend", asked ? "AskedMain" : "GiveMain");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
