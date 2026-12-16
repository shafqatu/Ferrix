// ferrix-ask: Ask Professor, the window where a person asks Ferrix's built-in
// assistant (canvas boards AIDesktop "An answer" and "Handing it things",
// AIRecords "Past answers"). The assistant runs in ferrix-aid on this
// computer only; this window hands it what the person types, selects or
// drops, shows the answer and its suggestions, and keeps answers in the
// person's encrypted history. One window: a later start hands it its request.
//
//   ferrix-ask                      the window
//   ferrix-ask "question"           asks at once
//   ferrix-ask --selection          hands it the selected text (Super+Shift+Space)
//   ferrix-ask --history            past answers
//   ferrix-ask --stop               stops the answer it's waiting for (the AI panel's Stop)
//   ferrix-ask --demo STEP          with FERRIX_AI_SAMPLE, a step of the design for
//                                   pictures (FERRIX_SNAPSHOT saves it): answer,
//                                   handing, drop, confirm, history, refused, …
#include "askapp.h"
#include "activation.h"
#include "ferrixapp.h"
#include "fullframes.h"
#include "instancesocket.h"
#include "themeicon.h"

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QTimer>
#include <QWindow>

namespace {
// The app the person was in when they pressed Super+Shift+Space: the shell
// knows which window has the keyboard (asked before this window shows)
QString focusedApp()
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.ferrix.Shell"), QStringLiteral("/org/ferrix/Shell"),
                                                    QStringLiteral("org.ferrix.Shell"), QStringLiteral("FocusedApp"));
    const QDBusMessage r = QDBusConnection::sessionBus().call(m, QDBus::Block, 1500);
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()) return {};
    const QString name = r.arguments().first().toString();
    return name == QLatin1String("Ask Professor") ? QString() : name;
}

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
    app.setApplicationName(QStringLiteral("ferrix-ask"));
    app.setOrganizationName(QStringLiteral("Ferrix"));
    app.setApplicationDisplayName(QObject::tr("Ask Professor"));
    // The app id Wayfire sees: the frame plugin gives org.ferrix.* windows their outline and shadow
    app.setDesktopFileName(QStringLiteral("org.ferrix.Ask"));
    QIcon::setFallbackThemeName(QStringLiteral("Adwaita"));
    QIcon::setThemeName(QStringLiteral("Papirus"));
    // Apps and Control Panel pages a suggestion opens come forward (src/common/activation.h)
    ferrix::useActivationTokens();

    QCommandLineParser parser;
    parser.setApplicationDescription(QObject::tr("Ask Professor: the professor and the AI on this computer"));
    parser.addHelpOption();
    const QCommandLineOption selectionOpt(QStringLiteral("selection"), QObject::tr("Hand it the selected text (or what was copied)"));
    const QCommandLineOption historyOpt(QStringLiteral("history"), QObject::tr("Show past answers"));
    const QCommandLineOption stopOpt(QStringLiteral("stop"), QObject::tr("Stop the answer it’s waiting for"));
    const QCommandLineOption fromOpt(QStringLiteral("from"), QObject::tr("The app the selected text comes from"), QStringLiteral("name"));
    const QCommandLineOption demoOpt(QStringLiteral("demo"), QObject::tr("With FERRIX_AI_SAMPLE: a step of the design, for pictures"), QStringLiteral("step"));
    const QCommandLineOption carryOpt(QStringLiteral("carry-on"), QObject::tr("Carry on the professor’s conversation from his card in the top bar"));
    parser.addOptions({selectionOpt, historyOpt, stopOpt, fromOpt, demoOpt, carryOpt});
    parser.addPositionalArgument(QStringLiteral("question"), QObject::tr("What to ask"));
    parser.process(app);

    QStringList request;
    if (parser.isSet(stopOpt)) request << QStringLiteral("--stop");
    if (parser.isSet(historyOpt)) request << QStringLiteral("--history");
    if (parser.isSet(carryOpt)) request << QStringLiteral("--carry-on");
    if (parser.isSet(selectionOpt)) {
        request << QStringLiteral("--selection");
        const QString from = parser.isSet(fromOpt) ? parser.value(fromOpt) : focusedApp();
        if (!from.isEmpty()) request << QStringLiteral("--from") << from;
    }
    if (!parser.positionalArguments().isEmpty()) request << QStringLiteral("--") << parser.positionalArguments().join(u' ');

    AskApp *ask = AskApp::instance();
    const QString demo = parser.value(demoOpt);
    if (!demo.isEmpty() && !qEnvironmentVariableIsEmpty("FERRIX_AI_SAMPLE")) ask->setDemo(demo);

    // One window: a later start (the launcher's Ask Professor row, the shortcut)
    // hands its request over and ends
    ferrix::InstanceSocket instance(QStringLiteral("ferrix-ask"));
    QQmlApplicationEngine *enginePtr = nullptr;
    if (ask->demo().isEmpty() && instance.handOverOrListen(request, [&enginePtr, ask](const QStringList &args) {
            if (!args.contains(QStringLiteral("--stop"))) raise(enginePtr);
            ask->handle(args);
        }))
        return 0;
    // Nothing to stop when no window runs
    if (parser.isSet(stopOpt)) return 0;

    QQmlApplicationEngine engine;
    enginePtr = &engine;
    ferrix::registerAppTypes(engine);
    engine.addImageProvider(QStringLiteral("themeicon"), new ferrix::ThemeIconProvider);
    engine.loadFromModule("Ferrix.Ask", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    // The first start's own request, once the window listens
    QTimer::singleShot(0, ask, [ask, request] { ask->handle(request); });
    ferrix::snapshotIfAsked();
    return app.exec();
}
