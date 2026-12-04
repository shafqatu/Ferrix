#include "queue.h"

#include "artcache.h"
#include "library.h"
#include "player.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QRandomGenerator>

namespace Audio
{
QueueModel::QueueModel(Player *player, Library *library, QObject *parent) : QAbstractListModel(parent), m_player(player), m_library(library)
{
    connect(m_player, &Player::playlistChanged, this, [this] { if (!m_batch && !m_demo) sync(); });
    if (m_library) {
        connect(m_library, &Library::changed, this, &QueueModel::forgetCache);
        connect(m_library, &Library::songsUpdated, this, &QueueModel::forgetCache);
    }
}

void QueueModel::forgetCache()
{
    m_cache.clear();
    if (!m_entries.isEmpty()) emit dataChanged(index(0), index(int(m_entries.size()) - 1));
}

Song QueueModel::song(const QString &path) const
{
    if (path.isEmpty()) return {};
    const auto out = m_outside.constFind(path);
    if (out != m_outside.cend()) return *out;
    const auto it = m_cache.constFind(path);
    if (it != m_cache.cend()) return *it;
    const Song s = m_library ? m_library->song(path) : Song::fromPath(path);
    m_cache.insert(path, s);
    return s;
}

void QueueModel::setOutsideInfo(const QString &path, const Song &s)
{
    m_outside.insert(path, s);
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries[i].path == path) emit dataChanged(index(i), index(i));
    if (path == currentPath()) emit songChanged();
}

void QueueModel::sync()
{
    const QVariantList list = m_player->playlist();
    QList<Entry> entries;
    int current = -1;
    for (int i = 0; i < list.size(); ++i) {
        const QVariantMap m = list[i].toMap();
        entries << Entry{m.value("id").toLongLong(), m.value("filename").toString()};
        if (m.value("current").toBool()) current = int(i);
    }
    if (current < 0) current = m_player->playlistPos();
    bool same = entries.size() == m_entries.size();
    for (int i = 0; same && i < entries.size(); ++i) same = entries[i].id == m_entries[i].id;
    if (!same) {
        beginResetModel();
        m_entries = entries;
        m_current = current;
        endResetModel();
        // The order before shuffling keeps what's still there, and new songs at its end
        QList<qint64> ids;
        for (const Entry &e : std::as_const(m_entries)) ids << e.id;
        m_order.erase(std::remove_if(m_order.begin(), m_order.end(), [&ids](qint64 id) { return !ids.contains(id); }), m_order.end());
        for (qint64 id : std::as_const(ids))
            if (!m_order.contains(id)) m_order << id;
        emit countChanged();
        emit currentChanged();
    } else if (current != m_current) {
        const int old = m_current;
        m_current = current;
        if (old >= 0 && old < m_entries.size()) emit dataChanged(index(0), index(old));
        if (current >= 0) emit dataChanged(index(0), index(current));
        emit currentChanged();
    }
    if (currentPath() != m_currentPath) {
        m_currentPath = currentPath();
        emit songChanged();
    }
}

int QueueModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_entries.size()); }

QVariant QueueModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size()) return {};
    const Entry &e = m_entries.at(index.row());
    if (role == EntryIdRole) return e.id;
    if (role == PathRole) return e.path;
    if (role == CurrentRole) return index.row() == m_current;
    if (role == PlayedRole) return index.row() < m_current;
    if (role == IndexRole) return index.row();
    if (role == AddedByYouRole) return m_added.contains(e.id);
    const Song s = song(e.path);
    switch (role) {
    case Qt::DisplayRole:
    case TitleRole: return s.title;
    case ArtistRole: return s.shownArtist();
    case AlbumRole: return s.album;
    case LengthRole: return s.length;
    case LengthTextRole: return clockText(s.length);
    case ArtUrlRole: return ArtCache::url(s.art, 128);
    case ArtUrlLargeRole: return ArtCache::url(s.art, 512);
    case InLibraryRole: return s.id > 0;
    }
    return {};
}

QHash<int, QByteArray> QueueModel::roleNames() const
{
    return {{EntryIdRole, "entryId"}, {PathRole, "path"}, {TitleRole, "title"}, {ArtistRole, "artist"}, {AlbumRole, "album"},
            {LengthRole, "length"}, {LengthTextRole, "lengthText"}, {ArtUrlRole, "artUrl"}, {ArtUrlLargeRole, "artUrlLarge"},
            {CurrentRole, "current"}, {PlayedRole, "played"}, {InLibraryRole, "inLibrary"}, {IndexRole, "index"},
            {AddedByYouRole, "addedByYou"}};
}

double QueueModel::totalLength() const
{
    double t = 0;
    for (const Entry &e : m_entries) t += song(e.path).length;
    return t;
}

QString QueueModel::pathOfEntry(qint64 entryId) const
{
    for (const Entry &e : m_entries)
        if (e.id == entryId) return e.path;
    return {};
}

double QueueModel::lengthAt(int index) const { return index >= 0 && index < m_entries.size() ? song(m_entries[index].path).length : 0; }

QString QueueModel::upNextText() const
{
    int n = 0;
    double t = 0;
    for (int i = m_current + 1; i < m_entries.size(); ++i) {
        ++n;
        t += song(m_entries[i].path).length;
    }
    const int minutes = int(std::lround(t / 60));
    const QString songs = (n == 1 ? tr("1 song") : tr("%1 songs").arg(n));
    return minutes >= 60 ? tr("%1 · %2 h %3 min").arg(songs).arg(minutes / 60).arg(minutes % 60) : tr("%1 · %2 min").arg(songs).arg(minutes);
}

QString QueueModel::albumKey(int index) const
{
    if (index < 0 || index >= m_entries.size()) return {};
    const Song s = song(m_entries[index].path);
    return s.album.isEmpty() ? QString() : s.albumOwner() + QChar(0x1f) + s.album;
}

// ---- commands --------------------------------------------------------------------------------------

QSet<qint64> QueueModel::ids() const
{
    QSet<qint64> out;
    for (const Entry &e : m_entries) out.insert(e.id);
    return out;
}

// The entries that weren't there before: the person's own additions
void QueueModel::markAdded(const QSet<qint64> &before)
{
    for (int i = 0; i < m_entries.size(); ++i)
        if (!before.contains(m_entries[i].id)) {
            m_added.insert(m_entries[i].id);
            emit dataChanged(index(i), index(i), {AddedByYouRole});
        }
}

void QueueModel::setDemo(const QStringList &paths, int current, const QList<int> &addedByYou)
{
    m_demo = true;
    beginResetModel();
    m_entries.clear();
    for (int i = 0; i < paths.size(); ++i) m_entries << Entry{i + 1, paths[i]};
    m_current = current;
    m_added.clear();
    for (int i : addedByYou) m_added.insert(i + 1);
    endResetModel();
    emit countChanged();
    emit currentChanged();
    m_currentPath = currentPath();
    emit songChanged();
}

void QueueModel::play(const QStringList &paths, int start)
{
    if (paths.isEmpty()) return;
    m_order.clear();
    m_added.clear();
    m_player->loadList(paths, start, 0, false);
    // Shuffle on: the rest of the songs come in a new order
    if (m_shuffle) {
        m_order.clear();
        for (const Entry &e : std::as_const(m_entries)) m_order << e.id;
        QList<qint64> rest;
        for (int i = 0; i < m_entries.size(); ++i)
            if (i != m_current) rest << m_entries[i].id;
        std::shuffle(rest.begin(), rest.end(), *QRandomGenerator::global());
        if (m_current >= 0) rest.prepend(m_entries[m_current].id);
        const QList<qint64> keep = m_order;
        reorder(rest);
        m_order = keep;
    }
}

void QueueModel::shufflePlay(const QStringList &paths)
{
    if (paths.isEmpty()) return;
    const bool was = m_shuffle;
    m_shuffle = true;
    play(paths, int(QRandomGenerator::global()->bounded(paths.size())));
    if (!was) emit shuffleChanged();
}

void QueueModel::playIndex(int index)
{
    if (index >= 0 && index < m_entries.size()) m_player->playIndex(index);
}

void QueueModel::playNext(const QStringList &paths)
{
    if (paths.isEmpty()) return;
    if (m_entries.isEmpty()) {
        play(paths);
        return;
    }
    const QSet<qint64> before = ids();
    m_player->insertFiles(m_current + 1, paths);
    markAdded(before);
}

void QueueModel::add(const QStringList &paths)
{
    if (paths.isEmpty()) return;
    if (m_entries.isEmpty()) {
        play(paths);
        return;
    }
    const QSet<qint64> before = ids();
    m_player->appendFiles(paths);
    markAdded(before);
}

void QueueModel::move(int from, int to)
{
    if (from < 0 || from >= m_entries.size() || to < 0 || to >= m_entries.size() || from == to) return;
    m_player->moveEntry(from, to);
}

void QueueModel::remove(int index)
{
    if (index >= 0 && index < m_entries.size()) m_player->removeEntry(index);
}

void QueueModel::clear()
{
    m_player->clearList();
    m_order.clear();
}

void QueueModel::next() { m_player->next(); }
void QueueModel::previous() { m_player->previous(); }

QStringList QueueModel::paths() const
{
    QStringList out;
    for (const Entry &e : m_entries) out << e.path;
    return out;
}

QVariantMap QueueModel::get(int index) const
{
    if (index < 0 || index >= m_entries.size()) return {};
    QVariantMap m = song(m_entries[index].path).toMap();
    m.insert("entryId", m_entries[index].id);
    m.insert("current", index == m_current);
    return m;
}

// Puts mpv's playlist in this order of entries (a move per entry out of place),
// and reads it once at the end
void QueueModel::reorder(const QList<qint64> &order)
{
    QList<qint64> ids;
    for (const Entry &e : std::as_const(m_entries)) ids << e.id;
    m_batch = true;
    for (int k = 0; k < order.size(); ++k) {
        const int at = int(ids.indexOf(order[k]));
        if (at < 0 || at == k) continue;
        m_player->moveEntry(at, k);
        ids.move(at, k);
    }
    m_batch = false;
    sync();
}

void QueueModel::setShuffle(bool on)
{
    if (on == m_shuffle) return;
    m_shuffle = on;
    if (on) {
        // The order now is kept for turning it off; the song playing goes first, the rest at random
        m_order.clear();
        for (const Entry &e : std::as_const(m_entries)) m_order << e.id;
        QList<qint64> rest;
        for (int i = 0; i < m_entries.size(); ++i)
            if (i != m_current) rest << m_entries[i].id;
        std::shuffle(rest.begin(), rest.end(), *QRandomGenerator::global());
        if (m_current >= 0 && m_current < m_entries.size()) rest.prepend(m_entries[m_current].id);
        const QList<qint64> keep = m_order;
        reorder(rest);
        m_order = keep;
    } else if (!m_order.isEmpty()) {
        reorder(m_order);
    }
    emit shuffleChanged();
}

void QueueModel::setRepeat(const QString &mode)
{
    const QString m = mode == QLatin1String("all") || mode == QLatin1String("one") ? mode : QStringLiteral("off");
    if (m == m_repeat) return;
    m_repeat = m;
    m_player->setLoop(m);
    emit repeatChanged();
    emit currentChanged();
}

// ---- between runs ----------------------------------------------------------------------------------

QJsonObject QueueModel::state() const
{
    QJsonArray order;
    for (qint64 id : m_order) {
        for (int i = 0; i < m_entries.size(); ++i)
            if (m_entries[i].id == id) order << i;
    }
    return {{"paths", QJsonArray::fromStringList(paths())}, {"index", m_current}, {"position", m_player->position()},
            {"shuffle", m_shuffle}, {"repeat", m_repeat}, {"order", order}};
}

void QueueModel::restore(const QJsonObject &state)
{
    QStringList kept;
    QList<int> map;   // old index → new
    int index = state.value("index").toInt(-1), newIndex = -1;
    const QJsonArray paths = state.value("paths").toArray();
    for (int i = 0; i < paths.size(); ++i) {
        const QString p = paths[i].toString();
        if (QFileInfo(p).isFile()) {
            if (i == index) newIndex = int(kept.size());
            map << int(kept.size());
            kept << p;
        } else {
            map << -1;
        }
    }
    setRepeat(state.value("repeat").toString());
    if (kept.isEmpty()) return;
    const double position = newIndex >= 0 ? state.value("position").toDouble() : 0;
    m_player->loadList(kept, std::max(0, newIndex), position, true);
    m_shuffle = state.value("shuffle").toBool();
    m_order.clear();
    for (const QJsonValue &v : state.value("order").toArray()) {
        const int old = v.toInt(-1);
        const int now = old >= 0 && old < map.size() ? map[old] : -1;
        if (now >= 0 && now < m_entries.size()) m_order << m_entries[now].id;
    }
    for (const Entry &e : std::as_const(m_entries))
        if (!m_order.contains(e.id)) m_order << e.id;
    emit shuffleChanged();
}
}
