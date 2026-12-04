// ferrix-passwords: Ferrix Passwords, the password manager. Website logins,
// verification codes and secure notes, kept in the login keyring on this
// computer (src/keyring). Nothing leaves it except an export file locked with a
// passphrase the person chooses, for moving to a new install.
//
//   ferrix-passwords                       the window (one per session)
//   ferrix-passwords --view codes          open at a group: all, codes, notes, wifi, security, deleted
//   ferrix-passwords --view export         or a sheet: new, edit, export, import; or locked
//   ferrix-passwords --view all --select Gitforge --reveal     (for the design's states and snapshots)
//   ferrix-passwords "Passwords 30 Nov 2026.ferrixpasswords"  the Import sheet with that file
#include "appactivation.h"
#include "ferrixapp.h"
#include "fullframes.h"
#include "passwordsapp.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QUrl>

#include <sys/resource.h>

// org.ferrix.Passwords on the session bus: Show("export") from another start,
// Import(path) when an export file is opened from Files.
class PasswordsBus : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ferrix.Passwords")
  public slots:
    void Show(const QString &view) { PasswordsApp::instance()->requestShow(view); }
    void Import(const QString &path) { PasswordsApp::instance()->requestShow(QStringLiteral("import:") + path); }
};

int main(int argc, char *argv[])
{
    // No core dumps of a process that shows passwords. (Not PR_SET_DUMPABLE:
    // the keyring tells programs apart by /proc/PID/exe, which it can't read
    // for a non-dumpable process. systemd-coredump honours the limit too.)
    const rlimit noCore{0, 0};
    ::setrlimit(RLIMIT_CORE, &noCore);
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-passwords");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Passwords"));
    // The app id Wayfire sees: the frame plugin gives org.ferrix.* windows
    // the theme's outline, shadow and resize margin.
    app.setDesktopFileName("org.ferrix.Passwords");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QCommandLineParser parser;
    parser.setApplicationDescription("Your passwords, verification codes and secure notes, kept on this computer");
    parser.addHelpOption();
    const QCommandLineOption view("view", "Open at a group (all, codes, notes, wifi, security, deleted), a sheet (new, edit, export, import) or locked",
                                  "view");
    const QCommandLineOption select("select", "Select the item with this title", "title");
    const QCommandLineOption reveal("reveal", "Show the selected password (asks for the login password like the Show button)");
    const QCommandLineOption fill("fill", "Fill a sheet's fields with the design's made-up examples (for pictures of it)");
    const QCommandLineOption noUnlock("no-unlock", "Don't ask for the login password on start");
    parser.addOptions({view, select, reveal, fill, noUnlock});
    parser.addPositionalArgument("file", "A .ferrixpasswords export to import", "[file]");
    parser.process(app);
    QString startView = parser.value(view).toLower();
    // An export opened from Files: the Import sheet, with that file
    QString importFile;
    if (!parser.positionalArguments().isEmpty()) {
        const QString arg = parser.positionalArguments().constFirst();
        importFile = QFileInfo(arg.startsWith("file:") ? QUrl(arg).toLocalFile() : arg).absoluteFilePath();
        startView = QStringLiteral("import");
    }

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.interface()->isServiceRegistered("org.ferrix.Passwords")) {
        // The token from the person's click brings the open window forward
        ferrix::activateRunning("org.ferrix.Passwords", "/org/ferrix/Passwords");
        QDBusMessage m = QDBusMessage::createMethodCall("org.ferrix.Passwords", "/org/ferrix/Passwords", "org.ferrix.Passwords",
                                                        importFile.isEmpty() ? "Show" : "Import");
        m.setArguments({importFile.isEmpty() ? startView : importFile});
        bus.call(m, QDBus::Block, 3000);
        return 0;
    }

    PasswordsApp::setStart({{"view", startView},
                            {"importFile", importFile},
                            {"select", parser.value(select)},
                            {"reveal", parser.isSet(reveal)},
                            {"fill", parser.isSet(fill)},
                            {"noUnlock", parser.isSet(noUnlock)}});
    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.loadFromModule("Ferrix.Passwords", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();

    PasswordsBus object;
    if (bus.isConnected()) {
        new ferrix::AppActivation(&object);   // org.freedesktop.Application: a second start's token
        bus.registerObject("/org/ferrix/Passwords", &object, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAdaptors);
        bus.registerService("org.ferrix.Passwords");
    }
    return app.exec();
}

#include "main.moc"
