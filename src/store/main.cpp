// ferrix-store: Ferrix Store. Apps from Flathub (checked publishers; community
// apps behind a switch), each in its own walls, installed once for every
// account in /var/lib/flatpak.
//
//   ferrix-store                       the window (one per session)
//   ferrix-store --app ID              … on that app's page (also appstream://ID)
//   ferrix-store --page PAGE           discover, installed, updates, settings, or a category
//   ferrix-store --background          D-Bus activation: wait for ShowApp/Show
//
// Session bus: org.ferrix.Store /org/ferrix/Store, interface org.ferrix.Store:
//   ShowApp(s appId)   the app's page (the Installer's "Get it there")
//   Show(s page)       a page
#include "appactivation.h"
#include "ferrixapp.h"
#include "fullframes.h"
#include "store.h"
#include "themeicon.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QIcon>
#include <QNetworkDiskCache>
#include <QNetworkAccessManager>
#include <QQmlApplicationEngine>
#include <QQmlNetworkAccessManagerFactory>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <cstdio>

namespace
{
QString appIdFrom(QString s)
{
    s = s.trimmed();
    if (s.startsWith(QLatin1String("appstream://"))) s = s.mid(12);
    else if (s.startsWith(QLatin1String("appstream:"))) s = s.mid(10);
    while (s.endsWith(QLatin1Char('/'))) s.chop(1);
    if (s.endsWith(QLatin1String(".desktop"))) s.chop(8);
    return s;
}

// Screenshots come from Flathub's servers; kept on disk so pages open fast
class CachedNam : public QQmlNetworkAccessManagerFactory
{
  public:
    QNetworkAccessManager *create(QObject *parent) override
    {
        auto *nam = new QNetworkAccessManager(parent);
        auto *cache = new QNetworkDiskCache(nam);
        cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/pictures"));
        cache->setMaximumCacheSize(200 * 1024 * 1024);
        nam->setCache(cache);
        return nam;
    }
};
}

class StoreBus : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ferrix.Store")
  public:
    QObject *window = nullptr;
  public slots:
    void ShowApp(const QString &id) { store::Store::instance()->requestShow(appIdFrom(id)); }
    void Show(const QString &page)
    {
        if (window) QMetaObject::invokeMethod(window, "showPage", Q_ARG(QVariant, page));
        store::Store::instance()->requestShow(QString());
    }
};

int main(int argc, char *argv[])
{
    // Another start while the store runs (the Installer's "Get it there", a
    // link) hands over on the bus, even from somewhere without a display
    const bool noDisplay = qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM");
    if (noDisplay) qputenv("QT_QPA_PLATFORM", "offscreen");
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-store");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Ferrix Store"));
    app.setDesktopFileName("org.ferrix.Store");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QCommandLineParser parser;
    parser.setApplicationDescription("Apps from Flathub, each in its own walls");
    parser.addHelpOption();
    parser.addOptions({{"app", "Open this app's page", "id"}, {"page", "Open this page", "page"},
                       {"background", "Started by D-Bus: show only when asked"},
                       {"demo", "With the sample: risky:ID or remove:ID (pictures)", "what"}});
    parser.addPositionalArgument("url", "appstream://ID");
    parser.process(app);
    QString appId = appIdFrom(parser.value("app"));
    if (appId.isEmpty() && !parser.positionalArguments().isEmpty()) appId = appIdFrom(parser.positionalArguments().first());
    const QString page = parser.value("page");
    const bool background = parser.isSet("background");

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.interface()->isServiceRegistered("org.ferrix.Store")) {
        // The token from the person's click brings the open window forward
        ferrix::activateRunning("org.ferrix.Store", "/org/ferrix/Store");
        QDBusMessage m = QDBusMessage::createMethodCall("org.ferrix.Store", "/org/ferrix/Store", "org.ferrix.Store",
                                                        appId.isEmpty() ? "Show" : "ShowApp");
        m.setArguments({appId.isEmpty() ? page : appId});
        bus.call(m, QDBus::Block, 3000);
        return 0;
    }
    if (noDisplay) {
        std::fprintf(stderr, "ferrix-store: no display; start it in a Ferrix session\n");
        return 1;
    }

    store::Store::instance();
    QQmlApplicationEngine engine;
    CachedNam nam;
    engine.setNetworkAccessManagerFactory(&nam);
    ferrix::registerAppTypes(engine);
    engine.addImageProvider("themeicon", new ferrix::ThemeIconProvider);
    engine.loadFromModule("Ferrix.Store", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    QObject *win = engine.rootObjects().first();
    if (!page.isEmpty()) QMetaObject::invokeMethod(win, "showPage", Q_ARG(QVariant, page));
    if (!appId.isEmpty()) QMetaObject::invokeMethod(win, "openApp", Q_ARG(QVariant, appId));
    if (const QString demo = parser.value("demo"); !demo.isEmpty() && store::Store::instance()->sample())
        QTimer::singleShot(600, win, [win, demo] { QMetaObject::invokeMethod(win, "demo", Q_ARG(QVariant, demo)); });
    // Started by D-Bus for ShowApp: the call arrives right away and shows the window
    if (background) {
        win->setProperty("visible", false);
        QTimer::singleShot(4000, win, [win] { win->setProperty("visible", true); });
    }
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();

    StoreBus object;
    object.window = win;
    if (bus.isConnected()) {
        new ferrix::AppActivation(&object);   // org.freedesktop.Application: a second start's token
        bus.registerObject("/org/ferrix/Store", &object, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAdaptors);
        bus.registerService("org.ferrix.Store");
    }
    return app.exec();
}

#include "main.moc"
