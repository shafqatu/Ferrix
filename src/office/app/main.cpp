// ferrix-office: Ferrix Office. Ferrix's home for documents, spreadsheets and
// presentations: recent files as their first pages, templates, getting the
// editor (LibreOffice, a signed add-on fetched the first time someone edits),
// and the safe viewer, where files from Mail, the web and plugged-in drives
// open read-only first, drawn by Ferrix's sealed reader.
//
//   ferrix-office                         the window (one per session)
//   ferrix-office FILE…                   open these (a stranger's file: read-only first)
//   ferrix-office --read-only FILE        the safe viewer, whoever's file it is (Open with)
//   ferrix-office --templates             the templates
//   ferrix-office --new writer|calc|impress  a new document (getting the editor first, if need be)
//   ferrix-office --demo WHAT             pictures of a state (Main.qml's demo())
//
// Session bus: org.ferrix.Office /org/ferrix/Office, org.ferrix.Office: Open(s), View(s), Show(s page), New(s kind)
#include "appactivation.h"
#include "ferrixapp.h"
#include "fullframes.h"
#include "officeapp.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QTimer>
#include <QUrl>

#include <cstdio>

class OfficeBus : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ferrix.Office")
  public:
    QObject *window = nullptr;
  public slots:
    void Open(const QString &path) { call("openFile", path); }
    void View(const QString &path) { call("viewFile", path); }
    void Show(const QString &page) { call("showPage", page); }
    void New(const QString &kind) { call("newDocument", kind); }

  private:
    void call(const char *fn, const QString &arg)
    {
        if (!window) return;
        QMetaObject::invokeMethod(window, fn, Q_ARG(QVariant, arg));
        QMetaObject::invokeMethod(window, "bringForward");
    }
};

int main(int argc, char *argv[])
{
    const bool noDisplay = qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM");
    if (noDisplay) qputenv("QT_QPA_PLATFORM", "offscreen");
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-office");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Ferrix Office"));
    app.setDesktopFileName("org.ferrix.Office");
    QIcon::setFallbackThemeName("Adwaita");

    QCommandLineParser parser;
    parser.setApplicationDescription("Ferrix Office");
    parser.addHelpOption();
    parser.addOptions({{"read-only", "Open the files in the safe viewer"}, {"templates", "Show the templates"},
                       {"new", "A new document: writer, calc or impress", "kind"},
                       {"demo", "Pictures of a state", "what"}});
    parser.addPositionalArgument("files", "Office files to open");
    parser.process(app);
    QStringList files;
    for (QString f : parser.positionalArguments()) {
        if (f.startsWith(QLatin1String("file:"))) f = QUrl(f).toLocalFile();
        files << QFileInfo(f).absoluteFilePath();
    }
    const bool readOnly = parser.isSet("read-only");
    const QString demo = parser.value("demo");

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (demo.isEmpty() && bus.isConnected() && bus.interface()->isServiceRegistered("org.ferrix.Office")) {
        ferrix::activateRunning("org.ferrix.Office", "/org/ferrix/Office");
        for (const QString &f : files) {
            QDBusMessage m = QDBusMessage::createMethodCall("org.ferrix.Office", "/org/ferrix/Office", "org.ferrix.Office", readOnly ? "View" : "Open");
            m.setArguments({f});
            bus.call(m, QDBus::Block, 3000);
        }
        if (parser.isSet("new")) {
            QDBusMessage m = QDBusMessage::createMethodCall("org.ferrix.Office", "/org/ferrix/Office", "org.ferrix.Office", "New");
            m.setArguments({parser.value("new")});
            bus.call(m, QDBus::Block, 3000);
        } else if (files.isEmpty()) {
            QDBusMessage m = QDBusMessage::createMethodCall("org.ferrix.Office", "/org/ferrix/Office", "org.ferrix.Office", "Show");
            m.setArguments({parser.isSet("templates") ? QStringLiteral("templates") : QStringLiteral("home")});
            bus.call(m, QDBus::Block, 3000);
        }
        return 0;
    }
    if (noDisplay && demo.isEmpty()) {
        std::fprintf(stderr, "ferrix-office: no display; start it in a Ferrix session\n");
        return 1;
    }

    OfficeApp *office = OfficeApp::instance();
    office->setDemo(demo);
    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    qmlRegisterSingletonInstance("Ferrix.Office", 1, 0, "Office", office);
    engine.addImageProvider(QStringLiteral("officepage"), new OfficePageProvider);
    engine.addImageProvider(QStringLiteral("officethumb"), new OfficeThumbProvider);
    engine.loadFromModule("Ferrix.Office", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    QObject *win = engine.rootObjects().first();
    if (parser.isSet("templates")) QMetaObject::invokeMethod(win, "showPage", Q_ARG(QVariant, QStringLiteral("templates")));
    if (parser.isSet("new")) QMetaObject::invokeMethod(win, "newDocument", Q_ARG(QVariant, parser.value("new")));
    for (const QString &f : files) QMetaObject::invokeMethod(win, readOnly ? "viewFile" : "openFile", Q_ARG(QVariant, f));
    if (!demo.isEmpty()) QTimer::singleShot(600, win, [win, demo] { QMetaObject::invokeMethod(win, "demo", Q_ARG(QVariant, demo)); });
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();

    OfficeBus object;
    object.window = win;
    if (bus.isConnected() && demo.isEmpty()) {
        auto *activation = new ferrix::AppActivation(&object);
        activation->onOpen = [win](const QStringList &uris) {
            for (const QString &u : uris)
                QMetaObject::invokeMethod(win, "openFile", Q_ARG(QVariant, u.startsWith("file:") ? QUrl(u).toLocalFile() : u));
        };
        bus.registerObject("/org/ferrix/Office", &object, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAdaptors);
        bus.registerService("org.ferrix.Office");
    }
    return app.exec();
}

#include "main.moc"
