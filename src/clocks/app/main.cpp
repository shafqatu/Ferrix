// ferrix-clocks: Ferrix Clocks. Alarms (that ring over Do Not Disturb and the
// lock screen and wake the computer from sleep), timers, a stopwatch with
// laps, world clocks. The window only shows and changes them: the agent
// (ferrix-clocks-agent) keeps and rings them while the window is closed.
//
//   ferrix-clocks                    the window (one per session)
//   ferrix-clocks --page PAGE        alarms, timers, stopwatch, world, wake, new-alarm, new-timer
//   ferrix-clocks --demo WHAT        with the sample, for pictures (FERRIX_CLOCKS_SAMPLE=1)
//
// Session bus: org.ferrix.Clocks /org/ferrix/Clocks, interface org.ferrix.Clocks: Show(s page)
#include "appactivation.h"
#include "clocksapp.h"
#include "ferrixapp.h"
#include "fullframes.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QTimer>

#include <cstdio>

class ClocksBus : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ferrix.Clocks")
  public:
    QObject *window = nullptr;
  public slots:
    void Show(const QString &page)
    {
        if (!window) return;
        QMetaObject::invokeMethod(window, "showPage", Q_ARG(QVariant, page));
        QMetaObject::invokeMethod(window, "bringForward");
    }
};

int main(int argc, char *argv[])
{
    const bool noDisplay = qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM");
    if (noDisplay) qputenv("QT_QPA_PLATFORM", "offscreen");
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-clocks");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Ferrix Clocks"));
    app.setDesktopFileName("org.ferrix.Clocks");
    QIcon::setFallbackThemeName("Adwaita");

    QCommandLineParser parser;
    parser.setApplicationDescription("Alarms, timers, a stopwatch and world clocks");
    parser.addHelpOption();
    parser.addOptions({{"page", "Open this page", "page"}, {"demo", "With the sample: pictures of a state", "what"}});
    parser.process(app);
    const QString page = parser.value("page");

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.interface()->isServiceRegistered("org.ferrix.Clocks")) {
        ferrix::activateRunning("org.ferrix.Clocks", "/org/ferrix/Clocks");
        QDBusMessage m = QDBusMessage::createMethodCall("org.ferrix.Clocks", "/org/ferrix/Clocks", "org.ferrix.Clocks", "Show");
        m.setArguments({page});
        bus.call(m, QDBus::Block, 3000);
        return 0;
    }
    if (noDisplay) {
        std::fprintf(stderr, "ferrix-clocks: no display; start it in a Ferrix session\n");
        return 1;
    }

    ClocksApp::instance();
    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.loadFromModule("Ferrix.Clocks", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    QObject *win = engine.rootObjects().first();
    if (!page.isEmpty()) QMetaObject::invokeMethod(win, "showPage", Q_ARG(QVariant, page));
    if (const QString demo = parser.value("demo"); !demo.isEmpty() && ClocksApp::instance()->sample())
        QTimer::singleShot(300, win, [win, demo] { QMetaObject::invokeMethod(win, "demo", Q_ARG(QVariant, demo)); });
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();

    ClocksBus object;
    object.window = win;
    if (bus.isConnected()) {
        new ferrix::AppActivation(&object);
        bus.registerObject("/org/ferrix/Clocks", &object, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAdaptors);
        bus.registerService("org.ferrix.Clocks");
    }
    return app.exec();
}

#include "main.moc"
