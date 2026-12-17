// ferrix-install-system: Install Ferrix, the window that puts Ferrix from the
// install stick onto this computer's disk (see setup.h), and Repair for a
// Ferrix that won't start.
//   ferrix-install-system             from the start: Before you start
//   ferrix-install-system --repair    straight to Repair (the stick's "Repair Ferrix" start entry)
//   ferrix-install-system --stick [--carry FILE]
//                                     embedded in the stick's first-start screen (Welcome runs it:
//                                     full screen, Welcome's frame and stick steps; see setup.h)
// For pictures: --demo (the design board's computer) and --step before|whole|beside|secureboot|installing|done|repair
#include "ferrixapp.h"
#include "fullframes.h"
#include "setup.h"
#include "themeicon.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-install-system");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Install Ferrix"));
    app.setDesktopFileName("org.ferrix.InstallFerrix");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QCommandLineParser parser;
    parser.setApplicationDescription("Install Ferrix from this stick onto the computer's disk");
    parser.addHelpOption();
    const QCommandLineOption repair("repair", "Open Repair, for a Ferrix that won't start");
    QCommandLineOption demo("demo", "For pictures: the design board's computer, nothing real");
    QCommandLineOption step("step", "For pictures: open this step", "step");
    QCommandLineOption stick("stick", "Inside the stick's first-start screen (Welcome runs it so)");
    QCommandLineOption carry("carry", "What goes to the computer (Welcome's JSON file)", "file");
    demo.setFlags(QCommandLineOption::HiddenFromHelp);
    step.setFlags(QCommandLineOption::HiddenFromHelp);
    stick.setFlags(QCommandLineOption::HiddenFromHelp);
    carry.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOptions({repair, demo, step, stick, carry});
    parser.process(app);
    Setup::configureStick(parser.isSet(stick), parser.value(carry));
    QString start = parser.value(step);
    if (start.isEmpty() && parser.isSet(repair)) start = QStringLiteral("repair");
    Setup::configure(parser.isSet(demo) || qEnvironmentVariableIsSet("FERRIX_INSTALL_DEMO"), start);

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.addImageProvider("themeicon", new ferrix::ThemeIconProvider);
    engine.loadFromModule("Ferrix.InstallFerrix", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
