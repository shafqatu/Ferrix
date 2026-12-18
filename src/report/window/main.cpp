// SPDX-License-Identifier: GPL-3.0-or-later
// ferrix-report: the professor's weekly report (../CONTRACT.md).
//   ferrix-report                        the newest week
//   ferrix-report 2026-W52 [--look ID]   a week, or one thing in it
//   ferrix-report --weeks                the earlier weeks
//   ferrix-report --how                  how the report is made
#include "activation.h"
#include "ferrixapp.h"
#include "fullframes.h"
#include "reportapp.h"
#include "themeicon.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>

#include <cstdio>

int main(int argc, char *argv[])
{
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-report"));
    app.setOrganizationName(QStringLiteral("Ferrix"));
    app.setApplicationDisplayName(QObject::tr("Weekly report"));
    app.setDesktopFileName(QStringLiteral("org.ferrix.WeeklyReport"));
    QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));
    QIcon::setThemeName(QStringLiteral("Papirus"));
    ferrix::useActivationTokens();

    const QStringList args = app.arguments().mid(1);
    for (qsizetype i = 0; i < args.size(); ++i) {
        const QString &a = args.at(i);
        if (a == QLatin1String("--look")) { ++i; continue; }
        if (a == QLatin1String("--weeks") || a == QLatin1String("--how") || weekly::Week::fromKey(a).valid()) continue;
        std::fprintf(stderr, "usage: ferrix-report [YYYY-Wnn [--look ID] | --weeks | --how]\n");
        return 2;
    }

    // One window: a later start hands it what it wants to see
    const QString service = QStringLiteral("org.ferrix.WeeklyReport"), path = QStringLiteral("/org/ferrix/WeeklyReport");
    QDBusConnection bus = QDBusConnection::sessionBus();
    const bool alone = qEnvironmentVariableIsSet("FERRIX_SNAPSHOT") || !bus.isConnected();
    if (!alone && bus.interface() && bus.interface()->isServiceRegistered(service)) {
        QDBusMessage m = QDBusMessage::createMethodCall(service, path, QStringLiteral("org.ferrix.WeeklyReport1"), QStringLiteral("Show"));
        m << args << qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
        if (bus.call(m, QDBus::Block, 3000).type() == QDBusMessage::ReplyMessage) return 0;
    }

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.addImageProvider(QStringLiteral("themeicon"), new ferrix::ThemeIconProvider);
    ReportApp *report = ReportApp::create(&engine, nullptr);
    report->start(args);
    if (!alone) {
        bus.registerObject(path, report, QDBusConnection::ExportScriptableSlots);
        bus.registerService(service);
    }
    engine.loadFromModule("Ferrix.Report", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
