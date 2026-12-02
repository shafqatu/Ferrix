#include "security.h"
#include "sysfacts.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QSet>
#include <QLocale>
#include <QRegularExpression>

namespace {
const QString kService = QStringLiteral("org.ferrix.Security");
const QString kPath = QStringLiteral("/org/ferrix/Security");
const QString kInterface = QStringLiteral("org.ferrix.Security1");
const QString kUsb = QStringLiteral("org.usbguard1");
const QString kUsbDevices = QStringLiteral("/org/usbguard1/Devices");
const QString kUsbPolicy = QStringLiteral("/org/usbguard1/Policy");

QVariant callJson(const QString &method, const QVariantList &args = {})
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kInterface, method);
    m.setArguments(args);
    const QDBusMessage r = QDBusConnection::systemBus().call(m, QDBus::Block, 3000);
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()) return {};
    return QJsonDocument::fromJson(r.arguments().first().toString().toUtf8()).toVariant();
}

// usbguard-dbus answers a(us): (id, rule)
QList<QPair<uint, QString>> idRules(const QString &path, const QString &iface, const QString &method, const QString &query)
{
    QList<QPair<uint, QString>> out;
    QDBusMessage m = QDBusMessage::createMethodCall(kUsb, path, iface, method);
    m << query;
    const QDBusMessage r = QDBusConnection::systemBus().call(m, QDBus::Block, 3000);
    if (r.type() != QDBusMessage::ReplyMessage || r.arguments().isEmpty()) return out;
    const QDBusArgument arg = r.arguments().first().value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd()) {
        uint id = 0;
        QString rule;
        arg.beginStructure();
        arg >> id >> rule;
        arg.endStructure();
        out.append({id, rule});
    }
    arg.endArray();
    return out;
}

QString ruleField(const QString &rule, const QString &field)
{
    const int at = rule.indexOf(field + QStringLiteral(" \""));
    return at < 0 ? QString() : rule.mid(at + field.size() + 2).section(u'"', 0, 0);
}

QString deviceKind(const QString &rule)
{
    static const QRegularExpression triple(QStringLiteral("\\b([0-9a-f]{2}):([0-9a-f]{2}):([0-9a-f]{2})\\b"));
    bool types = false, network = false, storage = false, mouse = false;
    for (auto m = triple.globalMatch(rule.section(QStringLiteral("with-interface"), 1).toLower()); m.hasNext();) {
        const auto x = m.next();
        const QString cls = x.captured(1), sub = x.captured(2), proto = x.captured(3);
        if (cls == QLatin1String("03")) { if (sub == QLatin1String("01") && proto == QLatin1String("02")) mouse = true; else types = true; }
        else if (cls == QLatin1String("02") || cls == QLatin1String("0a") || cls == QLatin1String("e0") || cls == QLatin1String("ef")) network = true;
        else if (cls == QLatin1String("08")) storage = true;
    }
    if (types) return QStringLiteral("keyboard");
    if (network) return QStringLiteral("network");
    if (storage) return QStringLiteral("storage");
    if (mouse) return QStringLiteral("mouse");
    return QStringLiteral("device");
}
}   // namespace

SecurityStatus::SecurityStatus(QObject *parent) : QObject(parent)
{
    QDBusConnection::systemBus().connect(kService, kPath, kInterface, QStringLiteral("Changed"), this, SLOT(serviceChanged()));
    for (const char *signal : {"DevicePresenceChanged", "DevicePolicyChanged"})
        QDBusConnection::systemBus().connect(kUsb, kUsbDevices, QStringLiteral("org.usbguard.Devices1"), QString::fromLatin1(signal), this, SLOT(serviceChanged()));
    refresh();
}

void SecurityStatus::serviceChanged() { refresh(); }

QString SecurityStatus::when(qint64 secs) const
{
    if (secs <= 0) return {};
    const QDateTime t = QDateTime::fromSecsSinceEpoch(secs);
    const QDate today = QDate::currentDate();
    if (t.date() == today) return QLocale().toString(t.time(), QLocale::ShortFormat);
    if (t.date() == today.addDays(-1)) return tr("Yesterday");
    if (t.date().daysTo(today) < 7) return QLocale().dayName(t.date().dayOfWeek(), QLocale::ShortFormat);
    return QLocale().toString(t.date(), QStringLiteral("d MMM"));
}

void SecurityStatus::refresh()
{
    m_status = callJson(QStringLiteral("Status")).toMap();
    const bool service = !m_status.isEmpty();
    m_level = m_status.value(QStringLiteral("level")).toString();
    const bool strict = m_level == QLatin1String("strict");

    QVariantList items;
    int later = 0, warns = 0;
    // key: which guard it is, for the page's picture (service, firewall, appfirewall, usb, remote, apparmor,
    // dns, lock, windows, encryption, secureboot, verified, dev)
    QString key;
    auto add = [&](const QString &title, const QString &detail, const QString &value, const QString &kind) {
        items << QVariantMap{{"key", key}, {"title", title}, {"detail", detail}, {"value", value}, {"kind", kind}};
        if (kind == QLatin1String("none")) ++later;
        if (kind == QLatin1String("warn")) ++warns;
    };

    if (!service) {
        key = "service";
        add(tr("Security service"), tr("Ferrix’s security service isn’t running, so the app firewall and the switches below can’t work."), tr("Off"), "warn");
    }
    // Firewall (nftables): Ferrix's table, read by the service
    key = "firewall";
    if (m_status.value(QStringLiteral("firewall")).toBool())
        add(tr("Firewall"), tr("Connections from outside are blocked. Always on."), tr("On"), "ok");
    else
        add(tr("Firewall"), tr("Its rules aren’t loaded, so connections from outside aren’t blocked."), tr("Off"), "warn");
    // App firewall (OpenSnitch's engine, answered by the service)
    key = "appfirewall";
    if (m_status.value(QStringLiteral("engine")).toMap().value(QStringLiteral("connected")).toBool())
        add(tr("App firewall"), strict ? tr("Every app asks before it goes online the first time.") : tr("Apps you install ask before they go online the first time."), tr("Ask"), "ok");
    else
        add(tr("App firewall"), tr("Its engine isn’t running, so apps go online without asking."), tr("Off"), "warn");
    // USB control (USBGuard)
    key = "usb";
    if (m_status.value(QStringLiteral("usb")).toBool())
        add(tr("USB devices"), strict ? tr("Every new device asks. Blocked while locked.") : tr("New keyboards and network adapters ask. Blocked while locked."), tr("Ask"), "ok");
    else
        add(tr("USB devices"), tr("USB control isn’t running, so any device works when plugged in."), tr("Off"), "warn");
    // Remote access (Control Panel › Sharing): off, or on with until when and
    // who is connected. It's amber while on, but not counted as a problem:
    // someone here turned it on.
    if (service) {
        const QVariantMap remote = m_status.value(QStringLiteral("remote")).toMap();
        const QVariantMap login = remote.value(QStringLiteral("login")).toMap(), desk = remote.value(QStringLiteral("desktop")).toMap();
        const bool lo = login.value(QStringLiteral("on")).toBool(), de = desk.value(QStringLiteral("on")).toBool();
        if (strict || (!lo && !de)) {
            items << QVariantMap{{"key", "remote"}, {"title", tr("Remote access")}, {"value", tr("Off")}, {"kind", "ok"}, {"link", tr("Sharing")}, {"page", "sharing"},
                                 {"detail", strict ? tr("Strict keeps remote login and remote desktop off.") : tr("Nobody can log in or see the screen from another computer.")}};
        } else {
            QStringList parts;
            const auto until = [](const QVariantMap &p) {
                const qint64 t = p.value(QStringLiteral("until")).toLongLong();
                return t > 0 ? tr(" until %1").arg(QDateTime::fromSecsSinceEpoch(t).toString(QStringLiteral("HH:mm"))) : QString();
            };
            if (lo) {
                const int n = login.value(QStringLiteral("sessions")).toList().size();
                parts << tr("Remote login") + until(login) + (n > 0 ? tr(" · %1 connected").arg(n) : QString());
            }
            if (de) parts << tr("Remote desktop") + until(desk) + (desk.value(QStringLiteral("ask"), true).toBool() ? tr(", asks first") : QString());
            items << QVariantMap{{"key", "remote"}, {"title", tr("Remote access")}, {"value", tr("On")}, {"kind", "attention"}, {"link", tr("Open Sharing")}, {"page", "sharing"},
                                 {"detail", parts.join(QStringLiteral("; "))}};
        }
    }
    // App isolation (AppArmor): Ferrix's profiles for the apps that open files from strangers
    const bool apparmor = ferrix::readLine(QStringLiteral("/sys/module/apparmor/parameters/enabled")) == QLatin1String("Y");
    const int confined = QDir(QStringLiteral("/etc/apparmor.d")).entryList({QStringLiteral("ferrix.*")}, QDir::Files).size();
    key = "apparmor";
    if (apparmor && confined > 0)
        add(tr("App isolation"), tr("PDFMason, Mail and the Installer are confined by AppArmor."), tr("On"), "ok");
    else if (apparmor)
        add(tr("App isolation"), tr("AppArmor is on, but Ferrix’s profiles aren’t installed."), tr("On"), "warn");
    else
        add(tr("App isolation"), tr("AppArmor is off in this kernel."), tr("Off"), "warn");
    if (service) {
        key = "dns";
        add(tr("Encrypted DNS"), strict ? tr("Names are looked up encrypted, or not at all.") : tr("Names are looked up encrypted when the network allows it."),
            strict ? tr("Always") : tr("When possible"), "ok");
        key = "lock";
        add(tr("Screen lock"), strict ? tr("Locks after 2 minutes and when the lid closes.") : tr("Locks after 5 minutes and when the lid closes."),
            strict ? tr("2 min") : tr("5 min"), "ok");
    }
    // Window isolation: Wayland only
    key = "windows";
    add(tr("Window isolation"), tr("Apps can’t read other windows or keystrokes."), tr("On"), "ok");
    key = "encryption";
    if (ferrix::rootIsEncrypted()) add(tr("Disk encryption"), tr("Your files can’t be read if the disk is taken out."), tr("On"), "ok");
    else add(tr("Disk encryption"), tr("Set up when Ferrix is installed on a disk."), tr("Later"), "none");
    const int sb = ferrix::secureBootState();
    key = "secureboot";
    if (sb == 1) add(tr("Secure Boot"), tr("Only signed code can start this computer."), tr("On"), "ok");
    else if (sb == 0) add(tr("Secure Boot"), tr("Off in the firmware settings. Ferrix’s signed start arrives with the installer."), tr("Later"), "none");
    key = "verified";
    add(tr("Verified system"), tr("Arrives with automatic updates."), tr("Later"), "none");
    const bool dev = QFileInfo::exists(QStringLiteral("/home/dev"));
    key = "dev";
    if (dev) add(tr("Development build"), tr("This is a test build with a “dev” account whose password is public."), tr("Test only"), "warn");

    QVariantMap overall;
    const int realWarns = warns - (dev ? 1 : 0);
    if (realWarns > 0) {
        overall = {{"title", tr("Some protection is off")}, {"sub", tr("What’s off is marked in amber below, with why.")}, {"kind", "warn"}};
    } else if (dev) {
        overall = {{"title", tr("Protected, but this is a development build")},
                   {"sub", tr("It has a test account with a known password. %n part(s) still to come.", "", later)}, {"kind", "warn"}};
    } else if (later > 0) {
        overall = {{"title", tr("Protected, with %n part(s) still to come", "", later)},
                   {"sub", strict ? tr("Strict: every app and every new device asks first.") : tr("Standard: protected without getting in your way.")}, {"kind", "ok"}};
    } else {
        overall = {{"title", tr("This computer is protected")}, {"sub", tr("Everything below is on.")}, {"kind", "ok"}};
    }

    m_items = items;
    m_overall = overall;
    m_apps = service ? callJson(QStringLiteral("Apps")).toList() : QVariantList();
    m_activity = service ? callJson(QStringLiteral("Activity")).toList().mid(0, 30) : QVariantList();
    readDevices();
    emit changed();
}

void SecurityStatus::readDevices()
{
    m_devices.clear();
    const auto present = idRules(kUsbDevices, QStringLiteral("org.usbguard.Devices1"), QStringLiteral("listDevices"), QStringLiteral("match"));
    const auto remembered = idRules(kUsbPolicy, QStringLiteral("org.usbguard.Policy1"), QStringLiteral("listRules"), QString());
    QSet<QString> rememberedHashes;
    QHash<QString, uint> ruleByHash;
    for (const auto &[id, rule] : remembered) {
        const QString hash = ruleField(rule, QStringLiteral("hash"));
        if (!hash.isEmpty()) { rememberedHashes.insert(hash); ruleByHash.insert(hash, id); }
    }
    QSet<QString> shown;
    for (const auto &[id, rule] : present) {
        const QString name = ruleField(rule, QStringLiteral("name"));
        const QString hash = ruleField(rule, QStringLiteral("hash"));
        const QString kind = deviceKind(rule);
        if (kind == QLatin1String("device") && rule.contains(QLatin1String("with-interface 09:"))) continue;   // hubs
        if (name.isEmpty() && rule.contains(QLatin1String("09:00:"))) continue;
        const bool allowed = rule.startsWith(QLatin1String("allow"));
        const bool isRemembered = rememberedHashes.contains(hash);
        shown.insert(hash);
        m_devices << QVariantMap{{"id", id}, {"ruleId", ruleByHash.value(hash)}, {"name", name.isEmpty() ? tr("A USB device") : name}, {"kind", kind},
                                 {"state", allowed ? "allow" : "block"}, {"present", true}, {"remembered", isRemembered},
                                 {"sub", isRemembered ? (allowed ? tr("Allowed by you · remembered") : tr("Blocked by you · remembered"))
                                         : allowed ? tr("Connected now") : tr("Blocked until someone allows it")}};
    }
    for (const auto &[id, rule] : remembered) {
        const QString hash = ruleField(rule, QStringLiteral("hash"));
        if (shown.contains(hash)) continue;
        m_devices << QVariantMap{{"id", 0u}, {"ruleId", id}, {"name", ruleField(rule, QStringLiteral("name"))}, {"kind", deviceKind(rule)},
                                 {"state", rule.startsWith(QLatin1String("allow")) ? "allow" : "block"}, {"present", false}, {"remembered", true},
                                 {"sub", rule.startsWith(QLatin1String("allow")) ? tr("Allowed by you · not plugged in") : tr("Blocked by you · not plugged in")}};
    }
}

void SecurityStatus::call(const QString &method, const QVariantList &args, bool interactive)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kInterface, method);
    m.setArguments(args);
    if (interactive) m.setInteractiveAuthorizationAllowed(true);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, interactive ? 5 * 60 * 1000 : 10000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusMessage r = w->reply();
        m_error = r.type() == QDBusMessage::ErrorMessage
                      ? (r.errorName() == QLatin1String("org.freedesktop.DBus.Error.AccessDenied") ? tr("That needs an administrator’s password.") : r.errorMessage())
                      : QString();
        refresh();
    });
}

void SecurityStatus::setLevel(const QString &level) { call(QStringLiteral("SetLevel"), {level}, true); }

void SecurityStatus::setAppRule(const QString &key, const QString &verdict) { call(QStringLiteral("SetAppRule"), {key, verdict}); }

void SecurityStatus::setDevice(uint id, bool allow)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kUsb, kUsbDevices, QStringLiteral("org.usbguard.Devices1"), QStringLiteral("applyDevicePolicy"));
    m << id << uint(allow ? 0 : 1) << true;
    QDBusConnection::systemBus().call(m, QDBus::Block, 5000);
    refresh();
}

void SecurityStatus::forgetDevice(uint ruleId)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kUsb, kUsbPolicy, QStringLiteral("org.usbguard.Policy1"), QStringLiteral("removeRule"));
    m << ruleId;
    QDBusConnection::systemBus().call(m, QDBus::Block, 5000);
    refresh();
}
