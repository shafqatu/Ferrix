#include "installer.h"
#include "installedpackages.h"
#include "storematch.h"

#include "activation.h"
#include "launch.h"
#include "opener.h"
#include "packageinfo.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>

#include <pwd.h>
#include <sys/xattr.h>
#include <unistd.h>

namespace
{
const char *kAppsBox = "/usr/libexec/ferrix/ferrix-apps-box";

QString s_path;
bool s_askNow = false;
QString s_show;

QString niceSize(double b)
{
    if (b <= 0) return {};
    return ferrix::packageSizeText(qint64(b));
}

// Starts an installed app (a desktop id) as Ferrix's launcher does, a user
// service in app.slice, by asking systemd --user over the session bus itself
// (ferrix-open's launch.cpp): the Installer is confined, and systemd-run,
// entered from its profile with a scrubbed environment, couldn't find the bus
bool startDesktopApp(const QString &id, const QStringList &args = {})
{
    QStringList argv = ferrix::appCommand(id, QString());
    argv.removeAll(QString());
    if (argv.isEmpty()) return false;
    argv += args;
    if (!argv.first().startsWith(u'/')) argv[0] = QStandardPaths::findExecutable(argv.first());
    if (argv.first().isEmpty()) return false;
    // With a token for the person's click, so the app comes forward (src/common/activation.h)
    return ferrixopen::startApp(argv, id, ferrix::appName(id), QDir::homePath(), ferrix::launchToken()).isEmpty();
}

// An app that may be running already (or that D-Bus starts): hand it a token
// for the person's click first (org.freedesktop.Application.Activate), so the
// window that the next call shows comes forward. Without it Wayfire leaves it
// behind this window.
void handTokenTo(const QString &service, const QString &path)
{
    QDBusMessage m = QDBusMessage::createMethodCall(service, path, QStringLiteral("org.freedesktop.Application"), QStringLiteral("Activate"));
    m << ferrix::activationPlatformData(ferrix::launchToken());
    QDBusConnection::sessionBus().call(m, QDBus::Block, 10000);
}

// "today", "yesterday", "on 2 Dec"
QString whenText(const QDateTime &utc)
{
    if (!utc.isValid()) return {};
    const QDate day = utc.toLocalTime().date(), today = QDate::currentDate();
    if (day == today) return QObject::tr("today");
    if (day == today.addDays(-1)) return QObject::tr("yesterday");
    return QObject::tr("on %1").arg(QLocale().toString(day, QStringLiteral("d MMM")));
}

// Who fetched it, from the mark Downloads leaves ("firefox", "you", an app's name)
QString byText(const QString &via)
{
    if (via == QLatin1String("firefox")) return QStringLiteral("Firefox");
    if (via == QLatin1String("you")) return QObject::tr("Ferrix Downloads");
    return via;
}

QString downloadedLine(const QString &site, const QDateTime &when, const QString &by)
{
    QString line = QObject::tr("Downloaded from %1").arg(site);
    if (const QString w = whenText(when); !w.isEmpty()) line += u' ' + w;
    if (!by.isEmpty()) line += u' ' + QObject::tr("by %1").arg(by);
    return line;
}

// Where a download came from, as Downloads and browsers mark it
QVariantMap originOf(const QString &path)
{
    auto attr = [&](const char *name) {
        char buf[4096];
        const ssize_t n = ::getxattr(QFile::encodeName(path).constData(), name, buf, sizeof buf);
        return n > 0 ? QString::fromUtf8(buf, int(n)).trimmed() : QString();
    };
    const QString via = attr("user.ferrix.via");
    const QDateTime when = QDateTime::fromString(attr("user.ferrix.downloaded"), Qt::ISODate);
    const QString sum = attr("user.ferrix.checksum");
    QVariantMap m{{"known", true}, {"locked", false}};
    if (sum.endsWith(QLatin1String(" match"))) {
        m.insert("check", QObject::tr("checksum matches"));
        m.insert("tone", "ok");
    } else if (sum.endsWith(QLatin1String(" kept"))) {
        m.insert("check", QObject::tr("checksum didn’t match, kept anyway"));
        m.insert("tone", "warn");
    }
    if (via == QLatin1String("nearby")) {
        const QString from = attr("user.ferrix.from");
        QString line = from.isEmpty() ? QObject::tr("Received with Nearby Share") : QObject::tr("Received from %1 with Nearby Share").arg(from);
        if (const QString w = whenText(when); !w.isEmpty()) line += u' ' + w;
        m.insert("line", line);
        return m;
    }
    const QUrl origin(attr("user.xdg.origin.url"));
    QString site = origin.host();
    if (site.startsWith(QLatin1String("www."))) site = site.mid(4);
    if (site.isEmpty()) return {{"known", false}, {"line", QObject::tr("Where it came from isn’t recorded")}, {"locked", false}};
    m.insert("site", site);
    m.insert("line", downloadedLine(site, when, byText(via)));
    return m;
}

// The two boxes as people see them (the badge letter and colour are Lockers')
QVariantMap boxFor(const QString &system)
{
    if (system == QStringLiteral("fedora"))
        return {{"system", "fedora"}, {"title", QObject::tr("Fedora box")}, {"os", QStringLiteral("Fedora 45")}, {"letter", "F"}, {"hue", "#2563EB"}};
    return {{"system", "debian"}, {"title", QObject::tr("Debian apps box")}, {"os", QStringLiteral("Debian 13")}, {"letter", "D"}, {"hue", "#BE123C"}};
}
}   // namespace

void Installer::setStart(const QString &path, bool askNow, const QString &show)
{
    s_path = path;
    s_askNow = askNow;
    s_show = show;
}

Installer::Installer(QObject *parent) : QObject(parent)
{
    m_path = QFileInfo(s_path).absoluteFilePath();
    // What's known at once (the cache, or a guess from the file's name),
    // then the package read in full in the background
    m_info = ferrix::cachedPackageInfo(m_path).toMap();
    m_info.insert(QStringLiteral("checked"), false);
    m_state = s_askNow ? QStringLiteral("ask") : QStringLiteral("package");
    const QString kind = m_info.value(QStringLiteral("kind")).toString();
    m_box = boxFor(kind == QStringLiteral("rpm") ? QStringLiteral("fedora") : QStringLiteral("debian"));
    if (!s_show.isEmpty() && qEnvironmentVariableIsSet("FERRIX_INSTALLER_SAMPLE")) {
        sample(s_show);
        return;
    }
    // Locked by Downloads (no permissions at all: its checksum didn't match).
    // Nothing in it is read; Downloads says where it came from.
    const QFileInfo file(m_path);
    if (file.isFile() && file.permissions() == QFileDevice::Permissions() && file.ownerId() == ::getuid()) {
        m_state = QStringLiteral("locked");
        m_origin = {{"known", false}, {"locked", true}};
        askDownloads();
        return;
    }
    m_origin = originOf(m_path);
    auto *watcher = new QFutureWatcher<ferrix::PackageInfo>(this);
    connect(watcher, &QFutureWatcher<ferrix::PackageInfo>::finished, this, [this, watcher] {
        watcher->deleteLater();
        const ferrix::PackageInfo p = watcher->result();
        m_info = p.toMap();
        m_info.insert(QStringLiteral("checked"), true);
        m_info.insert(QStringLiteral("sha256"), p.sha256);
        m_checked = true;
        // The store's copy (a .deb or .rpm only: a single-file app is its own thing)
        if (p.canInstall && (p.kind == QStringLiteral("deb") || p.kind == QStringLiteral("rpm"))) {
            auto *w = new QFutureWatcher<QVariantMap>(this);
            connect(w, &QFutureWatcher<QVariantMap>::finished, this, [this, w] {
                w->deleteLater();
                m_store = w->result();
                m_storeLooked = true;
                afterChecked();
            });
            w->setFuture(QtConcurrent::run(storematch::find, p));
        } else {
            m_storeLooked = true;
            afterChecked();
        }
    });
    watcher->setFuture(QtConcurrent::run(ferrix::checkPackage, m_path));
    if (kind == QStringLiteral("deb") || kind == QStringLiteral("rpm") || kind == QStringLiteral("appimage")) lookUpBox();
}

// Whether the box is here already, and if not how big it is to get
void Installer::lookUpBox()
{
    const QString system = m_box.value(QStringLiteral("system")).toString();
    auto *p = new QProcess(this);
    connect(p, &QProcess::finished, this, [this, p] {
        p->deleteLater();
        const QJsonObject o = QJsonDocument::fromJson(p->readAllStandardOutput().split('\n').value(0)).object();
        if (o.isEmpty()) return;
        for (auto it = o.begin(); it != o.end(); ++it) m_box.insert(it.key(), it.value().toVariant());
        m_box.insert(QStringLiteral("sizeText"), niceSize(o.value(QStringLiteral("size")).toDouble()));
        const QString made = o.value(QStringLiteral("made")).toString();
        if (!made.isEmpty()) m_box.insert(QStringLiteral("madeText"), QLocale().toString(QDateTime::fromString(made.left(19), Qt::ISODate).date(), QStringLiteral("d MMM")));
        emit changed();
    });
    p->start(QString::fromLatin1(kAppsBox), {QStringLiteral("size"), system});
    // An .rpm's question shows the Debian apps box beside the Fedora box
    if (system != QStringLiteral("fedora")) return;
    auto *d = new QProcess(this);
    connect(d, &QProcess::finished, this, [this, d] {
        d->deleteLater();
        const QJsonObject o = QJsonDocument::fromJson(d->readAllStandardOutput().split('\n').value(0)).object();
        m_box.insert(QStringLiteral("debianHere"), o.value(QStringLiteral("here")).toBool());
        m_box.insert(QStringLiteral("debianApps"), o.value(QStringLiteral("apps")).toInt());
        const QString made = o.value(QStringLiteral("made")).toString();
        if (!made.isEmpty()) m_box.insert(QStringLiteral("debianMade"), QLocale().toString(QDateTime::fromString(made.left(19), Qt::ISODate).date(), QStringLiteral("d MMM")));
        emit changed();
    });
    d->start(QString::fromLatin1(kAppsBox), {QStringLiteral("size"), QStringLiteral("debian")});
}

void Installer::afterChecked()
{
    if (!m_checked || !m_storeLooked) return;
    const QString kind = m_info.value(QStringLiteral("kind")).toString();
    const bool boxKind = kind == QStringLiteral("deb") || kind == QStringLiteral("rpm") || kind == QStringLiteral("appimage");
    if (boxKind && !m_info.value(QStringLiteral("canInstall")).toBool() && (m_state == QStringLiteral("package") || m_state == QStringLiteral("ask"))) {
        m_state = QStringLiteral("cant");
    } else if (!m_store.isEmpty() && (m_state == QStringLiteral("package") || m_state == QStringLiteral("ask"))) {
        m_state = QStringLiteral("store");
    }
    emit changed();
}

bool Installer::startedAsking() const { return s_askNow; }

QString Installer::userName() const
{
    if (qEnvironmentVariableIsSet("FERRIX_INSTALLER_SAMPLE")) return QStringLiteral("Alex");   // pictures show made-up people
    const passwd *pw = getpwuid(getuid());
    if (!pw) return {};
    const QString gecos = QString::fromUtf8(pw->pw_gecos).section(u',', 0, 0).trimmed();
    return gecos.isEmpty() ? QString::fromUtf8(pw->pw_name) : gecos;
}

void Installer::setState(const QString &s, const QString &error)
{
    m_state = s;
    m_error = error;
    emit changed();
}

void Installer::ask()
{
    if (m_state == QStringLiteral("package") || m_state == QStringLiteral("store")) setState(QStringLiteral("ask"));
}

void Installer::back()
{
    if (m_state != QStringLiteral("ask")) return;
    if (s_askNow && m_store.isEmpty()) QCoreApplication::quit();   // the question was all this window was for
    else setState(m_store.isEmpty() ? QStringLiteral("package") : QStringLiteral("store"));
}

void Installer::setStage(const QString &key, const QString &state, const QString &sub)
{
    bool before = true;
    for (QVariant &v : m_stages) {
        QVariantMap s = v.toMap();
        if (s.value(QStringLiteral("key")).toString() == key) {
            s.insert(QStringLiteral("state"), state);
            if (!sub.isEmpty()) s.insert(QStringLiteral("sub"), sub);
            before = false;
        } else if (before && state != QStringLiteral("wait") && s.value(QStringLiteral("state")).toString() != QStringLiteral("done")) {
            s.insert(QStringLiteral("state"), QStringLiteral("done"));
        }
        v = s;
    }
}

void Installer::runBox(const QStringList &args)
{
    const QString name = m_info.value(QStringLiteral("name")).toString();
    const QString os = m_box.value(QStringLiteral("os")).toString();
    m_stages = {QVariantMap{{"key", "image"}, {"label", os}, {"sub", m_box.value(QStringLiteral("sizeText")).toString()}, {"state", "wait"}},
                QVariantMap{{"key", "walls"}, {"label", tr("The walls")}, {"sub", tr("Folders, windows, sound")}, {"state", "wait"}},
                QVariantMap{{"key", "package"}, {"label", name}, {"sub", QString()}, {"state", "wait"}},
                QVariantMap{{"key", "apps"}, {"label", tr("Into Apps")}, {"sub", tr("Search and the dock")}, {"state", "wait"}}};
    m_making = false;
    m_waitingForPassword = false;
    m_doneApps.clear();
    m_progress = tr("Starting…");
    m_fraction = -1;
    m_timeLeft.clear();
    m_output.clear();
    m_lastWords.clear();
    m_clock.start();
    setState(QStringLiteral("busy"));
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::SeparateChannels);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &Installer::readBoxOutput);
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        readBoxOutput();
        const QString err = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
        m_process->deleteLater();
        m_process = nullptr;
        if (m_state != QStringLiteral("busy")) return;   // an event said how it ended
        if (status == QProcess::NormalExit && code == 0) finished(true, {});
        else finished(false, err.isEmpty() ? tr("Nothing was installed (error %1).").arg(code) : err.section(u'\n', -2));
    });
    if (!QFileInfo(QString::fromLatin1(kAppsBox)).isExecutable()) {
        m_process->deleteLater();
        m_process = nullptr;
        finished(false, tr("Ferrix’s apps box tool is missing, so nothing was installed."));
        return;
    }
    m_process->start(QString::fromLatin1(kAppsBox), args);
}

void Installer::readBoxOutput()
{
    if (!m_process) return;
    m_output += m_process->readAllStandardOutput();
    int nl;
    while ((nl = m_output.indexOf('\n')) >= 0) {
        const QByteArray line = m_output.left(nl);
        m_output.remove(0, nl + 1);
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        if (!o.isEmpty()) boxEvent(o.toVariantMap());
    }
}

void Installer::boxEvent(const QVariantMap &e)
{
    const QString name = m_info.value(QStringLiteral("name")).toString();
    if (e.contains(QStringLiteral("error"))) {
        finished(false, e.value(QStringLiteral("error")).toString());
        return;
    }
    if (e.value(QStringLiteral("done")).toBool()) {
        m_doneApps = e.value(QStringLiteral("apps")).toList();
        m_doneCommands = e.value(QStringLiteral("commands")).toStringList();
        if (m_once) {   // it started; nothing more to show
            finished(true, {});
            return;
        }
        for (const char *k : {"image", "walls", "package", "apps"}) setStage(QLatin1String(k), QStringLiteral("done"));
        m_fraction = 1;
        finished(true, {});
        return;
    }
    const QString stage = e.value(QStringLiteral("stage")).toString();
    const double p = e.contains(QStringLiteral("progress")) ? e.value(QStringLiteral("progress")).toDouble() : -1;
    const QString text = e.value(QStringLiteral("text")).toString();
    m_waitingForPassword = stage == QStringLiteral("auth");
    // Where each step sits in the whole: the box's own steps only when it's being made
    auto span = [this](const QString &s) -> QPair<double, double> {
        if (!m_making) {
            if (s == QStringLiteral("package")) return {0.0, 0.92};
            if (s == QStringLiteral("apps")) return {0.92, 1.0};
            return {0.0, 0.0};
        }
        if (s == QStringLiteral("image")) return {0.0, 0.45};
        if (s == QStringLiteral("walls")) return {0.45, 0.58};
        if (s == QStringLiteral("package")) return {0.58, 0.95};
        return {0.95, 1.0};
    };
    if (stage == QStringLiteral("auth")) {
        m_progress = tr("Waiting for an administrator’s password…");
    } else if (stage == QStringLiteral("making")) {
        m_making = true;
    } else if (stage == QStringLiteral("image") || stage == QStringLiteral("walls") || stage == QStringLiteral("package") || stage == QStringLiteral("apps")) {
        QString sub;
        if (stage == QStringLiteral("image")) {
            const double total = e.value(QStringLiteral("total")).toDouble();
            if (total > 0) sub = tr("%1 of %2").arg(niceSize(e.value(QStringLiteral("bytes")).toDouble()), niceSize(total));
            if (p >= 1) sub = (m_box.value(QStringLiteral("sizeText")).toString().isEmpty() ? QString() : m_box.value(QStringLiteral("sizeText")).toString() + QStringLiteral(" · ")) + tr("done");
        } else if (stage == QStringLiteral("package") && e.contains(QStringLiteral("parts"))) {
            const int parts = e.value(QStringLiteral("parts")).toInt();
            sub = parts == 1 ? tr("And 1 part it needs") : parts > 1 ? tr("And %1 parts it needs").arg(parts) : tr("Nothing else needed");
        }
        setStage(stage, p >= 1 && stage != QStringLiteral("apps") ? QStringLiteral("done") : QStringLiteral("now"), sub);
        if (!text.isEmpty()) {
            m_progress = stage == QStringLiteral("walls") ? tr("Setting up the box: your visible folders, windows, sound")
                       : stage == QStringLiteral("package") ? (m_making ? tr("Installing %1: %2").arg(name, text) : text)
                       : text;
        }
        if (p >= 0) {
            const auto [a, b] = span(stage);
            m_fraction = a + (b - a) * p;
        }
        // Time left, once there's enough to go on
        if (m_fraction > 0.08 && m_clock.elapsed() > 8000) {
            const double left = m_clock.elapsed() * (1 - m_fraction) / m_fraction / 1000.0;
            const int minutes = qMax(1, int(left / 60 + 0.5));
            m_timeLeft = left < 50 ? tr("Less than a minute left.") : minutes == 1 ? tr("About a minute left.") : tr("About %1 minutes left.").arg(minutes);
        }
    } else if (!text.isEmpty()) {
        m_progress = text;
    }
    emit changed();
}

void Installer::install()
{
    if ((m_state != QStringLiteral("ask") && m_state != QStringLiteral("package") && m_state != QStringLiteral("store"))
        || !m_info.value(QStringLiteral("checked")).toBool() || !m_info.value(QStringLiteral("canInstall")).toBool())
        return;
    const QString kind = m_info.value(QStringLiteral("kind")).toString();
    m_error.clear();
    m_once = false;
    if (kind == QStringLiteral("flatpak")) {
        m_process = new QProcess(this);
        m_process->setProcessChannelMode(QProcess::MergedChannels);
        connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            const QString out = QString::fromUtf8(m_process->readAll()).trimmed();
            m_process->deleteLater();
            m_process = nullptr;
            if (status == QProcess::NormalExit && code == 0) finished(true, {});
            else finished(false, out.isEmpty() ? tr("Nothing was installed (error %1).").arg(code) : out.section(u'\n', -2));
        });
        m_progress = tr("Installing %1…").arg(m_info.value(QStringLiteral("name")).toString());
        m_fraction = -1;
        setState(QStringLiteral("busy"));
        QFile f(m_path);
        const bool ref = f.open(QIODevice::ReadOnly) && f.read(256).contains("[Flatpak Ref]");
        m_process->start(QStringLiteral("flatpak"), {QStringLiteral("install"), QStringLiteral("--user"), QStringLiteral("--noninteractive"),
                                                     ref ? QStringLiteral("--from") : QStringLiteral("--bundle"), m_path});
        return;
    }
    QStringList args{QStringLiteral("install"), m_path};
    const QString sha = m_info.value(QStringLiteral("sha256")).toString();
    if (!sha.isEmpty()) args << QStringLiteral("--sha256") << sha;
    if (kind == QStringLiteral("appimage")) args << QStringLiteral("--name") << m_info.value(QStringLiteral("name")).toString();
    runBox(args);
}

void Installer::openOnce()
{
    if (m_info.value(QStringLiteral("kind")).toString() != QStringLiteral("appimage") || !m_info.value(QStringLiteral("canInstall")).toBool()) return;
    m_once = true;
    runBox({QStringLiteral("open-once"), m_path});
}

bool Installer::getFromStore()
{
    const QString id = m_store.value(QStringLiteral("id")).toString();
    if (id.isEmpty()) return false;
    // Ferrix Store (Stage A's interface): ShowApp on its D-Bus name, which starts it if needed
    handTokenTo(QStringLiteral("org.ferrix.Store"), QStringLiteral("/org/ferrix/Store"));
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.ferrix.Store"), QStringLiteral("/org/ferrix/Store"),
                                                    QStringLiteral("org.ferrix.Store"), QStringLiteral("ShowApp"));
    m.setArguments({id});
    const QDBusMessage reply = QDBusConnection::sessionBus().call(m, QDBus::Block, 8000);
    bool ok = reply.type() == QDBusMessage::ReplyMessage;
    if (!ok) ok = startDesktopApp(QStringLiteral("org.ferrix.Store"), {QStringLiteral("--app"), id});
    if (ok) QCoreApplication::quit();
    else setState(m_state, tr("Ferrix Store didn’t open."));
    return ok;
}

bool Installer::openOtherWay()
{
    const QString what = m_info.value(QStringLiteral("needsWhat")).toString();
    bool ok;
    if (what == QStringLiteral("vpn")) ok = startDesktopApp(QStringLiteral("org.ferrix.ControlPanel"), {QStringLiteral("--page"), QStringLiteral("network/vpn")});
    else if (what == QStringLiteral("printer") || what == QStringLiteral("scanner"))
        ok = startDesktopApp(QStringLiteral("org.ferrix.ControlPanel"), {QStringLiteral("--page"), QStringLiteral("printers")});
    else if (what == QStringLiteral("graphics") || what == QStringLiteral("drivers"))
        ok = startDesktopApp(QStringLiteral("org.ferrix.ControlPanel"), {QStringLiteral("--page"), QStringLiteral("drivers")});
    else ok = startDesktopApp(QStringLiteral("org.ferrix.Lockers"));
    if (ok) QCoreApplication::quit();
    return ok;
}

void Installer::carryOnHidden() { m_hidden = true; }

// Where a locked package came from: Downloads knows (the file's own marks
// can't be read while it's locked). Started by D-Bus if it isn't running.
void Installer::askDownloads()
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.ferrix.Downloads"), QStringLiteral("/org/ferrix/Downloads"),
                                                    QStringLiteral("org.ferrix.Downloads"), QStringLiteral("About"));
    m.setArguments({m_path});
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 10000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *w;
        if (reply.isError()) return;
        const QVariantMap a = reply.value();
        const QString site = a.value(QStringLiteral("site")).toString();
        if (site.isEmpty()) return;
        const QString app = a.value(QStringLiteral("app")).toString();
        m_origin = {{"known", true}, {"locked", true}, {"site", site},
                    {"line", downloadedLine(site, QDateTime::fromString(a.value(QStringLiteral("downloaded")).toString(), Qt::ISODate),
                                            app.isEmpty() ? byText(a.value(QStringLiteral("via")).toString()) : app)}};
        emit changed();
    });
}

bool Installer::openDownloads()
{
    handTokenTo(QStringLiteral("org.ferrix.Downloads"), QStringLiteral("/org/ferrix/Downloads"));
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.ferrix.Downloads"), QStringLiteral("/org/ferrix/Downloads"),
                                                    QStringLiteral("org.ferrix.Downloads"), QStringLiteral("ShowFile"));
    m.setArguments({m_path});
    const QDBusMessage reply = QDBusConnection::sessionBus().call(m, QDBus::Block, 10000);
    const bool ok = reply.type() == QDBusMessage::ReplyMessage || startDesktopApp(QStringLiteral("org.ferrix.Downloads"));
    if (ok) QCoreApplication::quit();
    else setState(m_state, tr("Downloads didn’t open."));
    return ok;
}

void Installer::notify(const QString &title, const QString &body)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("/org/freedesktop/Notifications"),
                                                    QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
    m.setArguments({QStringLiteral("Installer"), 0u, QStringLiteral("org.ferrix.Installer"), title, body, QStringList(),
                    QVariantMap{{QStringLiteral("desktop-entry"), QStringLiteral("org.ferrix.Installer")}}, 8000});
    QDBusConnection::sessionBus().call(m, QDBus::Block, 3000);
}

void Installer::finished(bool ok, const QString &message)
{
    const QString name = m_info.value(QStringLiteral("name")).toString();
    m_waitingForPassword = false;
    if (ok && m_once) {
        QCoreApplication::quit();   // it opens in its own window
        return;
    }
    if (ok) {
        m_progress.clear();
        // Remembered, so Files shows the package as installed and Ferrix later
        // offers to move it to the Trash
        const QString appId = m_doneApps.isEmpty() ? QString() : m_doneApps.first().toMap().value(QStringLiteral("id")).toString();
        ferrix::rememberInstalled(m_path, name, appId);
        const QString icon = m_doneApps.isEmpty() ? QString() : m_doneApps.first().toMap().value(QStringLiteral("icon")).toString();
        if (!icon.isEmpty() && QFileInfo(icon).isFile()) m_info.insert(QStringLiteral("icon"), QStringLiteral("file://") + icon);
        setState(QStringLiteral("done"));
        if (m_hidden) {
            notify(tr("%1 is ready").arg(name), tr("In Apps, search and the dock."));
            QCoreApplication::quit();
        }
    } else {
        if (m_hidden) {
            notify(tr("%1 wasn’t installed").arg(name), message);
            m_hidden = false;
            emit raiseRequested();
        }
        setState(m_info.value(QStringLiteral("kind")).toString() == QStringLiteral("appimage") ? QStringLiteral("package") : QStringLiteral("ask"),
                 message);
    }
}

bool Installer::openApp()
{
    const QString id = m_doneApps.isEmpty() ? QString() : m_doneApps.first().toMap().value(QStringLiteral("id")).toString();
    if (id.isEmpty()) return false;
    return startDesktopApp(id);
}

// Pictures of each step without boxes (FERRIX_INSTALLER_SAMPLE=1 --show STEP)
void Installer::sample(const QString &show)
{
    // The made-up package itself, read for its name and icon
    QVariantMap i = ferrix::readPackageInfo(m_path).toMap();
    i.insert(QStringLiteral("checked"), true);
    i.insert(QStringLiteral("canInstall"), show != QStringLiteral("cant"));
    i.insert(QStringLiteral("forMe"), true);
    const QString kind = i.value(QStringLiteral("kind")).toString();
    if (show == QStringLiteral("cant")) {
        i.insert(QStringLiteral("needs"), QStringList{QStringLiteral("kernel"), QStringLiteral("service")});
        i.insert(QStringLiteral("needsWhat"), QStringLiteral("vpn"));
        i.insert(QStringLiteral("reason"), tr("It adds its own driver for the system’s core, and a service that runs as the administrator. "
                                               "Ferrix’s system is sealed, so nothing can be added to it, and a Linux box can’t hold a driver."));
    }
    m_info = i;
    m_checked = m_storeLooked = true;
    // Where it came from: the file's own marks, or (locked, or none) a made-up one
    m_origin = originOf(m_path);
    if (show == QStringLiteral("locked"))
        m_origin = {{"known", true}, {"locked", true}, {"site", "example.com"},
                    {"line", downloadedLine(QStringLiteral("example.com"), QDateTime::currentDateTimeUtc(), QStringLiteral("Orbit Browser"))}};
    if (show == QStringLiteral("store"))
        m_store = {{"id", "com.example.OrbitBrowser"}, {"name", i.value(QStringLiteral("name"))}, {"developer", "Orbit Software"}, {"summary", ""}, {"icon", ""}};
    m_box = boxFor(kind == QStringLiteral("rpm") ? QStringLiteral("fedora") : QStringLiteral("debian"));
    const bool fedoraNew = kind == QStringLiteral("rpm") && show == QStringLiteral("ask");
    m_box.insert(QStringLiteral("here"), !fedoraNew);
    m_box.insert(QStringLiteral("sizeText"), fedoraNew ? QStringLiteral("312 MB") : QStringLiteral("121 MB"));
    m_box.insert(QStringLiteral("madeText"), QStringLiteral("3 Dec"));
    m_box.insert(QStringLiteral("apps"), 3);
    m_box.insert(QStringLiteral("debianApps"), 3);
    m_box.insert(QStringLiteral("debianHere"), true);
    m_box.insert(QStringLiteral("debianMade"), QStringLiteral("3 Dec"));
    m_state = show == QStringLiteral("making") || show == QStringLiteral("busy") ? QStringLiteral("busy") : show;
    if (m_state == QStringLiteral("busy")) {
        const QString os = m_box.value(QStringLiteral("os")).toString();
        m_making = show == QStringLiteral("making");
        m_stages = {QVariantMap{{"key", "image"}, {"label", os}, {"sub", tr("121 MB · done")}, {"state", "done"}},
                    QVariantMap{{"key", "walls"}, {"label", tr("The walls")}, {"sub", tr("Folders, windows, sound")}, {"state", m_making ? "now" : "done"}},
                    QVariantMap{{"key", "package"}, {"label", i.value(QStringLiteral("name"))}, {"sub", tr("And %1 parts it needs").arg(31)}, {"state", m_making ? "wait" : "now"}},
                    QVariantMap{{"key", "apps"}, {"label", tr("Into Apps")}, {"sub", tr("Search and the dock")}, {"state", "wait"}}};
        m_progress = m_making ? tr("Setting up the box: your visible folders, windows, sound") : tr("Installing libfoo3");
        m_fraction = m_making ? 0.46 : 0.62;
        m_timeLeft = tr("About %1 minutes left.").arg(2);
    }
    if (m_state == QStringLiteral("done"))
        m_doneApps = {QVariantMap{{"id", "ferrix-box-debian-apps-sample"}, {"name", i.value(QStringLiteral("name"))}}};
}
