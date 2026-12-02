#include "appprogress.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QJSEngine>

AppProgress::AppProgress(QObject *parent)
    : QObject(parent),
      m_watcher(new QDBusServiceWatcher(this))
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    m_watcher->setConnection(bus);
    m_watcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, &AppProgress::onGone);
    bus.connect(QString(), QString(), QStringLiteral("com.canonical.Unity.LauncherEntry"), QStringLiteral("Update"),
                this, SLOT(onUpdate(QString, QVariantMap, QDBusMessage)));
}

AppProgress *AppProgress::instance()
{
    static AppProgress *one = new AppProgress;
    return one;
}

AppProgress *AppProgress::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership);
    return instance();
}

void AppProgress::onUpdate(const QString &uri, const QVariantMap &p, const QDBusMessage &message)
{
    QString id = uri;
    if (id.startsWith(QLatin1String("application://"))) id = id.mid(14);
    if (id.endsWith(QLatin1String(".desktop"))) id.chop(8);
    if (id.isEmpty() || id.size() > 255) return;
    QVariantMap e = m_entries.value(id).toMap();
    if (p.contains(QStringLiteral("progress"))) e[QStringLiteral("progress")] = qBound(0.0, p.value(QStringLiteral("progress")).toDouble(), 1.0);
    if (p.contains(QStringLiteral("progress-visible"))) e[QStringLiteral("progressVisible")] = p.value(QStringLiteral("progress-visible")).toBool();
    if (p.contains(QStringLiteral("count"))) e[QStringLiteral("count")] = p.value(QStringLiteral("count")).toLongLong();
    if (p.contains(QStringLiteral("count-visible"))) e[QStringLiteral("countVisible")] = p.value(QStringLiteral("count-visible")).toBool();
    if (p.contains(QStringLiteral("urgent"))) e[QStringLiteral("urgent")] = p.value(QStringLiteral("urgent")).toBool();
    m_entries[id] = e;
    const QString sender = message.service();
    if (!sender.isEmpty()) {
        QStringList &ids = m_bySender[sender];
        if (!ids.contains(id)) ids << id;
        if (!m_watcher->watchedServices().contains(sender)) m_watcher->addWatchedService(sender);
    }
    emit changed();
}

void AppProgress::onGone(const QString &service)
{
    const QStringList ids = m_bySender.take(service);
    m_watcher->removeWatchedService(service);
    for (const QString &id : ids) m_entries.remove(id);
    if (!ids.isEmpty()) emit changed();
}
