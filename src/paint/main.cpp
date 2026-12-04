// ferrix-paint: Ferrix's painting app (canvas boards Paint and PaintMore).
// One copy runs, as the D-Bus service org.ferrix.Paint; a second start hands
// its pictures to the running copy and ends.
//
//   ferrix-paint                          a new picture
//   ferrix-paint PICTURE…                 the first picture; any others as layers on it
//   ferrix-paint --selftest DIR           checks of the engine without a screen (developers)
//   ferrix-paint --screenshot OUT.png --theme NAME [--dark] [--step STEP]
//                                         the window with the design's demo picture, offscreen
#include "app.h"
#include "appactivation.h"
#include "ferrixapp.h"
#include "images.h"
#include "selftest.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
#include <cstdio>

namespace
{
QString localPath(const QString &arg)
{
    return arg.startsWith(QLatin1String("file:")) ? QUrl(arg).toLocalFile() : QFileInfo(arg).absoluteFilePath();
}
}

int main(int argc, char *argv[])
{
    // The self-test and screenshots run without a screen
    for (int i = 1; i < argc; ++i) {
        const QByteArray a(argv[i]);
        if ((a == "--selftest" || a == "--screenshot") && !qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-paint"));
    app.setOrganizationName(QStringLiteral("Ferrix"));
    app.setApplicationDisplayName(QObject::tr("Paint"));
    // The app id Wayfire sees: the frame plugin gives org.ferrix.* windows
    // the theme's outline, shadow and resize margin around their own title area.
    app.setDesktopFileName(QStringLiteral("org.ferrix.Paint"));
    QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));
    QIcon::setThemeName(QStringLiteral("Papirus"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QObject::tr("Ferrix Paint"));
    parser.addHelpOption();
    const QCommandLineOption testOpt(QStringLiteral("selftest"), QObject::tr("Check the engine without a screen, writing pictures to a folder"), QStringLiteral("folder"));
    const QCommandLineOption shotOpt(QStringLiteral("screenshot"), QObject::tr("Draw the window with the demo picture to a PNG, offscreen"), QStringLiteral("file"));
    const QCommandLineOption themeOpt(QStringLiteral("theme"), QObject::tr("With --screenshot: the theme (Frosted, Glass, Gel, Unix Classic, Gray Classic, Mono)"), QStringLiteral("name"), QStringLiteral("Frosted"));
    const QCommandLineOption darkOpt(QStringLiteral("dark"), QObject::tr("With --screenshot: the theme's dark version"));
    const QCommandLineOption stepOpt(QStringLiteral("step"), QObject::tr("With --screenshot: Painting, Brushes, Layers, Tidy shapes, Selections, Adjust, Filters or New and save (or tool:NAME)"), QStringLiteral("step"), QStringLiteral("Painting"));
    parser.addOptions({testOpt, shotOpt, themeOpt, darkOpt, stepOpt});
    parser.addPositionalArgument(QStringLiteral("pictures"), QObject::tr("Pictures to open (.ora, PNG, JPEG, WebP)"), QStringLiteral("[pictures…]"));
    parser.process(app);

    if (parser.isSet(testOpt)) {
        Paint::PaintApp::setPersist(false);
        return Paint::runSelfTest(parser.value(testOpt));
    }

    const bool shot = parser.isSet(shotOpt);
    QStringList paths;
    for (const QString &arg : parser.positionalArguments()) paths << localPath(arg);

    // A copy is running: hand it the pictures
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!shot && bus.isConnected() && bus.interface()->isServiceRegistered(QStringLiteral("org.ferrix.Paint"))) {
        // The token from the person's click brings the open window forward
        ferrix::activateRunning(QStringLiteral("org.ferrix.Paint"), QStringLiteral("/org/ferrix/Paint"));
        QDBusInterface running(QStringLiteral("org.ferrix.Paint"), QStringLiteral("/org/ferrix/Paint"), QStringLiteral("org.ferrix.Paint"), bus);
        if (paths.isEmpty()) {
            running.call(QStringLiteral("Activate"));
            return 0;
        }
        return QDBusReply<bool>(running.call(QStringLiteral("Open"), paths)).value() ? 0 : 1;
    }

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.addImageProvider(QStringLiteral("paint"), new Paint::Images);
    engine.addImageProvider(QStringLiteral("paintfile"), new Paint::FileThumbs);
    Paint::PaintApp *paint = Paint::PaintApp::instance();
    if (shot) {
        Paint::PaintApp::setPersist(false);
        const QVariantMap demo{{"theme", parser.value(themeOpt)}, {"dark", parser.isSet(darkOpt)}, {"step", parser.value(stepOpt)}};
        paint->setDemo(demo);
        paint->setUpDemo(parser.value(stepOpt));
    } else {
        auto *service = new Paint::Service(paint);
        if (bus.isConnected() && !service->registerOnBus())
            std::fprintf(stderr, "ferrix-paint: couldn't take org.ferrix.Paint on the session bus\n");
        paint->start(paths);
    }
    engine.loadFromModule("Ferrix.Paint", "Main");
    if (engine.rootObjects().isEmpty()) return 1;

    if (shot) {
        const QString out = parser.value(shotOpt);
        QTimer::singleShot(qEnvironmentVariableIntValue("FERRIX_PAINT_SHOT_DELAY") > 0 ? qEnvironmentVariableIntValue("FERRIX_PAINT_SHOT_DELAY") : 2200, &app, [out] {
            int rc = 1;
            for (QWindow *w : QGuiApplication::topLevelWindows()) {
                if (auto *qw = qobject_cast<QQuickWindow *>(w); qw && qw->isVisible()) {
                    rc = qw->grabWindow().save(out) ? 0 : 1;
                    break;
                }
            }
            if (rc) std::fprintf(stderr, "ferrix-paint: couldn't save %s\n", qPrintable(out));
            QCoreApplication::exit(rc);
        });
    }
    ferrix::snapshotIfAsked();
    return app.exec();
}
