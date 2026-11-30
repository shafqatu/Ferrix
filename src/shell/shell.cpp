#include "shell.h"
#include "opener.h"
#include "apps.h"
#include "wayfire.h"
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QGuiApplication>
#include <QWindow>
#include <QQuickWindow>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QRegularExpression>
#include <QProcess>
#include <QStandardPaths>
#include <QSysInfo>
#include <QDebug>
#include <pwd.h>
#include <unistd.h>

static QString clockFormat(const QLocale &loc)
{
    // The locale's short time, without seconds and without a leading zero on the hour.
    QString f = loc.timeFormat(QLocale::ShortFormat);
    f.remove(QRegularExpression(":?s+"));
    f.replace("HH", "H").replace("hh", "h");
    return f.trimmed();
}

static ShellController *s_instance = nullptr;

static QString readFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    return QString::fromUtf8(f.readAll()).trimmed();
}

ShellController::ShellController(QObject *parent)
    : QObject(parent), m_apps(new Apps(this)), m_ipc(new WayfireIpc(this))
{
    s_instance = this;
    detectGpu();
    loadSettings();
    connect(m_apps, &Apps::changed, this, &ShellController::appsChanged);
    connect(m_ipc, &WayfireIpc::connectedChanged, this, [this] {
        emit compositorChanged();
        if (m_ipc->connected()) {
            m_ipc->watch({"view-mapped", "view-unmapped", "view-focused", "view-minimized", "view-geometry-changed",
                          "view-title-changed", "view-app-id-changed", "view-workspace-changed", "view-tiled",
                          "view-fullscreened", "output-gain-focus", "wset-workspace-changed", "output-wset-changed"});
            refreshViews();
            refreshWorkspace();
            applyThemeToCompositor();
        }
    });
    connect(m_ipc, &WayfireIpc::event, this, &ShellController::onEvent);

    m_viewRefresh.setSingleShot(true);
    m_viewRefresh.setInterval(40);
    connect(&m_viewRefresh, &QTimer::timeout, this, &ShellController::refreshViews);

    tickClock();
    m_clock.setInterval(1000);
    connect(&m_clock, &QTimer::timeout, this, &ShellController::tickClock);
    m_clock.start();

    refreshFacts();
    m_facts.setInterval(5000);
    connect(&m_facts, &QTimer::timeout, this, [this] { refreshFacts(); refreshViews(); });
    m_facts.start();
}

void ShellController::dump() const
{
    // The shell's own surfaces: size, and whether Qt considers them on screen.
    QJsonArray surfaces;
    // "drawn" counts the pixels Qt itself renders for the window right now,
    // to tell a scene problem from a buffer or compositor problem.
    for (QWindow *w : QGuiApplication::topLevelWindows()) {
        qsizetype drawn = -1;
        if (auto *qw = qobject_cast<QQuickWindow *>(w)) {
            const QImage img = qw->grabWindow().convertToFormat(QImage::Format_ARGB32);
            drawn = 0;
            for (int y = 0; y < img.height(); ++y) {
                const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
                for (int x = 0; x < img.width(); ++x) if (qAlpha(line[x]) > 8) ++drawn;
            }
        }
        surfaces.append(QString("%1 %2x%3 visible=%4 exposed=%5 drawn=%6")
            .arg(w->metaObject()->className()).arg(w->width()).arg(w->height())
            .arg(w->isVisible()).arg(w->isExposed()).arg(drawn));
    }
    qWarning().noquote() << "ferrix-shell surfaces:" << QJsonDocument(surfaces).toJson(QJsonDocument::Compact);
    qWarning().noquote() << "ferrix-shell state:" << QJsonDocument(QJsonObject{
        {"theme", m_theme}, {"level", level()}, {"dock", m_dockPosition}, {"gpu", m_gpuName}, {"compositor", m_ipc->connected()},
        {"openPanel", m_openPanel}, {"workspace", m_workspace}, {"dockCovered", m_dockCovered},
        {"dockRect", QString("%1,%2 %3x%4").arg(m_dockRect.x()).arg(m_dockRect.y()).arg(m_dockRect.width()).arg(m_dockRect.height())},
        {"windows", QJsonArray::fromVariantList(m_windows)}, {"focused", QJsonObject::fromVariantMap(m_focused)},
        {"pinned", QJsonArray::fromStringList(m_pinned)}, {"apps", int(m_apps->entries().size())}}).toJson(QJsonDocument::Compact);
}

ShellController *ShellController::instance() { return s_instance; }

// ---- settings -------------------------------------------------------------

static QString settingsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/ferrix/shell.json";
}

void ShellController::loadSettings()
{
    const QJsonObject o = QJsonDocument::fromJson(readFile(settingsPath()).toUtf8()).object();
    m_theme = o.value("theme").toString(m_theme);
    m_accent = o.value("accent").toString(m_accent);
    m_effects = o.value("effects").toString(m_effects);
    m_reduceMotion = o.value("reduceMotion").toBool(false);
    const QString dock = o.value("dock").toString("bottom");
    m_dockPosition = QStringList{"bottom", "left", "right"}.contains(dock) ? dock : QStringLiteral("bottom");
    if (o.contains("pinned")) {
        m_pinned.clear();
        for (const auto &v : o.value("pinned").toArray()) {
            // Stand-ins from before the Ferrix apps: Thunar became Files,
            // GNOME Text Editor became Notes.
            static const QHash<QString, QString> replaced{{"thunar", "org.ferrix.Files"},
                                                          {"org.gnome.TextEditor", "org.ferrix.Notes"}};
            const QString id = replaced.value(v.toString(), v.toString());
            if (!m_pinned.contains(id)) m_pinned << id;
        }
    } else {
        // First run: pin the apps that exist, in the order the design shows them.
        for (const QString &id : {"org.ferrix.Files", "org.gnome.Epiphany", "org.ferrix.Notes", "foot"})
            if (m_apps->byId(id)) m_pinned << id;
    }
    emit settingsChanged();
}

void ShellController::saveSettings()
{
    QJsonObject o{{"theme", m_theme}, {"accent", m_accent}, {"effects", m_effects},
                  {"reduceMotion", m_reduceMotion}, {"dock", m_dockPosition}, {"pinned", QJsonArray::fromStringList(m_pinned)}};
    QDir().mkpath(QFileInfo(settingsPath()).path());
    // Saved whole or not at all: the Ferrix apps read this file as it changes.
    QSaveFile f(settingsPath());
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write(QJsonDocument(o).toJson());
        f.commit();
    }
}

void ShellController::setThemeName(const QString &t)
{
    static const QStringList known{"Frosted", "Glass", "Gel", "Unix Classic", "Gray Classic", "Mono"};
    if (m_theme == t || !known.contains(t)) return;
    m_theme = t; saveSettings(); emit settingsChanged(); applyThemeToCompositor();
}
void ShellController::setAccent(const QString &a)
{
    if (m_accent == a) return;
    m_accent = a; saveSettings(); emit settingsChanged();
}
void ShellController::setEffects(const QString &e)
{
    if (m_effects == e) return;
    m_effects = e; saveSettings(); emit settingsChanged(); applyThemeToCompositor();
}
void ShellController::setReduceMotion(bool r)
{
    if (m_reduceMotion == r) return;
    m_reduceMotion = r; saveSettings(); emit settingsChanged();
}
void ShellController::setDockPosition(const QString &p)
{
    if (m_dockPosition == p || !QStringList{"bottom", "left", "right"}.contains(p)) return;
    m_dockPosition = p; saveSettings(); emit settingsChanged();
}
void ShellController::setPinned(const QStringList &p)
{
    if (m_pinned == p) return;
    m_pinned = p; saveSettings(); emit settingsChanged();
}
void ShellController::togglePinned(const QString &appId)
{
    QStringList p = m_pinned;
    if (p.contains(appId)) p.removeAll(appId); else p << appId;
    setPinned(p);
}

QString ShellController::level() const
{
    if (m_effects == "Full" || m_effects == "Balanced" || m_effects == "Basic") return m_effects;
    // Auto: real GPU drivers get the full look; software rendering gets the plain one.
    return m_gpuAccelerated ? "Full" : "Basic";
}

void ShellController::detectGpu()
{
    // The DRM driver bound to the first card tells us whether there is a real GPU.
    const QDir drm("/sys/class/drm");
    for (const QString &card : drm.entryList({"card*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (card.contains('-')) continue;   // connectors like card0-HDMI-A-1
        const QString driver = QFileInfo(QFile::symLinkTarget(drm.filePath(card + "/device/driver"))).fileName();
        if (driver.isEmpty()) continue;
        m_gpuName = driver;
        static const QStringList software{"virtio_gpu", "virtio-pci", "bochs-drm", "bochs", "simpledrm",
                                          "simple-framebuffer", "vkms", "cirrus", "vboxvideo", "vmwgfx"};
        m_gpuAccelerated = !software.contains(driver);
        return;
    }
    m_gpuName = "none";
    m_gpuAccelerated = false;
}

// Decoration colours and blur follow the theme and the effects level.
void ShellController::applyThemeToCompositor()
{
    if (!m_ipc->connected()) return;
    const bool blur = level() == "Full";
    // Wayfire 0.9 takes every option in one call: {"section/option": value, ...}.
    // (It registers "wayfire/set-config-options"; the singular name is not a method.)
    // One call per concern: an unknown option fails the whole call, and the
    // frames matter more than the effects.
    auto set = [this](const QJsonObject &opts) {
        m_ipc->call("wayfire/set-config-options", opts, [opts](const QJsonObject &r) {
            if (r.contains("error")) qWarning() << "ferrix-shell: compositor options" << opts.keys() << ":" << r;
        });
    };
    // Window frames follow the theme (src/decoration draws them).
    set({{"ferrix-decoration/theme", m_theme}});
    // Layer surfaces show up with their scope as app_id.
    // Ferrix apps get it too: their sidebars are frosted.
    set({{"blur/blur_by_default", blur ? "app_id equals \"ferrix-bar\" | app_id equals \"ferrix-dock\" | app_id equals \"ferrix-launcher\" | app_id equals \"ferrix-panel\" | app_id contains \"org.ferrix.\"" : "none"}});
    set({{"animate/duration", m_reduceMotion ? "0ms" : "220ms"}, {"animate/fade_duration", m_reduceMotion ? "0ms" : "180ms"}});
}

// ---- apps and windows -----------------------------------------------------

QVariantList ShellController::apps() const
{
    QVariantList l;
    for (const AppEntry &e : m_apps->entries()) l << e.toMap();
    return l;
}

QVariantMap ShellController::app(const QString &appId) const
{
    if (const AppEntry *e = m_apps->byId(appId)) return e->toMap();
    if (const AppEntry *e = m_apps->forAppId(appId)) return e->toMap();
    return {};
}

QString ShellController::appIdForWindow(const QString &waylandAppId) const
{
    const AppEntry *e = m_apps->forAppId(waylandAppId);
    return e ? e->id : QString();
}

bool ShellController::launch(const QString &appId)
{
    const AppEntry *e = m_apps->byId(appId);
    if (!e) e = m_apps->forAppId(appId);
    if (!e) return false;
    if (!m_apps->launch(*e)) return false;
    m_launching.insert(e->id, QDateTime::currentMSecsSinceEpoch());
    emit launchingChanged();
    // Stop the dock's bounce after a while even if no window ever appears.
    QTimer::singleShot(8000, this, [this, id = e->id] {
        if (m_launching.remove(id)) emit launchingChanged();
    });
    return true;
}

void ShellController::launchOrFocus(const QString &appId)
{
    for (const QVariant &v : m_windows) {
        const QVariantMap w = v.toMap();
        if (w.value("app").toString() == appId) { focusWindow(w.value("id").toInt()); return; }
    }
    launch(appId);
}

void ShellController::focusWindow(int viewId)
{
    m_ipc->call("wm-actions/set-minimized", {{"view_id", viewId}, {"state", false}});
    m_ipc->call("window-rules/focus-view", {{"id", viewId}});
}
void ShellController::minimizeWindow(int viewId, bool minimized)
{
    m_ipc->call("wm-actions/set-minimized", {{"view_id", viewId}, {"state", minimized}});
}
void ShellController::closeWindow(int viewId) { m_ipc->call("window-rules/close-view", {{"id", viewId}}); }
void ShellController::toggleMaximize(int viewId) { m_ipc->call("wm-actions/toggle_maximize", {{"view_id", viewId}}); }
void ShellController::snapWindow(int viewId, const QString &slot)
{
    const QString method = slot == "restore" ? "grid/restore" : "grid/slot_" + slot;
    m_ipc->call(method, {{"view_id", viewId}});
}
void ShellController::toggleOverview() { closePanels(); m_ipc->call("expo/toggle"); }
void ShellController::toggleWindowsOverview() { closePanels(); m_ipc->call("scale/toggle"); }
void ShellController::showDesktop() { m_ipc->call("wm-actions/toggle_showdesktop"); }
void ShellController::setWorkspace(int index)
{
    m_ipc->call("vswitch/set-workspace", {{"x", index}, {"y", 0}});
}

void ShellController::setDockRect(int x, int y, int w, int h)
{
    m_dockRect = QRect(x, y, w, h);
    refreshViews();
}

bool ShellController::compositorConnected() const { return m_ipc->connected(); }

void ShellController::refreshViews()
{
    if (!m_ipc->connected()) return;
    m_ipc->call("window-rules/list-views", {}, [this](const QJsonObject &r) {
        // The reply is the array itself, wrapped by our reader as {"":[...]}? No: the
        // compositor answers with a bare JSON array, which QJsonDocument::object()
        // cannot hold, so WayfireIpc hands it over under the "result" key.
        QJsonArray views = r.value("result").toArray();
        QVariantList list;
        QVariantMap focused;
        bool covered = false;
        for (const auto &v : views) {
            const QJsonObject o = v.toObject();
            if (o.value("role").toString() != "toplevel" || !o.value("mapped").toBool()) continue;
            const QJsonObject g = o.value("geometry").toObject();
            const QRect geom(g.value("x").toInt(), g.value("y").toInt(), g.value("width").toInt(), g.value("height").toInt());
            const QString wlAppId = o.value("app-id").toString();
            const AppEntry *e = m_apps->forAppId(wlAppId);
            QVariantMap w{{"id", o.value("id").toInt()}, {"title", o.value("title").toString()},
                          {"appId", wlAppId}, {"app", e ? e->id : wlAppId},
                          {"name", e ? e->name : (o.value("title").toString().isEmpty() ? wlAppId : o.value("title").toString())},
                          {"icon", e ? e->icon : wlAppId},
                          {"minimized", o.value("minimized").toBool()}, {"focused", o.value("activated").toBool()},
                          {"x", geom.x()}, {"y", geom.y()}, {"width", geom.width()}, {"height", geom.height()}};
            if (o.value("activated").toBool()) focused = w;
            if (!o.value("minimized").toBool() && m_dockRect.isValid() && geom.intersects(m_dockRect)) covered = true;
            list << w;
            if (e && m_launching.remove(e->id)) emit launchingChanged();
        }
        m_windows = list; m_focused = focused; m_dockCovered = covered;
        emit windowsChanged();
    });
}

void ShellController::refreshWorkspace()
{
    m_ipc->call("window-rules/get-focused-output", {}, [this](const QJsonObject &r) {
        const QJsonObject o = r.value("result").toObject();
        const QJsonObject ws = o.value("workspace").toObject();
        m_workspace = ws.value("x").toInt();
        m_workspaceCount = qMax(1, ws.value("grid_width").toInt(1));
        emit workspaceChanged();
    });
}

void ShellController::onEvent(const QString &name, const QJsonObject &)
{
    if (name.startsWith("view-") || name == "output-gain-focus") m_viewRefresh.start();
    if (name == "wset-workspace-changed" || name == "output-wset-changed") refreshWorkspace();
}

void ShellController::openFolder(const QString &path)
{
    if (!QFileInfo(path).isDir()) return;
    if (const AppEntry *files = m_apps->byId("org.ferrix.Files")) m_apps->launch(*files, {path});
}

QString ShellController::openFile(const QString &path)
{
    // Ferrix's own default-app lookup (see src/common/opener.h); never runs programs.
    return ferrix::openDocument(path);
}

void ShellController::openTrash()
{
    const AppEntry *files = m_apps->byId("org.ferrix.Files");
    const QString trash = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Trash/files";
    QDir().mkpath(trash);
    if (files) m_apps->launch(*files, {trash});
}

void ShellController::openSettingsPage(const QString &page)
{
    Q_UNUSED(page);   // Settings app arrives with M5; the quick settings panel covers the basics until then.
}

void ShellController::setOpenPanel(const QString &p)
{
    if (m_openPanel == p) return;
    m_openPanel = p; emit openPanelChanged();
}
void ShellController::togglePanel(const QString &name) { setOpenPanel(m_openPanel == name ? QString() : name); }
void ShellController::closePanels() { setOpenPanel({}); }
void ShellController::toggleLauncher() { togglePanel("launcher"); emit launcherToggled(); }

// ---- facts ----------------------------------------------------------------

void ShellController::tickClock()
{
    const QDateTime now = QDateTime::currentDateTime();
    const QLocale loc = QLocale::system();
    const QString t = loc.toString(now.time(), clockFormat(loc));
    const QString d = loc.toString(now.date(), "ddd d MMM");
    const QString ld = loc.toString(now.date(), "dddd, d MMMM");
    if (t != m_timeText || d != m_dateText) {
        m_timeText = t; m_dateText = d; m_longDateText = ld;
        emit clockChanged();
    }
}

void ShellController::refreshFacts()
{
    // Network: any interface that is up, other than loopback. Wi-Fi if it has a wireless folder.
    QVariantMap net{{"up", false}, {"type", "none"}, {"name", ""}};
    const QDir ifs("/sys/class/net");
    for (const QString &name : ifs.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (name == "lo") continue;
        if (readFile(ifs.filePath(name + "/operstate")) == "up") {
            net["up"] = true; net["name"] = name;
            net["type"] = QFileInfo::exists(ifs.filePath(name + "/wireless")) ? "wifi" : "wired";
            break;
        }
    }
    // Battery, if there is one.
    QVariantMap bat{{"present", false}};
    const QDir ps("/sys/class/power_supply");
    for (const QString &name : ps.entryList({"BAT*"}, QDir::Dirs | QDir::NoDotAndDotDot)) {
        bat["present"] = true;
        bat["percent"] = readFile(ps.filePath(name + "/capacity")).toInt();
        const QString st = readFile(ps.filePath(name + "/status"));
        bat["charging"] = (st == "Charging" || st == "Full");
        break;
    }
    // Backlight, if there is one (set through logind, which allows the session owner).
    QVariantMap bl{{"present", false}};
    const QDir blDir("/sys/class/backlight");
    for (const QString &name : blDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const int max = readFile(blDir.filePath(name + "/max_brightness")).toInt();
        if (max <= 0) continue;
        bl["present"] = true; bl["device"] = name;
        bl["percent"] = qRound(100.0 * readFile(blDir.filePath(name + "/brightness")).toInt() / max);
        bl["max"] = max;
        break;
    }
    // Security facts the Security Center (M5) will grow from. Only what is true today.
    QVariantMap sec;
    sec["verifiedBoot"] = false;                                  // dm-verity and signing arrive in M6
    sec["diskEncrypted"] = QFileInfo::exists("/dev/mapper/root") || readFile("/proc/cmdline").contains("rd.luks");
    sec["firewall"] = !QStandardPaths::findExecutable("nft").isEmpty();   // nftables arrives in M5
    sec["appFirewall"] = !QStandardPaths::findExecutable("opensnitchd").isEmpty();
    sec["usbGuard"] = !QStandardPaths::findExecutable("usbguard").isEmpty();
    sec["x11"] = false;                                           // Xwayland is off in wayfire.ini
    sec["developmentBuild"] = QFileInfo::exists("/home/dev");

    if (net != m_network || bat != m_battery || bl != m_brightness || sec != m_security) {
        m_network = net; m_battery = bat; m_brightness = bl; m_security = sec;
        emit factsChanged();
    }
    refreshSound();
}

void ShellController::refreshSound()
{
    static const QString wpctl = QStandardPaths::findExecutable("wpctl");
    if (wpctl.isEmpty()) { if (!m_sound.isEmpty()) { m_sound = {}; emit factsChanged(); } return; }
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus) {
        const QString out = QString::fromUtf8(p->readAllStandardOutput()).trimmed();   // "Volume: 0.40 [MUTED]"
        p->deleteLater();
        QVariantMap s{{"present", false}};
        if (code == 0 && out.startsWith("Volume:")) {
            s["present"] = true;
            s["percent"] = qRound(out.section(' ', 1, 1).toDouble() * 100);
            s["muted"] = out.contains("MUTED");
        }
        if (s != m_sound) { m_sound = s; emit factsChanged(); }
    });
    p->start(wpctl, {"get-volume", "@DEFAULT_AUDIO_SINK@"});
}

void ShellController::setVolume(int percent)
{
    runDetached({"wpctl", "set-volume", "-l", "1.0", "@DEFAULT_AUDIO_SINK@", QString::number(qBound(0, percent, 100)) + "%"});
    m_sound["percent"] = qBound(0, percent, 100); emit factsChanged();
    QTimer::singleShot(300, this, &ShellController::refreshSound);
}
void ShellController::toggleMute()
{
    runDetached({"wpctl", "set-mute", "@DEFAULT_AUDIO_SINK@", "toggle"});
    QTimer::singleShot(300, this, &ShellController::refreshSound);
}

void ShellController::setBrightness(int percent)
{
    if (!m_brightness.value("present").toBool()) return;
    const uint value = uint(qRound(m_brightness.value("max").toInt() * qBound(1, percent, 100) / 100.0));
    QDBusInterface session("org.freedesktop.login1", "/org/freedesktop/login1/session/auto",
                           "org.freedesktop.login1.Session", QDBusConnection::systemBus());
    session.asyncCall("SetBrightness", "backlight", m_brightness.value("device").toString(), value);
    m_brightness["percent"] = percent; emit factsChanged();
}

void ShellController::runDetached(const QStringList &argv)
{
    if (!argv.isEmpty()) QProcess::startDetached(argv.first(), argv.mid(1));
}

// Power actions go through logind, which checks with polkit that this is the
// active local session. Nothing here runs as root.
void ShellController::lock() { closePanels(); runDetached({"loginctl", "lock-session"}); }
void ShellController::logOut()
{
    closePanels();
    const QString id = qEnvironmentVariable("XDG_SESSION_ID");
    runDetached(id.isEmpty() ? QStringList{"loginctl", "terminate-user", userName()} : QStringList{"loginctl", "terminate-session", id});
}
void ShellController::restart() { closePanels(); runDetached({"systemctl", "reboot"}); }
void ShellController::shutDown() { closePanels(); runDetached({"systemctl", "poweroff"}); }
void ShellController::suspend() { closePanels(); runDetached({"systemctl", "suspend"}); }

QString ShellController::userName() const { return qEnvironmentVariable("USER", QString::fromLocal8Bit(getlogin() ? getlogin() : "")); }
QString ShellController::fullName() const
{
    if (const passwd *pw = getpwuid(getuid())) {
        const QString gecos = QString::fromLocal8Bit(pw->pw_gecos).section(',', 0, 0).trimmed();
        if (!gecos.isEmpty()) return gecos;
    }
    return userName();
}
QString ShellController::hostName() const { return QSysInfo::machineHostName(); }
QString ShellController::version() const
{
    for (const QString &line : readFile("/usr/lib/os-release").split('\n'))
        if (line.startsWith("PRETTY_NAME=")) return line.mid(12).remove('"');
    return "Ferrix";
}
QString ShellController::keyboardLayout() const
{
    const QString ini = readFile("/etc/ferrix/wayfire.ini");
    for (const QString &line : ini.split('\n'))
        if (line.trimmed().startsWith("xkb_layout")) return line.section('=', 1).trimmed().section(',', 0, 0).toUpper();
    return "US";
}

QString ShellController::initials(const QString &name) const
{
    QString out;
    for (const QString &part : name.split(' ', Qt::SkipEmptyParts)) { out += part.at(0).toUpper(); if (out.size() == 2) break; }
    return out;
}

QVariantList ShellController::calendarDays(int year, int month) const
{
    // Six rows of seven, Monday first, with days outside the month marked.
    QVariantList days;
    const QDate first(year, month, 1);
    int offset = first.dayOfWeek() - 1;   // Monday = 0
    QDate d = first.addDays(-offset);
    const QDate today = QDate::currentDate();
    for (int i = 0; i < 42; ++i, d = d.addDays(1))
        days << QVariantMap{{"day", d.day()}, {"inMonth", d.month() == month}, {"today", d == today}};
    return days;
}
