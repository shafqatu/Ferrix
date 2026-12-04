// ferrix-welcome: Welcome, the first start. greetd runs it (as the
// ferrix-welcome user, inside cage) instead of the login screen while nobody
// has an account here yet; it makes the first account, sets the computer up
// and logs that person in. See welcome.h and system/.
//   ferrix-welcome
// For pictures: --demo (a made-up computer with an encrypted disk), --step
// welcome|region|account|security|key|look|privacy|done, --disk encrypted|nochip|plain,
// --level strict, --size WxH (the whole first-start screen around the window)
#include "ferrixapp.h"
#include "fullframes.h"
#include "welcome.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-welcome");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Welcome"));
    app.setDesktopFileName("org.ferrix.Welcome");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QCommandLineParser parser;
    parser.setApplicationDescription("Set up this computer at its first start");
    parser.addHelpOption();
    QCommandLineOption demo("demo", "For pictures: a made-up computer, nothing real");
    QCommandLineOption step("step", "For pictures: open this step", "step");
    QCommandLineOption disk("disk", "For pictures: the disk is encrypted, nochip (encrypted, no security chip) or plain", "kind", "encrypted");
    QCommandLineOption level("level", "For pictures: standard or strict", "level");
    QCommandLineOption size("size", "For pictures: the whole screen, WxH", "size");
    for (QCommandLineOption *o : {&demo, &step, &disk, &level, &size}) o->setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOptions({demo, step, disk, level, size});
    parser.process(app);
    const QStringList wh = parser.value(size).split('x');
    Welcome::configure(parser.isSet(demo), parser.value(step), parser.value(disk),
                       wh.size() == 2 ? QSize(wh[0].toInt(), wh[1].toInt()) : QSize());

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.setInitialProperties({{"startLevel", parser.value(level)}});
    engine.loadFromModule("Ferrix.Welcome", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
