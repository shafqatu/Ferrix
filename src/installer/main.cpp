// ferrix-installer: the window a software package opens in (see installer.h).
//   ferrix-installer FILE             the package's window: the app beside Applications
//   ferrix-installer --install FILE   the question at once (a package dropped on Applications)
//   ferrix-installer --probe FILE     print what Ferrix reads from the package, as JSON
#include "activation.h"
#include "ferrixapp.h"
#include "fullframes.h"
#include "installer.h"
#include "packageinfo.h"
#include "themeicon.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QUrl>
#include <QQmlApplicationEngine>
#include <cstdio>

int main(int argc, char *argv[])
{
    for (int i = 1; i + 1 < argc; ++i) {
        if (qstrcmp(argv[i], "--probe") != 0) continue;
        QCoreApplication app(argc, argv);
        const ferrix::PackageInfo info = ferrix::checkPackage(QString::fromLocal8Bit(argv[i + 1]));
        std::fputs(QJsonDocument(info.toJson()).toJson(QJsonDocument::Indented).constData(), stdout);
        return info.kind.isEmpty() ? 1 : 0;
    }

    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-installer");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Installer"));
    app.setDesktopFileName("org.ferrix.Installer");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");
    // Downloads, the Store and Control Panel, when it opens them, come forward
    ferrix::useActivationTokens();

    QCommandLineParser parser;
    parser.setApplicationDescription("Install an app from a software package");
    parser.addHelpOption();
    const QCommandLineOption install("install", "Ask about installing it at once (it was dropped on Applications)");
    const QCommandLineOption probe("probe", "Print what Ferrix reads from the package, as JSON");
    QCommandLineOption show("show", "For pictures (with FERRIX_INSTALLER_SAMPLE=1): show this step with made-up progress "
                                    "(package, store, ask, cant, making, busy, done)", "step");
    show.setFlags(QCommandLineOption::HiddenFromHelp);
    parser.addOptions({install, probe, show});
    parser.addPositionalArgument("file", "The software package");
    parser.process(app);
    QString file = parser.positionalArguments().value(0);
    if (file.startsWith(QLatin1String("file://"))) file = QUrl(file).toLocalFile();
    if (file.isEmpty() || !QFileInfo(file).isFile()) {
        std::fprintf(stderr, "ferrix-installer: give it a software package\n");
        return 2;
    }
    Installer::setStart(file, parser.isSet(install), parser.value(show));

    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.addImageProvider("themeicon", new ferrix::ThemeIconProvider);
    engine.loadFromModule("Ferrix.Installer", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
