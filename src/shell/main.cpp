// ferrix-shell: the Ferrix desktop's top bar, dock, launcher and panels.
// Runs once per session (started by Wayfire's autostart). A second invocation
// with --toggle-launcher (or another action) talks to the running shell over
// the session bus and exits.
#include "fullframes.h"
#include "iconprovider.h"
#include "shell.h"
#include <LayerShellQt/Shell>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QDebug>

// True when a real GPU driver is bound to the first DRM card. Without one,
// Qt Quick draws with its software renderer (plain shared-memory buffers),
// which is faster and more reliable than OpenGL on a CPU rasterizer.
static bool gpuAccelerated()
{
    const QDir drm("/sys/class/drm");
    for (const QString &card : drm.entryList({"card*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (card.contains('-')) continue;
        const QString driver = QFileInfo(QFile::symLinkTarget(drm.filePath(card + "/device/driver"))).fileName();
        if (driver.isEmpty()) continue;
        static const QStringList software{"virtio_gpu", "virtio-pci", "bochs-drm", "bochs", "simpledrm",
                                          "simple-framebuffer", "vkms", "cirrus", "vboxvideo", "vmwgfx"};
        return !software.contains(driver);
    }
    return false;
}

// The shell's D-Bus face: org.ferrix.Shell at /org/ferrix/Shell.
class ShellBus : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ferrix.Shell")
public:
    explicit ShellBus(ShellController *c) : m_c(c) {}
public slots:
    void ToggleLauncher() { m_c->toggleLauncher(); }
    void ToggleOverview() { m_c->toggleOverview(); }
    void ToggleWindows() { m_c->toggleWindowsOverview(); }
    void ClosePanels() { m_c->closePanels(); }
    void Lock() { m_c->lock(); }
    void Dump() { m_c->dump(); }
    void Repaint() { m_c->requestRepaint(); }
    void SetTheme(const QString &name) { m_c->setThemeName(name); }
    void SetDockPosition(const QString &position) { m_c->setDockPosition(position); }
private:
    ShellController *m_c;
};

static int sendAction(const QString &method, const QVariantList &args = {})
{
    QDBusInterface shell("org.ferrix.Shell", "/org/ferrix/Shell", "org.ferrix.Shell");
    if (!shell.isValid()) { qWarning("ferrix-shell: the shell is not running"); return 1; }
    QDBusReply<void> r = shell.callWithArgumentList(QDBus::Block, method, args);
    return r.isValid() ? 0 : 1;
}

int main(int argc, char *argv[])
{
    // Must come before the application object: it switches Qt's Wayland
    // windows to the layer-shell protocol.
    LayerShellQt::Shell::useLayerShell();
    if (!gpuAccelerated() && !qEnvironmentVariableIsSet("QT_QUICK_BACKEND"))
        qputenv("QT_QUICK_BACKEND", "software");

    QGuiApplication app(argc, argv);
    app.setApplicationName("ferrix-shell");
    app.setDesktopFileName("org.ferrix.Shell");
    app.setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription("The Ferrix desktop shell");
    parser.addHelpOption();
    QCommandLineOption launcherOpt("toggle-launcher", "Open or close the launcher of the running shell");
    QCommandLineOption overviewOpt("toggle-overview", "Open or close the overview of the running shell");
    QCommandLineOption windowsOpt("toggle-windows", "Show all windows of this desktop");
    QCommandLineOption lockOpt("lock", "Lock the screen");
    QCommandLineOption dumpOpt("dump", "Make the running shell write its state to its log (for debugging)");
    QCommandLineOption themeOpt("set-theme", "Switch the running shell to a theme (Frosted, Glass, Gel, Unix Classic, Gray Classic, Mono)", "name");
    QCommandLineOption repaintOpt("repaint", "Make the running shell repaint the whole screen (used after the screen locks)");
    QCommandLineOption dockOpt("set-dock", "Move the running shell's dock (bottom, left, right)", "position");
    parser.addOptions({launcherOpt, overviewOpt, windowsOpt, lockOpt, dumpOpt, repaintOpt, themeOpt, dockOpt});
    parser.process(app);
    if (parser.isSet(launcherOpt)) return sendAction("ToggleLauncher");
    if (parser.isSet(overviewOpt)) return sendAction("ToggleOverview");
    if (parser.isSet(windowsOpt)) return sendAction("ToggleWindows");
    if (parser.isSet(lockOpt)) return sendAction("Lock");
    if (parser.isSet(dumpOpt)) return sendAction("Dump");
    if (parser.isSet(repaintOpt)) return sendAction("Repaint");
    if (parser.isSet(themeOpt)) return sendAction("SetTheme", {parser.value(themeOpt)});
    if (parser.isSet(dockOpt)) return sendAction("SetDockPosition", {parser.value(dockOpt)});

    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QQmlApplicationEngine engine;
    engine.addImageProvider("icon", new IconProvider);

    // One controller for the whole shell.
    ShellController *controller = nullptr;
    engine.loadFromModule("Ferrix.Shell", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    ferrix::paintWholeFramesForAllWindows();
    controller = ShellController::instance();
    if (!controller) { qWarning("ferrix-shell: controller not created"); return 1; }

    ShellBus bus(controller);
    QDBusConnection session = QDBusConnection::sessionBus();
    if (!session.registerObject("/org/ferrix/Shell", &bus, QDBusConnection::ExportAllSlots)
        || !session.registerService("org.ferrix.Shell"))
        qWarning() << "ferrix-shell: could not register on the session bus:" << session.lastError().message();

    return app.exec();
}

#include "main.moc"
