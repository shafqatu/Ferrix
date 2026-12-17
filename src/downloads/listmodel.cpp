#include "listmodel.h"
#include "engine.h"
#include "httputil.h"
#include "settings.h"

#include <QDateTime>

namespace
{
QString host(const Download *d)
{
    const QString h = (d->finalUrl.isEmpty() ? d->url : d->finalUrl).host();
    return h.startsWith(QLatin1String("www.")) ? h.mid(4) : h;
}

QString viaText(const Download *d)
{
    if (d->via == QLatin1String("firefox")) return DownloadList::tr("from Firefox");
    if (d->via.startsWith(QLatin1String("browser:"))) return DownloadList::tr("from %1").arg(d->appName);
    if (d->via.isEmpty() || d->via == QLatin1String("you") || d->via == QLatin1String("test")) return {};
    return DownloadList::tr("for %1").arg(d->via);
}

QString when(const QDateTime &t)
{
    if (!t.isValid()) return {};
    const QDate today = QDate::currentDate();
    if (t.date() == today) return t.toString(QStringLiteral("HH:mm"));
    if (t.date() == today.addDays(-1)) return DownloadList::tr("Yesterday");
    return t.toString(QStringLiteral("d MMM"));
}

QString joined(const QStringList &parts)
{
    QStringList out;
    for (const QString &p : parts)
        if (!p.isEmpty()) out << p;
    return out.join(QStringLiteral(" · "));
}
}

DownloadList::DownloadList(Engine *engine, DownloadSettings *settings, QObject *parent)
    : QAbstractListModel(parent), m_engine(engine), m_settings(settings)
{
    connect(engine, &Engine::changed, this, &DownloadList::refresh);
    connect(engine, &Engine::ticked, this, &DownloadList::refresh);
    connect(settings, &DownloadSettings::changed, this, &DownloadList::refresh);
    refresh();
}

void DownloadList::refresh()
{
    QStringList ids;
    for (const Download *d : m_engine->downloads()) ids << d->id;
    if (ids != m_ids) {
        beginResetModel();
        m_ids = ids;
        endResetModel();
        return;
    }
    if (!m_ids.isEmpty()) emit dataChanged(index(0), index(int(m_ids.size()) - 1));
}

int DownloadList::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_ids.size()); }

QHash<int, QByteArray> DownloadList::roleNames() const
{
    return {{IdRole, "id"}, {NameRole, "name"}, {KindRole, "kind"}, {GroupRole, "group"}, {GroupOrderRole, "groupOrder"},
            {SectionRole, "section"}, {SortRole, "sortKey"}, {TagRole, "tag"}, {TagToneRole, "tagTone"}, {SubRole, "sub"},
            {SpeedRole, "speed"}, {LeftRole, "timeLeft"}, {LeftToneRole, "leftTone"}, {RegionsRole, "regions"},
            {HasBarRole, "hasBar"}, {BarToneRole, "barTone"}, {ActionRole, "action"}, {ActionLabelRole, "actionLabel"},
            {StateRole, "state"}, {WatchedRole, "watched"}, {AppNameRole, "appName"}, {AppIconRole, "appIcon"},
            {AppBadgeRole, "appBadge"}, {AppHueRole, "appHue"}};
}

QVariant DownloadList::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_ids.size()) return {};
    const Download *d = m_engine->find(m_ids.at(index.row()));
    if (!d) return {};
    if (role == SortRole) {
        // Finished: newest first; the others in the order they were added
        const qint64 order = groupOf(d) == QLatin1String("finished")
                                 ? -(d->finished.isValid() ? d->finished.toSecsSinceEpoch() : 0)
                                 : qint64(index.row());
        return order;
    }
    return value(d, role);
}

QString DownloadList::groupOf(const Download *d) const
{
    switch (d->state) {
    case Download::Done: return QStringLiteral("finished");
    case Download::Failed: case Download::Mismatch: return QStringLiteral("problem");
    case Download::Paused: return QStringLiteral("waiting");
    case Download::Checking: return QStringLiteral("downloading");
    default: break;
    }
    return m_engine->waitReason(d).isEmpty() ? QStringLiteral("downloading") : QStringLiteral("waiting");
}

QVariantMap DownloadList::counts() const
{
    QVariantMap m{{"all", 0}, {"downloading", 0}, {"waiting", 0}, {"problem", 0}, {"finished", 0}};
    for (const Download *d : m_engine->downloads()) {
        const QString g = groupOf(d);
        m[g] = m.value(g).toInt() + 1;
        m["all"] = m.value("all").toInt() + 1;
    }
    return m;
}

// Another app's download: that app fetches it, so the row says so, with
// the app and its home; no bar of pieces, no pause, no time left
QVariant DownloadList::otherValue(const Download *d, int role) const
{
    const QString site = host(d);
    const QString sum = d->sumResult == QLatin1String("match") ? (d->sumAlgo == QLatin1String("sha512") ? tr("SHA-512 matches") : tr("SHA-256 matches")) : QString();
    switch (role) {
    case TagRole:
        switch (d->state) {
        case Download::Active: return d->appName;
        case Download::Checking: return tr("Checking");
        case Download::Done: return d->sumResult == QLatin1String("match") ? tr("Checked") : d->sumResult == QLatin1String("kept") ? tr("Kept anyway") : QString();
        case Download::Mismatch: return tr("Doesn’t match");
        default: return tr("Stopped");
        }
    case TagToneRole:
        switch (d->state) {
        case Download::Active: return "accent";
        case Download::Done: return d->sumResult == QLatin1String("kept") ? "warn" : "ok";
        case Download::Mismatch: case Download::Failed: return "bad";
        default: return "muted";
        }
    case SubRole:
        switch (d->state) {
        case Download::Active:
            return joined({d->doneBytes() > 0 ? tr("%1 so far").arg(dl::size(d->doneBytes())) : QString(), site,
                           tr("%1 downloads it itself").arg(d->appName)});
        case Download::Checking: return joined({dl::size(d->size), site, tr("by %1").arg(d->appName)});
        case Download::Done: return joined({dl::size(d->size), site, tr("by %1").arg(d->appName), sum});
        case Download::Mismatch: return joined({dl::size(d->size), site, tr("by %1").arg(d->appName), d->error.isEmpty() ? tr("locked until you decide") : d->error});
        default: return joined({site, d->error});
        }
    case SpeedRole: return d->state == Download::Active && d->speed > 1000 ? dl::speed(d->speed) : QString();
    case LeftRole:
        if (d->state == Download::Active) return d->appHome;
        if (d->state == Download::Checking) return tr("Checking checksum");
        return when(d->finished.isValid() ? d->finished : d->added);
    case LeftToneRole: return d->state == Download::Mismatch || d->state == Download::Failed ? "bad" : "muted";
    case RegionsRole: return QVariantList();
    case HasBarRole: return false;
    case BarToneRole: return "run";
    case ActionRole:
        switch (d->state) {
        case Download::Mismatch: case Download::Failed: return "problem";
        case Download::Checking: return "none";
        default: return "show";
        }
    case ActionLabelRole:
        return d->state == Download::Mismatch || d->state == Download::Failed ? tr("What happened to %1").arg(d->name) : tr("Show %1 in Files").arg(d->name);
    }
    return {};   // the rest as for Downloads' own
}

QVariant DownloadList::value(const Download *d, int role) const
{
    switch (role) {
    case WatchedRole: return d->watched;
    case AppNameRole: return d->appName;
    case AppIconRole: return d->appIcon;
    case AppBadgeRole: return d->appKind == QLatin1String("box") ? d->appBadge : QString();
    case AppHueRole: return d->appHue.isEmpty() ? QStringLiteral("#64748B") : d->appHue;
    default: break;
    }
    if (d->watched)
        if (const QVariant v = otherValue(d, role); v.isValid()) return v;
    const QString group = groupOf(d);
    const QString why = m_engine->waitReason(d);
    const qint64 done = d->doneBytes();
    const int conns = d->workers();
    switch (role) {
    case IdRole: return d->id;
    case NameRole: return d->name;
    case KindRole: return dl::kindOf(d->name, d->mime);
    case GroupRole: return group;
    case GroupOrderRole: return group == QLatin1String("downloading") ? 0 : group == QLatin1String("waiting") ? 1 : group == QLatin1String("problem") ? 2 : 3;
    case SectionRole:
        return group == QLatin1String("downloading") ? tr("Downloading") : group == QLatin1String("waiting") ? tr("Waiting")
             : group == QLatin1String("problem") ? tr("Needs you") : tr("Finished");
    case StateRole: return int(d->state);
    case TagRole:
        switch (d->state) {
        case Download::Done: return d->sumResult == QLatin1String("match") ? tr("Checked") : d->sumResult == QLatin1String("kept") ? tr("Kept anyway") : QString();
        case Download::Mismatch: return tr("Doesn’t match");
        case Download::Failed: return tr("Stopped");
        case Download::Paused: return tr("Paused");
        case Download::Checking: return tr("Checking");
        default: break;
        }
        if (why == QLatin1String("metered") || why == QLatin1String("battery") || why == QLatin1String("schedule")) return tr("Paused");
        if (d->state == Download::Active) {
            if (!d->probed) return tr("Starting");
            if (!d->ranges) return tr("1 connection");
            return conns == 1 ? tr("1 connection") : tr("%1 connections").arg(conns);
        }
        return {};
    case TagToneRole:
        switch (d->state) {
        case Download::Done: return d->sumResult == QLatin1String("kept") ? "warn" : "ok";
        case Download::Mismatch: case Download::Failed: return "bad";
        case Download::Paused: return "warn";
        default: break;
        }
        if (!why.isEmpty() && why != QLatin1String("slot")) return "warn";
        return d->ranges && conns > 1 ? "accent" : "muted";
    case SubRole: {
        const QString site = host(d);
        if (d->state == Download::Done)
            return joined({dl::size(d->size), site,
                           d->sumResult == QLatin1String("match") ? (d->sumAlgo == QLatin1String("sha512") ? tr("SHA-512 matches") : tr("SHA-256 matches")) : QString()});
        if (d->state == Download::Mismatch) return joined({dl::size(d->size), site, tr("locked until you decide")});
        if (d->state == Download::Failed) return joined({site, d->error});
        QString amount;
        if (d->size > 0 && done > 0) amount = tr("%1 of %2").arg(dl::size(done), dl::size(d->size));
        else if (d->size > 0) amount = dl::size(d->size);
        else if (done > 0) amount = dl::size(done);
        QString note;
        if (d->probed && !d->ranges && d->state == Download::Active) note = tr("this site sends files in one piece");
        else if (d->probed && !d->ranges && done > 0) note = tr("starts over when it goes on");
        else if (d->ranges && d->hostLimit > 0 && d->state == Download::Active) note = tr("the site allows %1").arg(d->hostLimit);
        else if (why == QLatin1String("slot")) note = tr("starts when one of the %1 finishes").arg(m_settings->maxFiles());
        return joined({amount, site, viaText(d), note});
    }
    case SpeedRole:
        if (d->state == Download::Active && why.isEmpty() && d->probed) return dl::speed(d->speed);
        return QString();
    case LeftRole:
        if (d->state == Download::Done || d->state == Download::Mismatch || d->state == Download::Failed) return when(d->finished.isValid() ? d->finished : d->added);
        if (d->state == Download::Checking) return tr("Checking checksum");
        if (d->state == Download::Paused) return tr("Paused");
        if (why == QLatin1String("metered")) return tr("Metered network");
        if (why == QLatin1String("battery")) return tr("Battery low");
        if (why == QLatin1String("schedule")) return tr("Waits for %1").arg(m_settings->scheduleFrom());
        if (why == QLatin1String("slot")) return tr("Waiting");
        if (d->size > 0 && d->speed > 1000) return tr("%1 left").arg(dl::duration(qint64((d->size - done) / d->speed)));
        return QString();
    case LeftToneRole:
        if (d->state == Download::Mismatch || d->state == Download::Failed) return "bad";
        if (d->state == Download::Paused || (!why.isEmpty() && why != QLatin1String("slot"))) return "warn";
        return "muted";
    case RegionsRole: {
        QVariantList out;
        if (!(d->hasWork() || d->state == Download::Paused || d->state == Download::Checking)) return out;
        if (!d->probed || d->pieces.isEmpty()) return out;
        const int n = d->ranges ? qBound(1, m_settings->connectionsPerFile(), 16) : 1;
        if (d->size <= 0) {
            out << (d->state == Download::Checking ? 1.0 : 0.0);
            return out;
        }
        for (double f : m_engine->regions(d, n)) out << f;
        return out;
    }
    case HasBarRole: return (d->hasWork() || d->state == Download::Paused || d->state == Download::Checking) && d->probed;
    case BarToneRole:
        if (d->state == Download::Paused || (!why.isEmpty() && why != QLatin1String("slot"))) return "warn";
        if (d->state == Download::Checking) return "ok";
        return "run";
    case ActionRole:
        switch (d->state) {
        case Download::Done: return "show";
        case Download::Mismatch: case Download::Failed: return "problem";
        case Download::Paused: return "resume";
        case Download::Checking: return "none";
        default: break;
        }
        if (why == QLatin1String("slot") || why == QLatin1String("schedule")) return "start";
        if (!why.isEmpty()) return "resume";
        return "pause";
    case ActionLabelRole:
        switch (d->state) {
        case Download::Done: return tr("Show %1 in Files").arg(d->name);
        case Download::Mismatch: case Download::Failed: return tr("What happened to %1").arg(d->name);
        case Download::Paused: return tr("Resume %1").arg(d->name);
        default: break;
        }
        if (why == QLatin1String("slot") || why == QLatin1String("schedule")) return tr("Start %1 now").arg(d->name);
        return tr("Pause %1").arg(d->name);
    }
    return {};
}

// ---- Filter ---------------------------------------------------------------------------------

DownloadFilter::DownloadFilter(DownloadList *source, QObject *parent) : QSortFilterProxyModel(parent)
{
    setSourceModel(source);
    setDynamicSortFilter(true);
    sort(0);
    connect(this, &QAbstractItemModel::rowsInserted, this, &DownloadFilter::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &DownloadFilter::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &DownloadFilter::countChanged);
    connect(this, &QAbstractItemModel::layoutChanged, this, &DownloadFilter::countChanged);
}

void DownloadFilter::setGroup(const QString &g)
{
    if (g == m_group) return;
    m_group = g;
    invalidateFilter();
    emit groupChanged();
    emit countChanged();
}

bool DownloadFilter::filterAcceptsRow(int row, const QModelIndex &parent) const
{
    if (m_group == QLatin1String("all")) return true;
    return sourceModel()->index(row, 0, parent).data(DownloadList::GroupRole).toString() == m_group;
}

bool DownloadFilter::lessThan(const QModelIndex &a, const QModelIndex &b) const
{
    const int ga = a.data(DownloadList::GroupOrderRole).toInt(), gb = b.data(DownloadList::GroupOrderRole).toInt();
    if (ga != gb) return ga < gb;
    return a.data(DownloadList::SortRole).toLongLong() < b.data(DownloadList::SortRole).toLongLong();
}

QString DownloadFilter::idAt(int row) const { return index(row, 0).data(DownloadList::IdRole).toString(); }

int DownloadFilter::rowOf(const QString &id) const
{
    for (int r = 0; r < rowCount(); ++r)
        if (idAt(r) == id) return r;
    return -1;
}
