// ferrix-dictionary: Ferrix Dictionary. English meanings, examples, similar
// words, opposites, word families and Webster's 1913, from dictionaries on
// this computer; other languages from FreeDict add-ons; Wiktionary (through
// ferrix-dictionary-fetch, sealed) for words not found here, unless off.
//
//   ferrix-dictionary [WORD]            the window (one per session), at WORD
//   ferrix-dictionary --page PAGE       settings, search
//   ferrix-dictionary --demo WHAT       a page or state, for pictures (Main.qml's demo())
//
// Session bus: org.ferrix.Dictionary /org/ferrix/Dictionary, interface
// org.ferrix.Dictionary: Show(s page), LookUp(s word) (the shell's Look up card)
#include "appactivation.h"
#include "dictapp.h"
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

class DictionaryBus : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ferrix.Dictionary")
  public:
    QObject *window = nullptr;
  public slots:
    void Show(const QString &page)
    {
        if (!window) return;
        if (!page.isEmpty()) QMetaObject::invokeMethod(window, "showPage", Q_ARG(QVariant, page));
        QMetaObject::invokeMethod(window, "bringForward");
    }
    void LookUp(const QString &word)
    {
        if (!window) return;
        QMetaObject::invokeMethod(window, "lookUp", Q_ARG(QVariant, word.left(80)));
    }
};

int main(int argc, char *argv[])
{
    const bool noDisplay = qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM");
    if (noDisplay) qputenv("QT_QPA_PLATFORM", "offscreen");
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-dictionary");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Ferrix Dictionary"));
    app.setDesktopFileName("org.ferrix.Dictionary");
    QIcon::setFallbackThemeName("Adwaita");

    QCommandLineParser parser;
    parser.setApplicationDescription("Words: meanings, similar words, word families and Webster's 1913, on this computer");
    parser.addHelpOption();
    parser.addOptions({{"page", "Open this page: settings, search", "page"},
                       {"demo", "A page or state, for pictures", "what"}});
    parser.addPositionalArgument("word", "The word to show");
    parser.process(app);
    const QString page = parser.value("page");
    const QString word = parser.positionalArguments().join(u' ').left(80);

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.interface()->isServiceRegistered("org.ferrix.Dictionary")) {
        ferrix::activateRunning("org.ferrix.Dictionary", "/org/ferrix/Dictionary");
        QDBusMessage m = word.isEmpty()
            ? QDBusMessage::createMethodCall("org.ferrix.Dictionary", "/org/ferrix/Dictionary", "org.ferrix.Dictionary", "Show")
            : QDBusMessage::createMethodCall("org.ferrix.Dictionary", "/org/ferrix/Dictionary", "org.ferrix.Dictionary", "LookUp");
        m.setArguments({word.isEmpty() ? page : word});
        bus.call(m, QDBus::Block, 3000);
        return 0;
    }
    if (noDisplay) {
        std::fprintf(stderr, "ferrix-dictionary: no display; start it in a Ferrix session\n");
        return 1;
    }

    DictApp::instance();
    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.loadFromModule("Ferrix.Dictionary", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    QObject *win = engine.rootObjects().first();
    if (!word.isEmpty()) QMetaObject::invokeMethod(win, "lookUp", Q_ARG(QVariant, word));
    if (!page.isEmpty()) QMetaObject::invokeMethod(win, "showPage", Q_ARG(QVariant, page));
    if (const QString demo = parser.value("demo"); !demo.isEmpty())
        QTimer::singleShot(300, win, [win, demo] { QMetaObject::invokeMethod(win, "demo", Q_ARG(QVariant, demo)); });
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();

    DictionaryBus object;
    object.window = win;
    if (bus.isConnected()) {
        new ferrix::AppActivation(&object);
        bus.registerObject("/org/ferrix/Dictionary", &object, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAdaptors);
        bus.registerService("org.ferrix.Dictionary");
    }
    return app.exec();
}

#include "main.moc"
