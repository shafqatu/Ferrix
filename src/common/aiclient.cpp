#include "aiclient.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>

namespace {
const QString kService = QStringLiteral("org.ferrix.AI");
const QString kPath = QStringLiteral("/org/ferrix/AI");
const QString kIface = QStringLiteral("org.ferrix.AI1");

// The person's language, for the answer to be in ("sv", "pt_BR", "zh_CN"): as
// Ferrix's own words choose it (src/language: LANGUAGE's first, unless LANG is
// C), even where Ferrix has no words of its own in it; "" for none.
QString personLanguage()
{
    QString wanted = qEnvironmentVariable("LC_ALL", qEnvironmentVariable("LANG"));
    if (wanted.isEmpty() || wanted.startsWith(u"C.") || wanted == u"C" || wanted == u"POSIX") return {};
    if (const QString list = qEnvironmentVariable("LANGUAGE"); !list.isEmpty()) wanted = list.section(u':', 0, 0);
    return wanted.section(u'.', 0, 0).section(u'@', 0, 0);
}

// Control Panel's pages (src/controlpanel/Items.js) and their FxIcon
struct Page { const char *id, *label, *icon; };
const Page kPages[] = {
    {"appearance", "Appearance", "appearance"}, {"wallpaper", "Wallpaper", "wallpaper"}, {"fonts", "Fonts", "fonts"},
    {"desktop", "Desktop & Dock", "desktop"}, {"notifications", "Notifications", "notifications"}, {"webapps", "Web Apps", "webapps"},
    {"language", "Language & Region", "language"}, {"accessibility", "Accessibility", "accessibility"}, {"users", "Users", "users"},
    {"displays", "Displays", "displays"}, {"screenshot", "Screenshot & Recording", "screenshot"}, {"sound", "Sound", "sound"},
    {"network", "Network", "network"}, {"bluetooth", "Bluetooth", "bluetooth"}, {"input", "Keyboard & Mouse", "input"},
    {"printers", "Printers & Scanners", "printers"}, {"power", "Power & Battery", "power"}, {"hardware", "Hardware", "hardware"},
    {"drivers", "Drivers", "drivers"}, {"sharing", "Sharing & Casting", "cast"}, {"tasks", "Task Manager", "taskmanager"},
    {"disks", "Disks", "diskusage"}, {"env", "Environment & Aliases", "env"}, {"software", "Software", "software"},
    {"updates", "Updates & Recovery", "updates"}, {"backup", "Backup", "backup"}, {"about", "About", "about"},
    {"security", "Security Center", "security"}, {"netmonitor", "Network Monitor", "netmonitor"}, {"certificates", "Certificates", "certificates"},
    {"privacy", "Privacy", "privacy"}, {"ai", "AI Assistant", "ai"}};

// The settings the assistant may offer to change: comfort only, never
// security, sharing or anything that needs an administrator. Ask Professor
// applies them (each after a confirm box saying what changes).
struct Setting { const char *key, *label; QStringList values; };
const QList<Setting> &settings()
{
    static const QList<Setting> list{
        {"theme", "Theme", {"Frosted", "Glass", "Gel", "Unix Classic", "Gray Classic", "Mono"}},
        {"dark", "Dark look", {"on", "off"}},
        {"nightLight", "Night light", {"on", "off"}},
        {"reduceMotion", "Reduce motion", {"on", "off"}},
        {"reduceTransparency", "Reduce transparency", {"on", "off"}},
        {"doNotDisturb", "Do not disturb", {"on", "off"}},
        {"dockPosition", "Where the dock sits", {"bottom", "left", "right"}},
        {"topBarSize", "Top bar size", {"Compact", "Standard", "Large"}}};
    return list;
}

QVariantMap parse(const QString &json) { return QJsonDocument::fromJson(json.toUtf8()).object().toVariantMap(); }
}   // namespace

AiClient::AiClient(QObject *parent)
    : QObject(parent)
{
    m_sample = qEnvironmentVariable("FERRIX_AI_SAMPLE");
    m_refreshSoon.setSingleShot(true);
    m_refreshSoon.setInterval(150);
    connect(&m_refreshSoon, &QTimer::timeout, this, &AiClient::refresh);
    if (!m_sample.isEmpty()) {
        m_checked = true;
        QFile f(m_sample);
        if (f.open(QIODevice::ReadOnly)) setStatus(QJsonDocument::fromJson(f.readAll()).object().toVariantMap());
        return;
    }
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(kService, kPath, kIface, QStringLiteral("Changed"), &m_refreshSoon, SLOT(start()));
    bus.connect(kService, kPath, kIface, QStringLiteral("Token"), this, SLOT(onToken(QString,QString)));
    bus.connect(kService, kPath, kIface, QStringLiteral("Done"), this, SLOT(onDone(QString,QString)));
    bus.connect(kService, kPath, kIface, QStringLiteral("Failed"), this, SLOT(onFailed(QString,QString)));
    refresh();
}

AiClient *AiClient::instance()
{
    static AiClient *client = new AiClient;
    return client;
}

void AiClient::refresh()
{
    if (!m_sample.isEmpty()) return;
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kIface, QStringLiteral("Status"));
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 20000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QString> r = *w;
        if (r.isError()) {
            if (present() || !m_checked) { m_checked = true; setStatus({}); }
            return;
        }
        m_checked = true;
        setStatus(parse(r.value()));
    });
}

void AiClient::setStatus(const QVariantMap &s)
{
    m_status = s;
    emit changed();
}

void AiClient::setError(const QString &e)
{
    if (m_error == e) return;
    m_error = e;
    emit errorChanged();
}

void AiClient::clearError() { setError({}); }

void AiClient::call(const QString &method, const QVariantList &args, const QString &doing)
{
    if (!m_sample.isEmpty()) return;
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kIface, method);
    m.setArguments(args);
    m_busy = doing;
    emit busyChanged();
    // Calls that need an administrator wait for the password
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 5 * 60 * 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<> r = *w;
        m_busy.clear();
        emit busyChanged();
        if (r.isError()) {
            const QString name = r.error().name();
            if (name == QLatin1String("org.freedesktop.DBus.Error.AccessDenied")) setError(tr("Not allowed."));
            else if (name != QLatin1String("org.freedesktop.DBus.Error.NoReply")) setError(r.error().message());
        }
        refresh();
    });
}

void AiClient::setOn(bool on) { call(QStringLiteral("SetOn"), {on}, on ? tr("Turning on") : tr("Turning off")); }
void AiClient::download(const QString &id) { call(QStringLiteral("Download"), {id}, tr("Starting the download")); }
void AiClient::cancelDownload() { call(QStringLiteral("CancelDownload"), {}, tr("Stopping the download")); }
void AiClient::use(const QString &id) { call(QStringLiteral("Use"), {id}, tr("Switching")); }
void AiClient::remove(const QString &id) { call(QStringLiteral("Remove"), {id}, tr("Removing")); }
void AiClient::setIdle(int minutes) { call(QStringLiteral("SetIdle"), {minutes}, QString()); }
void AiClient::setSee(const QString &key, bool on) { call(QStringLiteral("SetSee"), {key, on}, QString()); }
void AiClient::setOffice(const QString &key, bool on) { call(QStringLiteral("SetOffice"), {key, on}, QString()); }
void AiClient::setGpu(const QString &mode) { call(QStringLiteral("SetGpu"), {mode}, QString()); }
void AiClient::pause(int minutes) { call(QStringLiteral("Pause"), {minutes}, tr("Pausing")); }
void AiClient::resume() { call(QStringLiteral("Resume"), {}, QString()); }
void AiClient::sleep() { call(QStringLiteral("Sleep"), {}, tr("Freeing the memory")); }

QString AiClient::ask(const QVariantMap &request)
{
    const QString local = QStringLiteral("q%1").arg(m_next++);
    if (!m_sample.isEmpty()) {
        QTimer::singleShot(300, this, [this, local, request] { sampleAnswer(local, request); });
        return local;
    }
    QVariantMap req = request;
    if (!req.contains(QStringLiteral("language")))
        if (const QString l = personLanguage(); !l.isEmpty()) req.insert(QStringLiteral("language"), l);
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kIface, QStringLiteral("Ask"));
    m.setArguments({QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(req)).toJson(QJsonDocument::Compact))});
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 60 * 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, local](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QString> r = *w;
        if (r.isError()) {
            emit failed(local, r.error().message());
            return;
        }
        m_ids.insert(r.value(), local);
        // Anything that came before the id did
        for (const QString &line : m_early.take(r.value())) {
            const QString kind = line.section(QLatin1Char('\t'), 0, 0), rest = line.section(QLatin1Char('\t'), 1);
            if (kind == QLatin1String("T")) emit token(local, rest);
            else if (kind == QLatin1String("D")) { QVariantMap d = parse(rest); d.insert(QStringLiteral("ref"), r.value()); emit done(local, d); m_ids.remove(r.value()); }
            else if (kind == QLatin1String("F")) { emit failed(local, rest); m_ids.remove(r.value()); }
        }
    });
    return local;
}

void AiClient::onToken(const QString &id, const QString &text)
{
    if (!m_ids.contains(id)) { m_early[id].append(QStringLiteral("T\t") + text); return; }
    emit token(m_ids.value(id), text);
}

void AiClient::onDone(const QString &id, const QString &result)
{
    if (!m_ids.contains(id)) { m_early[id].append(QStringLiteral("D\t") + result); return; }
    QVariantMap r = parse(result);
    r.insert(QStringLiteral("ref"), id);    // what used() names
    emit done(m_ids.take(id), r);
}

void AiClient::onFailed(const QString &id, const QString &why)
{
    if (!m_ids.contains(id)) { m_early[id].append(QStringLiteral("F\t") + why); return; }
    emit failed(m_ids.take(id), why);
}

void AiClient::stop(const QString &id)
{
    const QString service = m_ids.key(id);
    if (service.isEmpty()) return;
    call(QStringLiteral("Stop"), {service}, QString());
}

void AiClient::used(const QString &id, const QString &what)
{
    // The service id is gone once the answer is done; Ask Professor passes the one done() gave
    if (!m_sample.isEmpty()) return;
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kIface, QStringLiteral("Used"));
    m.setArguments({id, what});
    QDBusConnection::systemBus().asyncCall(m);
}

void AiClient::loadLog(bool everyone)
{
    if (!m_sample.isEmpty()) {
        emit logLoaded(m_status.value(QStringLiteral("sampleLog")).toList(), everyone);
        return;
    }
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kIface, QStringLiteral("Log"));
    m.setArguments({everyone});
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 5 * 60 * 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, everyone](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        QDBusPendingReply<QString> r = *w;
        if (r.isError()) {
            setError(r.error().name() == QLatin1String("org.freedesktop.DBus.Error.AccessDenied") ? tr("Not allowed.") : r.error().message());
            return;
        }
        emit logLoaded(QJsonDocument::fromJson(r.value().toUtf8()).array().toVariantList(), everyone);
    });
}

QVariantMap AiClient::suggestCatalog() const
{
    QVariantList pages, apps, sets;
    for (const Page &p : kPages) pages.append(QVariantMap{{"id", QString::fromLatin1(p.id)}, {"label", QString::fromLatin1(p.label)}});
    // Apps people can open: what Apps shows
    QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    dirs << QStringLiteral("/var/lib/flatpak/exports/share/applications");
    QSet<QString> seen;
    for (const QString &dir : std::as_const(dirs)) {
        for (const QString &name : QDir(dir).entryList({QStringLiteral("*.desktop")}, QDir::Files, QDir::Name)) {
            if (seen.contains(name) || apps.size() >= 60) continue;
            QSettings d(dir + QLatin1Char('/') + name, QSettings::IniFormat);
            d.beginGroup(QStringLiteral("Desktop Entry"));
            if (d.value(QStringLiteral("NoDisplay")).toString() == QLatin1String("true") || d.value(QStringLiteral("Hidden")).toString() == QLatin1String("true")
                || d.value(QStringLiteral("Type")).toString() != QLatin1String("Application"))
                continue;
            seen.insert(name);
            apps.append(QVariantMap{{"id", name.chopped(8)}, {"name", d.value(QStringLiteral("Name")).toString()}});
        }
    }
    for (const Setting &s : settings())
        sets.append(QVariantMap{{"key", QString::fromLatin1(s.key)}, {"label", QString::fromLatin1(s.label)}, {"values", s.values}});
    return {{"pages", pages}, {"apps", apps}, {"settings", sets}};
}

QVariantMap AiClient::describe(const QVariantMap &s) const
{
    const QString what = s.value(QStringLiteral("do")).toString();
    if (what == QLatin1String("page")) {
        for (const Page &p : kPages)
            if (s.value(QStringLiteral("id")).toString() == QLatin1String(p.id))
                return {{"label", tr("Open %1").arg(QString::fromLatin1(p.label))}, {"does", tr("Control Panel › %1").arg(QString::fromLatin1(p.label))},
                        {"icon", QString::fromLatin1(p.icon)}, {"confirm", QString()}};
    } else if (what == QLatin1String("app")) {
        const QString id = s.value(QStringLiteral("id")).toString();
        QString name = id;
        const QVariantList apps = suggestCatalog().value(QStringLiteral("apps")).toList();
        for (const QVariant &a : apps)
            if (a.toMap().value(QStringLiteral("id")).toString() == id) name = a.toMap().value(QStringLiteral("name")).toString();
        return {{"label", tr("Open %1").arg(name)}, {"does", tr("Starts the app")}, {"icon", QString()}, {"app", id}, {"confirm", QString()}};
    } else if (what == QLatin1String("copy")) {
        return {{"label", tr("Copy the answer")}, {"does", tr("To the clipboard")}, {"icon", QString()}, {"confirm", QString()}};
    } else if (what == QLatin1String("set")) {
        const QString key = s.value(QStringLiteral("key")).toString(), value = s.value(QStringLiteral("value")).toString();
        for (const Setting &st : settings()) {
            if (key != QLatin1String(st.key)) continue;
            const QString label = QString::fromLatin1(st.label);
            const bool onOff = st.values == QStringList{QStringLiteral("on"), QStringLiteral("off")};
            const QString title = onOff ? (value == QLatin1String("on") ? tr("Turn on %1").arg(label) : tr("Turn off %1").arg(label))
                                        : tr("%1: %2").arg(label, value);
            const QString confirm = onOff ? (value == QLatin1String("on") ? tr("Turn %1 on?").arg(label) : tr("Turn %1 off?").arg(label))
                                          : tr("Change %1 to %2?").arg(label.toLower(), value);
            return {{"label", title}, {"does", tr("Changes a setting; asks first")}, {"icon", QString()}, {"confirm", confirm}};
        }
    }
    return {};
}

QString AiClient::bytes(double n) const
{
    if (n >= 1e9) return QStringLiteral("%1 GB").arg(QString::number(n / 1e9, 'f', 1));
    if (n >= 1e6) return QStringLiteral("%1 MB").arg(qRound(n / 1e6));
    if (n >= 1e3) return QStringLiteral("%1 KB").arg(qRound(n / 1e3));
    return QStringLiteral("%1 bytes").arg(qRound(n));
}

// For pictures: a made-up answer, streamed a word at a time
void AiClient::sampleAnswer(const QString &id, const QVariantMap &request)
{
    const bool explain = request.value(QStringLiteral("purpose")).toString() == QLatin1String("explain");
    // Something handed (selected text, a file): the boards' packing list
    const bool handed = !request.value(QStringLiteral("handed")).toList().isEmpty();
    const QString text = explain
        ? tr("Stellar Chat is a chat app from the store. The address carries its own name, and 443 is the usual port for encrypted "
             "traffic, so this looks like the app reaching its own server to fetch your messages. If you allow it, your chats arrive "
             "and send. If you block it, the app opens but stays offline.")
        : handed
        ? tr("It’s a good list. For two nights by the sea I’d add:\n\n1. Tent pegs, a mallet and a groundsheet.\n2. Matches or a lighter "
             "for the stove.\n3. Warm layers and hats: nights on the coast get cold.\n\nA spare gas canister is worth it too, in case "
             "the first one runs out.")
        : tr("In the call, press Huddle Meet’s Share button. Ferrix then asks what to share:\n\n1. Pick the whole screen or one window "
             "in Ferrix’s picker.\n2. A red “Screen shared” light stays in the top bar while you share.\n3. Click that light, or Stop in "
             "the call, to end it.\n\nIf Share does nothing, Huddle Meet may not be allowed to ask: Control Panel › Privacy has the switch.");
    const QStringList words = text.split(QLatin1Char(' '));
    auto *t = new QTimer(this);
    t->setInterval(25);
    auto *i = new int(0);
    connect(t, &QTimer::timeout, this, [this, t, i, words, id, explain, handed] {
        if (*i < words.size()) {
            emit token(id, (*i ? QStringLiteral(" ") : QString()) + words.at(*i));
            ++*i;
            return;
        }
        t->stop();
        t->deleteLater();
        delete i;
        QVariantList sugg;
        if (handed && !explain)
            sugg = {QVariantMap{{"do", "copy"}}};
        else if (!explain)
            sugg = {QVariantMap{{"do", "page"}, {"id", "privacy"}}, QVariantMap{{"do", "set"}, {"key", "doNotDisturb"}, {"value", "on"}}, QVariantMap{{"do", "copy"}}};
        emit done(id, {{"text", words.join(QLatin1Char(' '))}, {"ms", explain ? 2800 : handed ? 3200 : 4100}, {"model", "qwen3-8b"}, {"modelName", "Qwen3 8B"},
                       {"suggestions", sugg}, {"ref", id}});
    });
    t->start();
}
