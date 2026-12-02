// ferrix-shell: the Ferrix desktop's top bar, dock, launcher and panels.
// Runs once per session (started by Wayfire's autostart). A second invocation
// with --toggle-launcher (or another action) talks to the running shell over
// the session bus and exits.
#include "drives.h"
#include "fullframes.h"
#include "iconprovider.h"
#include "shell.h"
#include "sessionsettings.h"
#include "notifications.h"
#include "remotedesktop.h"
#include "wifiagent.h"
#include "btagent.h"
#include "uninstall.h"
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
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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
    void TogglePanel(const QString &name) { m_c->togglePanel(name); }
    // A person's keyboard, mouse, shortcut and idle settings (Control Panel)
    QString SetCompositorOption(const QString &key, const QString &value)
    {
        const QString why = m_c->session()->setOption(key, value);
        if (key == QLatin1String("input/cursor_size")) m_c->pointerChanged();
        return why;
    }
    QString SetShortcut(const QString &id, const QString &keys) { return m_c->session()->setShortcut(id, keys); }
    void SuspendShortcuts(bool on) { m_c->session()->suspendShortcuts(on); }
    void SetPower(const QString &key, int value) { m_c->session()->setPower(key, value); }
    // Control Panel › Desktop & Dock, Accessibility, Language & Region ("" or why not)
    QString SetPref(const QString &key, const QString &value) { return m_c->setPref(key, value); }
    // A hot corner (Wayfire runs "ferrix-shell --corner tl"), the invert key
    void Corner(const QString &which) { m_c->corner(which); }
    void ToggleInvert() { m_c->toggleInvert(); }
    // Control Panel › Notifications: everything the page shows, as JSON
    QString NotificationSettings()
    {
        NotificationServer *n = NotificationServer::instance();
        if (!n) return QStringLiteral("{}");
        return QString::fromUtf8(QJsonDocument(QJsonObject{{"doNotDisturb", n->doNotDisturb()}, {"quietReason", n->quietReason()},
                                                            {"settings", QJsonObject::fromVariantMap(n->settings())},
                                                            {"apps", QJsonArray::fromVariantList(n->apps())}}).toJson(QJsonDocument::Compact));
    }
    QString SetNotificationSetting(const QString &key, const QString &value)
    {
        NotificationServer *n = NotificationServer::instance();
        return n ? n->setSetting(key, value) : QStringLiteral("The notification server isn’t running.");
    }
    QString SetAppNotifications(const QString &appKey, const QString &mode)
    {
        NotificationServer *n = NotificationServer::instance();
        return n ? n->setAppMode(appKey, mode) : QStringLiteral("The notification server isn’t running.");
    }
    void ClearNotifications() { if (NotificationServer *n = NotificationServer::instance()) n->clearAll(); }
    void Lock() { m_c->lock(); }
    void Dump() { m_c->dump(); }
    void Repaint() { m_c->requestRepaint(); }
    void SetTheme(const QString &name) { m_c->setThemeName(name); }
    void SetDockPosition(const QString &position) { m_c->setDockPosition(position); }
    void SetAccent(const QString &color) { m_c->setAccent(color); }
    void SetEffects(const QString &level) { m_c->setEffects(level); }
    void SetReduceMotion(bool on) { m_c->setReduceMotion(on); }
    void SetDark(bool on) { m_c->setDark(on); }
    void SetFonts(const QString &ui, const QString &mono) { m_c->setFonts(ui, mono); }
    void SetTextSize(const QString &size) { m_c->setTextSize(size); }
    void SetNightLight(bool on) { m_c->setNightLight(on); }
    QString NightLightStatus() { return m_c->nightLightStatus(); }
    void SetWallpaper(const QString &theme, const QString &value) { m_c->setWallpaper(theme, value); }
    // From Files and the desktop: copy the picture into your wallpapers and show it
    QString SetWallpaperFromFile(const QString &path) { return m_c->setWallpaperFromFile(path); }
    void SetSlideshow(const QString &interval, const QString &source) { m_c->setSlideshow(interval, source); }
    // Top bar: style, activity, size, meter.NAME (on/off), item.NAME (symbol/reading/hidden)
    void SetTopBar(const QString &key, const QString &value) { m_c->setTopBar(key, value); }
    // Ask to uninstall an app (Control Panel › Software): the shell's dialog takes it from there
    void Uninstall(const QString &appId)
    {
        if (Uninstaller *u = Uninstaller::instance()) u->ask(appId, QStringLiteral("Software"));
    }
    // The open windows as JSON: [{ id, pid, title, app, name }], for Task Manager
    QString Windows()
    {
        QJsonArray list;
        for (const QVariant &v : m_c->windows()) {
            const QVariantMap w = v.toMap();
            list.append(QJsonObject{{"id", w.value("id").toInt()}, {"pid", w.value("pid").toInt()}, {"title", w.value("title").toString()},
                                    {"app", w.value("app").toString()}, {"name", w.value("name").toString()}});
        }
        return QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact));
    }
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
    QCommandLineOption powerOpt("power-menu", "Open the running shell's power menu (the power button)");
    QCommandLineOption cornerOpt("corner", "A hot corner was reached (tl, bl, br)", "corner");
    QCommandLineOption invertOpt("invert", "Invert the screen's colours, or put them back");
    parser.addOptions({launcherOpt, overviewOpt, windowsOpt, lockOpt, dumpOpt, repaintOpt, themeOpt, dockOpt, powerOpt, cornerOpt, invertOpt});
    parser.process(app);
    if (parser.isSet(launcherOpt)) return sendAction("ToggleLauncher");
    if (parser.isSet(overviewOpt)) return sendAction("ToggleOverview");
    if (parser.isSet(windowsOpt)) return sendAction("ToggleWindows");
    if (parser.isSet(lockOpt)) return sendAction("Lock");
    if (parser.isSet(dumpOpt)) return sendAction("Dump");
    if (parser.isSet(repaintOpt)) return sendAction("Repaint");
    if (parser.isSet(themeOpt)) return sendAction("SetTheme", {parser.value(themeOpt)});
    if (parser.isSet(dockOpt)) return sendAction("SetDockPosition", {parser.value(dockOpt)});
    if (parser.isSet(powerOpt)) return sendAction("TogglePanel", {QStringLiteral("power")});
    if (parser.isSet(cornerOpt)) return sendAction("Corner", {parser.value(cornerOpt)});
    if (parser.isSet(invertOpt)) return sendAction("ToggleInvert");

    QIcon::setFallbackThemeName("Adwaita");
    QIcon::setThemeName("Papirus");

    QQmlApplicationEngine engine;
    engine.addImageProvider("icon", new IconProvider);
    // The same, under the name Ferrix.Ui's AppIcon uses in every program
    engine.addImageProvider("themeicon", new IconProvider);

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
    // Remote desktop's door (opened when the security service says it's on)
    RemoteDesktop::create(nullptr, nullptr);
    // The Wi-Fi password and Bluetooth pairing questions, for every app
    WifiAgent::create(nullptr, nullptr);
    BtAgent::create(nullptr, nullptr);
    // The desktop's notification server (org.freedesktop.Notifications)
    if (!NotificationServer::create(nullptr, nullptr)->registerOnBus())
        qWarning() << "ferrix-shell: could not become the notification server:" << session.lastError().message();
    // Drives you plug in are mounted for you (the desktop, Files, Backup)
    DriveMounter drives;

    return app.exec();
}

#include "main.moc"
