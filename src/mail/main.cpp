// ferrix-mail: Gmail, Outlook and any IMAP/SMTP account, with S/MIME
// signing and encryption, in the desktop's own look.
//
//   ferrix-mail [mailto:…]            a second start hands mailto: links to the open window
//   ferrix-mail --demo FOLDER         read .eml files from a folder instead of a server
//               [--open TEXT] [--compose new|reply|replyAll|forward] [--add-account [google|microsoft|other]] [--settings]
#include "ferrixapp.h"
#include "fullframes.h"
#include "mailapp.h"
#include "partimages.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-mail");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Mail"));
    app.setDesktopFileName("org.ferrix.Mail");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    const QStringList args = app.arguments().mid(1);
    const bool demo = args.contains("--demo");

    // One Mail at a time: a second start passes its mailto: link to the first.
    // (The demo runs beside a real Mail.)
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!demo && bus.isConnected() && !bus.registerService("org.ferrix.Mail")) {
        QDBusInterface running("org.ferrix.Mail", "/org/ferrix/Mail", "org.ferrix.Mail", bus);
        running.call("handleArguments", args);
        return 0;
    }

    MailApp *mail = MailApp::instance();
    mail->setOptions(args);
    if (!demo && bus.isConnected()) bus.registerObject("/org/ferrix/Mail", mail, QDBusConnection::ExportScriptableSlots);

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.addImageProvider("mailpart", PartImages::instance());
    mail->start();
    engine.loadFromModule("Ferrix.Mail", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
