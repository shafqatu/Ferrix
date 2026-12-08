// ferrix-weather: Ferrix Weather. Today, the next 24 hours, nine days, rain
// and wind, official warnings, for places from the list on this computer.
// Forecasts from MET Norway (CC BY 4.0); this window never goes online itself
// (ferrix-weather-fetch does, behind its walls).
//
//   ferrix-weather                  the window (one per session)
//   ferrix-weather --page PAGE      today, week, rain, warning, add, settings
//   ferrix-weather --demo WHAT      a page or state, for pictures (see Main.qml's demo())
//
// Session bus: org.ferrix.Weather /org/ferrix/Weather, interface org.ferrix.Weather: Show(s page)
#include "appactivation.h"
#include "ferrixapp.h"
#include "fullframes.h"
#include "weatherapp.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QTimer>

#include <cstdio>

class WeatherBus : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ferrix.Weather")
  public:
    QObject *window = nullptr;
  public slots:
    void Show(const QString &page)
    {
        if (!window) return;
        if (!page.isEmpty()) QMetaObject::invokeMethod(window, "showPage", Q_ARG(QVariant, page));
        QMetaObject::invokeMethod(window, "bringForward");
    }
};

int main(int argc, char *argv[])
{
    const bool noDisplay = qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM");
    if (noDisplay) qputenv("QT_QPA_PLATFORM", "offscreen");
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-weather");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Ferrix Weather"));
    app.setDesktopFileName("org.ferrix.Weather");
    QIcon::setFallbackThemeName("Adwaita");

    QCommandLineParser parser;
    parser.setApplicationDescription("The weather for your places, from MET Norway");
    parser.addHelpOption();
    parser.addOptions({{"page", "Open this page: today, week, rain, warning, add, settings", "page"},
                       {"demo", "A page or state, for pictures", "what"}});
    parser.process(app);
    const QString page = parser.value("page");

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.interface()->isServiceRegistered("org.ferrix.Weather")) {
        ferrix::activateRunning("org.ferrix.Weather", "/org/ferrix/Weather");
        QDBusMessage m = QDBusMessage::createMethodCall("org.ferrix.Weather", "/org/ferrix/Weather", "org.ferrix.Weather", "Show");
        m.setArguments({page});
        bus.call(m, QDBus::Block, 3000);
        return 0;
    }
    if (noDisplay) {
        std::fprintf(stderr, "ferrix-weather: no display; start it in a Ferrix session\n");
        return 1;
    }

    WeatherApp::instance();
    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.loadFromModule("Ferrix.Weather", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    QObject *win = engine.rootObjects().first();
    if (!page.isEmpty()) QMetaObject::invokeMethod(win, "showPage", Q_ARG(QVariant, page));
    if (const QString demo = parser.value("demo"); !demo.isEmpty())
        QTimer::singleShot(300, win, [win, demo] { QMetaObject::invokeMethod(win, "demo", Q_ARG(QVariant, demo)); });
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();

    WeatherBus object;
    object.window = win;
    if (bus.isConnected()) {
        new ferrix::AppActivation(&object);
        bus.registerObject("/org/ferrix/Weather", &object, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAdaptors);
        bus.registerService("org.ferrix.Weather");
    }
    return app.exec();
}

#include "main.moc"
