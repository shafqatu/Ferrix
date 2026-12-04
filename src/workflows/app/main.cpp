// ferrix-workflows: Ferrix Workflows, workflows drawn as diagrams.
//   ferrix-workflows                          the window: your workflows
//   ferrix-workflows --open ID                one workflow, in its diagram
//   ferrix-workflows --new [--files FILE…]    a new one (from Files' "New workflow from these…")
//   ferrix-workflows FILE.fxflow              a workflow someone sent: brought in, view only
//   ferrix-workflows --run ID [--by STARTER] [FILE…]
//                                             runs it (hands over to /usr/libexec/ferrix-workflow-run;
//                                             the desktop, Files and Ferrix Jobs start it so)
//   ferrix-workflows --screenshot OUT.png --theme NAME [--dark] --step STEP
//                                             the window as a step of the design shows it
#include "activation.h"
#include "appactivation.h"
#include "ferrixapp.h"
#include "fullframes.h"
#include "workflowsapp.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QUrl>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <vector>

namespace
{
// --run: no window, no Qt: straight to the runner, with its options first
int handOverToRunner(int argc, char *argv[])
{
    std::vector<std::string> by, rest;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--run") == 0) continue;
        if (std::strcmp(argv[i], "--by") == 0 && i + 1 < argc) { by = {"--by", argv[++i]}; continue; }
        rest.emplace_back(argv[i]);
    }
    std::vector<char *> args;
    static char runner[] = "/usr/libexec/ferrix-workflow-run";
    args.push_back(runner);
    for (auto &s : by) args.push_back(s.data());
    if (!rest.empty() && rest.front().rfind("--", 0) != 0) args.push_back(const_cast<char *>("--"));
    for (auto &s : rest) args.push_back(s.data());
    args.push_back(nullptr);
    // "--" keeps file names that start with "--" from being read as options; the runner takes the id after it
    execv(runner, args.data());
    std::perror("ferrix-workflows: the runner didn't start");
    return 127;
}

// A start, said as org.freedesktop.Application's Open: "ferrix-workflows:open/ID",
// "ferrix-workflows:new" (then the files, as file:// links), a .fxflow's file:// link
const char kService[] = "org.ferrix.Workflows";
const char kPath[] = "/org/ferrix/Workflows";

QStringList startAsUris(const QVariantMap &start)
{
    QStringList uris;
    if (start.contains("open")) uris << QStringLiteral("ferrix-workflows:open/") + start.value("open").toString();
    if (start.contains("file")) uris << QUrl::fromLocalFile(start.value("file").toString()).toString();
    if (start.value("new").toBool()) {
        uris << QStringLiteral("ferrix-workflows:new");
        for (const QString &f : start.value("files").toStringList()) uris << QUrl::fromLocalFile(QFileInfo(f).absoluteFilePath()).toString();
    }
    return uris;
}

QVariantMap startFromUris(const QStringList &uris)
{
    QVariantMap start;
    QStringList files;
    for (const QString &u : uris) {
        if (u.startsWith(QLatin1String("ferrix-workflows:open/"))) start.insert("open", u.mid(22));
        else if (u == QLatin1String("ferrix-workflows:new")) start.insert("new", true);
        else if (const QUrl url(u); url.isLocalFile()) files << url.toLocalFile();
    }
    if (start.value("new").toBool()) start.insert("files", files);
    else if (!files.isEmpty() && files.first().endsWith(QLatin1String(".fxflow"))) start.insert("file", files.first());
    return start;
}

// True when this copy is the window (it now answers at org.ferrix.Workflows);
// false when the window that's open took the start over (quit then)
bool handedOver(const QVariantMap &start)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return true;
    auto *object = new QObject(QCoreApplication::instance());
    auto *activation = new ferrix::AppActivation(object);
    activation->onOpen = [](const QStringList &uris) {
        if (WorkflowsApp *shown = WorkflowsApp::windowApp()) shown->startWith(startFromUris(uris));
    };
    bus.registerObject(QString::fromLatin1(kPath), object, QDBusConnection::ExportAdaptors);
    if (bus.registerService(QString::fromLatin1(kService))) return true;
    bus.unregisterObject(QString::fromLatin1(kPath));
    delete object;
    const QStringList uris = startAsUris(start);
    if (uris.isEmpty()) return !ferrix::activateRunning(QString::fromLatin1(kService), QString::fromLatin1(kPath));
    QDBusMessage call = QDBusMessage::createMethodCall(QString::fromLatin1(kService), QString::fromLatin1(kPath),
                                                      QStringLiteral("org.freedesktop.Application"), QStringLiteral("Open"));
    call << uris << ferrix::activationPlatformData(ferrix::takeActivationToken());
    const QDBusMessage reply = bus.call(call, QDBus::Block, 5000);
    return reply.type() != QDBusMessage::ReplyMessage;   // no answer: be the window ourselves
}
} // namespace

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--run") == 0) return handOverToRunner(argc, argv);

    ferrix::prepareRendering();
    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-workflows");
    app.setOrganizationName("Ferrix");
    app.setApplicationDisplayName(QObject::tr("Ferrix Workflows"));
    app.setDesktopFileName("org.ferrix.Workflows");
    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QStringList args = app.arguments().mid(1);
    QVariantMap start;
    QVariantMap demo;
    for (int i = 0; i < args.size(); ++i) {
        const QString a = args.at(i);
        if (a == QLatin1String("--open") && i + 1 < args.size()) start.insert("open", args.at(++i));
        else if (a == QLatin1String("--new")) start.insert("new", true);
        else if (a == QLatin1String("--files")) { start.insert("files", args.mid(i + 1)); break; }
        else if (a == QLatin1String("--screenshot") && i + 1 < args.size()) qputenv("FERRIX_SNAPSHOT", args.at(++i).toLocal8Bit());
        else if (a == QLatin1String("--theme") && i + 1 < args.size()) demo.insert("theme", args.at(++i));
        else if (a == QLatin1String("--step") && i + 1 < args.size()) demo.insert("step", args.at(++i));
        else if (a == QLatin1String("--dark")) demo.insert("dark", true);
        else if (a == QLatin1String("--try-file") && i + 1 < args.size()) demo.insert("tryFile", QFileInfo(args.at(++i)).absoluteFilePath());
        else if (a == QLatin1String("--sample-library")) return WorkflowsApp::makeSamples() ? 0 : 1;
        else if (!a.startsWith(QLatin1String("--")) && a.endsWith(QLatin1String(".fxflow"))) start.insert("file", QFileInfo(a).absoluteFilePath());
    }
    if (!demo.isEmpty()) {
        if (!demo.contains("theme")) demo.insert("theme", "Frosted");
        if (!demo.contains("step")) demo.insert("step", "Your workflows");
        start.insert("demo", demo);
    }

    // One window: a start with a window already open hands it what was asked
    // (Ferrix Jobs' "Open in Ferrix Workflows", Files' "New workflow from
    // these…", a .fxflow opened) and that window comes forward
    if (!start.contains("demo") && qEnvironmentVariableIsEmpty("FERRIX_SNAPSHOT") && !handedOver(start)) return 0;

    WorkflowsApp::setStart(start);
    QQmlApplicationEngine engine;
    ferrix::registerAppTypes(engine);
    engine.loadFromModule("Ferrix.Workflows", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    ferrix::snapshotIfAsked();
    return app.exec();
}
