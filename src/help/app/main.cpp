// ferrix-help: Ferrix Help. People type what they want to do, or look through
// eight topics; each page is one question with three steps at most, a picture
// of the place in their own look, and "Show me on my screen". It works without
// the internet. One window: a later start hands it its request.
//
//   ferrix-help                             the first page
//   ferrix-help --for app:org.ferrix.Files  what F1 opens in an app (src/common/helpmark.h)
//   ferrix-help --for page:displays         what Control Panel's question marks open
//   ferrix-help --for find:printer          a page by its id, else a search for the words
//   ferrix-help "text too small"            a search
#include "activation.h"
#include "ferrixapp.h"
#include "fullframes.h"
#include "helpapp.h"
#include "instancesocket.h"
#include "themeicon.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QWindow>

namespace {
void raise(QQmlApplicationEngine *engine)
{
    if (!engine) return;
    for (QObject *o : engine->rootObjects())
        if (auto *w = qobject_cast<QWindow *>(o)) {
            if (w->visibility() == QWindow::Minimized) w->showNormal();
            w->show();
            w->raise();
            w->requestActivate();
        }
}
}   // namespace

int main(int argc, char *argv[])
{
    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("ferrix-help"));
    app.setOrganizationName(QStringLiteral("Ferrix"));
    app.setApplicationDisplayName(QObject::tr("Ferrix Help"));
    // The app id Wayfire sees: the frame plugin gives org.ferrix.* windows their outline and shadow
    app.setDesktopFileName(QStringLiteral("org.ferrix.Help"));
    QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));
    QIcon::setThemeName(QStringLiteral("Papirus"));
    ferrix::useActivationTokens();

    QCommandLineParser parser;
    parser.setApplicationDescription(QObject::tr("Ferrix Help: how to do things, in plain words"));
    parser.addHelpOption();
    const QCommandLineOption forOpt(QStringLiteral("for"), QObject::tr("Open at an app’s or a page’s help"), QStringLiteral("what"));
    parser.addOption(forOpt);
    parser.addPositionalArgument(QStringLiteral("words"), QObject::tr("What to look up"));
    parser.process(app);
    QString about = parser.value(forOpt);
    if (about.isEmpty() && !parser.positionalArguments().isEmpty()) about = QStringLiteral("find:") + parser.positionalArguments().join(u' ');

    HelpApp *help = HelpApp::instance();
    ferrix::InstanceSocket instance(QStringLiteral("ferrix-help"));
    QQmlApplicationEngine *enginePtr = nullptr;
    const bool picture = !qEnvironmentVariableIsEmpty("FERRIX_SNAPSHOT");
    if (!picture && instance.handOverOrListen({about}, [&enginePtr, help](const QStringList &args) {
            raise(enginePtr);
            help->handle(args);
        }))
        return 0;
    help->handle({about});

    QQmlApplicationEngine engine;
    enginePtr = &engine;
    ferrix::registerAppTypes(engine);
    engine.addImageProvider(QStringLiteral("themeicon"), new ferrix::ThemeIconProvider);
    engine.loadFromModule("Ferrix.Help", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
