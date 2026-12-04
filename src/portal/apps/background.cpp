#include "background.h"
#include "dbustypes.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

#include <signal.h>

namespace portal
{
namespace
{
QString instancesDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QStringLiteral("/.flatpak");
}

// An argument on a desktop file's Exec line, quoted when it has to be
QString execQuote(const QString &arg)
{
    static const QRegularExpression plain(QStringLiteral("^[A-Za-z0-9_@%+=:,./-]+$"));
    if (plain.match(arg).hasMatch()) return arg;
    QString out = arg;
    out.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\""))
       .replace(QLatin1Char('`'), QStringLiteral("\\`")).replace(QLatin1Char('$'), QStringLiteral("\\$"));
    // A desktop file's own escaping comes on top (a backslash is written twice)
    out.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    return QLatin1Char('"') + out + QLatin1Char('"');
}

bool validAppId(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z_][A-Za-z0-9_-]*(\\.[A-Za-z_][A-Za-z0-9_-]*)+$"));
    return id.size() <= 255 && re.match(id).hasMatch();
}
}

BackgroundPortal::BackgroundPortal(AppsContext *ctx, QObject *parent) : QObject(parent), m_ctx(ctx)
{
    m_settle.setSingleShot(true);
    m_settle.setInterval(500);
    connect(&m_settle, &QTimer::timeout, this, [this] {
        const QSet<QString> now = runningApps();
        if (now != m_last) {
            m_last = now;
            emit runningChanged();
        }
        watch();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_settle.start(); });
    m_last = runningApps();
    watch();
}

void BackgroundPortal::watch()
{
    const QString dir = instancesDir();
    if (!QFileInfo(dir).isDir()) {
        // Not there until the first Flatpak app runs: look again now and then
        QTimer::singleShot(30000, this, [this] { m_settle.start(); });
        return;
    }
    if (!m_watcher.directories().contains(dir)) m_watcher.addPath(dir);
}

QSet<QString> BackgroundPortal::runningApps()
{
    QSet<QString> out;
    QDir dir(instancesDir());
    for (const QString &instance : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString base = dir.filePath(instance);
        QFile pidFile(base + QStringLiteral("/pid"));
        if (!pidFile.open(QIODevice::ReadOnly)) continue;
        const int pid = QString::fromLatin1(pidFile.readAll()).trimmed().toInt();
        if (pid <= 0 || ::kill(pid, 0) != 0) continue;
        const QSettings info(base + QStringLiteral("/info"), QSettings::IniFormat);
        const QString app = info.value(QStringLiteral("Application/name")).toString();
        if (!app.isEmpty()) out.insert(app);
    }
    return out;
}

QVariantMap BackgroundPortal::appState(const QDBusMessage &call)
{
    if (!acceptNow(m_ctx->portal, call)) return {};
    QVariantMap out;
    // 1 = running with a window: see background.h for why every app counts so
    for (const QString &app : runningApps()) out.insert(app, 1u);
    return out;
}

uint BackgroundPortal::notifyBackground(const QDBusMessage &call, const QString &, const QString &, QVariantMap &results)
{
    if (!acceptNow(m_ctx->portal, call)) return Failed;
    results.insert(QStringLiteral("result"), 2u);   // allow this time
    return Success;
}

bool BackgroundPortal::enableAutostart(const QDBusMessage &call, const QString &appId, bool enable, const QStringList &commandline, uint flags)
{
    if (!acceptNow(m_ctx->portal, call)) return false;
    if (!validAppId(appId)) return false;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/autostart");
    const QString file = dir + QLatin1Char('/') + appId + QStringLiteral(".desktop");
    if (!enable) {
        QFile::remove(file);
        return false;
    }
    if (commandline.isEmpty()) return false;
    QStringList exec{QStringLiteral("flatpak"), QStringLiteral("run"), QStringLiteral("--command=") + commandline.first(), appId};
    exec += commandline.mid(1);
    for (QString &a : exec) a = execQuote(a);
    QDir().mkpath(dir);
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    QString text = QStringLiteral("[Desktop Entry]\n"
                                  "# Written by Ferrix's portal: %1 asked to start at login, and was allowed.\n"
                                  "Type=Application\nName=%1\nExec=%2\nX-Flatpak=%1\n").arg(appId, exec.join(QLatin1Char(' ')));
    if (flags & 1) text += QStringLiteral("DBusActivatable=true\n");
    out.write(text.toUtf8());
    return out.commit();
}
}
