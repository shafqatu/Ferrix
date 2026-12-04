#include "models.h"

#include "artcache.h"
#include "library.h"

#include <QDir>

namespace Audio
{
QString qualityBadge(const QString &codec, int bits, int rate)
{
    static const QStringList lossless = {"FLAC", "ALAC", "WAV", "AIFF", "AIFF-C", "Monkey's Audio", "WavPack", "TTA", "WMA Lossless"};
    if (codec == QLatin1String("DSD")) return QStringLiteral("DSD");
    if (!lossless.contains(codec)) return {};
    return bits >= 24 && rate > 48000 ? QStringLiteral("Hi-Res") : QStringLiteral("Lossless");
}

// ---- shared ----------------------------------------------------------------------------------------

LibraryListModel::LibraryListModel(QObject *parent) : QAbstractListModel(parent)
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(0);
    connect(&m_soon, &QTimer::timeout, this, &LibraryListModel::reload);
    if (Library *lib = Library::current()) connect(lib, &Library::changed, this, &LibraryListModel::reloadSoon);
    reloadSoon();
}

Library *LibraryListModel::library() const { return Library::current(); }

void LibraryListModel::reload()
{
    m_soon.stop();
    const int before = rowCount();
    beginResetModel();
    if (library() && library()->db()) fetch();
    endResetModel();
    if (rowCount() != before) emit countChanged();
    else emit countChanged();   // the total length may have changed with the same count
}

// ---- songs -----------------------------------------------------------------------------------------

SongsModel::SongsModel(QObject *parent) : LibraryListModel(parent)
{
    if (Library *lib = library()) {
        connect(lib, &Library::statsChanged, this, &SongsModel::statsChanged);
        connect(lib, &Library::playlistsChanged, this, [this] { if (m_source == QLatin1String("playlist")) reloadSoon(); });
    }
}

void SongsModel::setSource(const QString &s) { if (s != m_source) { m_source = s; emit sourceChanged(); reloadSoon(); } }
void SongsModel::setKey(const QVariant &k) { if (k != m_key) { m_key = k; emit sourceChanged(); reloadSoon(); } }
void SongsModel::setSort(const QString &s) { if (s != m_sort) { m_sort = s; emit sortChanged(); reloadSoon(); } }
void SongsModel::setDescending(bool on) { if (on != m_descending) { m_descending = on; emit sortChanged(); reloadSoon(); } }
void SongsModel::setLimit(int n) { if (n != m_limit) { m_limit = n; emit sourceChanged(); reloadSoon(); } }

QString SongsModel::orderBy() const
{
    QString sort = m_sort;
    bool desc = m_descending;
    if (sort.isEmpty()) {
        // Each list's own order
        if (m_source == QLatin1String("album")) sort = QStringLiteral("track");
        else if (m_source == QLatin1String("artist")) sort = QStringLiteral("albumYear");
        else if (m_source == QLatin1String("recent") || m_source == QLatin1String("recordings")) { sort = QStringLiteral("added"); desc = !desc; }
        else if (m_source == QLatin1String("mostPlayed")) { sort = QStringLiteral("plays"); desc = !desc; }
        else if (m_source == QLatin1String("loved")) sort = QStringLiteral("artist");
        else sort = QStringLiteral("artist");
    }
    const QString d = desc ? QStringLiteral(" DESC") : QString();
    const QString owner = QStringLiteral("coalesce(nullif(s.album_artist, ''), s.artist) COLLATE NOCASE");
    if (sort == QLatin1String("name")) return QStringLiteral("s.title COLLATE NOCASE") + d;
    if (sort == QLatin1String("artist")) return owner + d + QStringLiteral(", s.album COLLATE NOCASE, s.disc, s.track, s.title COLLATE NOCASE");
    if (sort == QLatin1String("album")) return QStringLiteral("s.album COLLATE NOCASE") + d + QStringLiteral(", s.disc, s.track");
    if (sort == QLatin1String("year")) return QStringLiteral("s.year") + d + QStringLiteral(", s.album COLLATE NOCASE, s.disc, s.track");
    if (sort == QLatin1String("added")) return QStringLiteral("s.added") + d + QStringLiteral(", s.album COLLATE NOCASE, s.disc, s.track");
    if (sort == QLatin1String("plays")) return QStringLiteral("coalesce(p.count, 0)") + d + QStringLiteral(", p.last DESC");
    if (sort == QLatin1String("length")) return QStringLiteral("s.length") + d;
    if (sort == QLatin1String("albumYear")) return QStringLiteral("s.year") + d + QStringLiteral(", s.album COLLATE NOCASE, s.disc, s.track");
    return QStringLiteral("s.disc") + d + QStringLiteral(", s.track") + d + QStringLiteral(", s.title COLLATE NOCASE");
}

void SongsModel::fetch()
{
    Library *lib = library();
    m_rows.clear();
    const QString order = orderBy();
    if (m_source == QLatin1String("songs")) m_rows = lib->query(QStringLiteral("s.recording = 0"), {}, order, m_limit);
    else if (m_source == QLatin1String("album")) m_rows = lib->query(QStringLiteral("s.album_id = ?1"), {m_key.toLongLong()}, order, m_limit);
    else if (m_source == QLatin1String("artist")) m_rows = lib->query(QStringLiteral("s.artist_id = ?1"), {m_key.toLongLong()}, order, m_limit);
    else if (m_source == QLatin1String("recent"))
        m_rows = lib->query(QStringLiteral("s.recording = 0 AND s.added >= ?1"), {Library::recentSince()}, order, m_limit > 0 ? m_limit : 500);
    else if (m_source == QLatin1String("loved")) m_rows = lib->query(QStringLiteral("s.recording = 0 AND l.path IS NOT NULL"), {}, order, m_limit);
    else if (m_source == QLatin1String("mostPlayed"))
        m_rows = lib->query(QStringLiteral("s.recording = 0 AND p.count > 0"), {}, order, m_limit > 0 ? m_limit : 100);
    else if (m_source == QLatin1String("recordings")) m_rows = lib->query(QStringLiteral("s.recording = 1"), {}, order, m_limit);
    else if (m_source == QLatin1String("search")) {
        const QString q = Library::ftsQuery(m_key.toString());
        if (!q.isEmpty())
            m_rows = lib->query(QStringLiteral(" JOIN (SELECT rowid AS fid, rank AS frank FROM songs_fts WHERE songs_fts MATCH ?1) f "
                                               "ON f.fid = s.id WHERE s.recording = 0"),
                                {q}, m_sort.isEmpty() ? QStringLiteral("f.frank") : order, m_limit);
    } else if (m_source == QLatin1String("playlist") || m_source == QLatin1String("paths")) {
        // In the list's own order, songs from elsewhere included
        const QStringList paths = m_source == QLatin1String("playlist") ? lib->playlistPaths(m_key.toString()) : m_key.toStringList();
        for (const QString &p : paths) {
            Song s = lib->song(p);
            if (s.id == 0 && m_outside && m_outside->contains(p)) s = m_outside->value(p);
            m_rows << s;
            if (m_limit > 0 && m_rows.size() >= m_limit) break;
        }
    }
}

void SongsModel::statsChanged(const QString &path)
{
    // Lists that depend on plays or loved are read again; others change the one row
    if (m_source == QLatin1String("loved") || m_source == QLatin1String("mostPlayed") || m_sort == QLatin1String("plays")) {
        reloadSoon();
        return;
    }
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].path != path) continue;
        const Song fresh = library()->song(path);
        m_rows[i].plays = fresh.plays;
        m_rows[i].lastPlayed = fresh.lastPlayed;
        m_rows[i].loved = fresh.loved;
        emit dataChanged(index(i), index(i), {PlaysRole, LastPlayedRole, LovedRole});
    }
}

int SongsModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_rows.size()); }

QVariant SongsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    const Song &s = m_rows.at(index.row());
    switch (role) {
    case PathRole: return s.path;
    case SongIdRole: return s.id;
    case Qt::DisplayRole:
    case TitleRole: return s.title;
    case ArtistRole:
        // A recording nobody named a speaker for isn't by an "Unknown artist"
        if (m_source == QLatin1String("recordings") && s.artist.isEmpty() && s.albumArtist.isEmpty()) return tr("Recording");
        return s.shownArtist();
    case AlbumRole: return s.album;
    case AlbumArtistRole: return s.albumOwner();
    case GenreRole: return s.genre;
    case YearRole: return s.year;
    case TrackRole: return s.track;
    case DiscRole: return s.disc;
    case LengthRole: return s.length;
    case LengthTextRole: return clockText(s.length);
    case ArtUrlRole: return ArtCache::url(s.art, 128);
    case ArtUrlLargeRole: return ArtCache::url(s.art, 512);
    case PlaysRole: return s.plays;
    case LastPlayedRole: return s.lastPlayed;
    case LovedRole: return s.loved;
    case AddedRole: return s.added;
    case CodecRole: return s.codec;
    case QualityRole: return qualityText(s);
    case InLibraryRole: return s.id > 0;
    case AlbumIdRole: return s.albumId;
    case ArtistIdRole: return s.artistId;
    }
    return {};
}

QHash<int, QByteArray> SongsModel::roleNames() const
{
    return {{PathRole, "path"}, {SongIdRole, "songId"}, {TitleRole, "title"}, {ArtistRole, "artist"}, {AlbumRole, "album"},
            {AlbumArtistRole, "albumArtist"}, {GenreRole, "genre"}, {YearRole, "year"}, {TrackRole, "track"}, {DiscRole, "disc"},
            {LengthRole, "length"}, {LengthTextRole, "lengthText"}, {ArtUrlRole, "artUrl"}, {ArtUrlLargeRole, "artUrlLarge"},
            {PlaysRole, "plays"}, {LastPlayedRole, "lastPlayed"}, {LovedRole, "loved"}, {AddedRole, "added"}, {CodecRole, "codec"},
            {QualityRole, "quality"}, {InLibraryRole, "inLibrary"}, {AlbumIdRole, "albumId"}, {ArtistIdRole, "artistId"}};
}

double SongsModel::totalLength() const
{
    double t = 0;
    for (const Song &s : m_rows) t += s.length;
    return t;
}

QString SongsModel::totalText() const
{
    const double total = totalLength();
    const int minutes = int(std::lround(total / 60));
    const qsizetype n = m_rows.size();
    const QString songs = m_source == QLatin1String("recordings") ? (n == 1 ? tr("1 recording") : tr("%1 recordings").arg(n))
                                                                  : (n == 1 ? tr("1 song") : tr("%1 songs").arg(n));
    if (n == 0) return songs;
    if (minutes >= 60) return tr("%1 · %2 h %3 min").arg(songs).arg(minutes / 60).arg(minutes % 60);
    if (total > 0 && total < 59.5) return tr("%1 · %2 s").arg(songs).arg(int(std::lround(total)));
    return tr("%1 · %2 min").arg(songs).arg(minutes);
}

QVariantMap SongsModel::get(int row) const { return row >= 0 && row < m_rows.size() ? m_rows.at(row).toMap() : QVariantMap(); }

QStringList SongsModel::paths() const
{
    QStringList out;
    for (const Song &s : m_rows) out << s.path;
    return out;
}

int SongsModel::indexOf(const QString &path) const
{
    for (int i = 0; i < m_rows.size(); ++i)
        if (m_rows[i].path == path) return i;
    return -1;
}

// ---- albums ----------------------------------------------------------------------------------------

AlbumsModel::AlbumsModel(QObject *parent) : LibraryListModel(parent) {}

void AlbumsModel::setArtistId(qint64 id) { if (id != m_artistId) { m_artistId = id; emit filterChanged(); reloadSoon(); } }
void AlbumsModel::setSearch(const QString &s) { if (s != m_search) { m_search = s; emit filterChanged(); reloadSoon(); } }
void AlbumsModel::setSort(const QString &s) { if (s != m_sort) { m_sort = s; emit filterChanged(); reloadSoon(); } }
void AlbumsModel::setDescending(bool on) { if (on != m_descending) { m_descending = on; emit filterChanged(); reloadSoon(); } }

void AlbumsModel::fetch()
{
    m_rows.clear();
    QStringList where;
    QVariantList binds;
    if (m_artistId > 0) {
        where << QStringLiteral("a.artist_id = ?%1").arg(binds.size() + 1);
        binds << m_artistId;
    }
    if (!m_search.trimmed().isEmpty()) {
        where << QStringLiteral("a.id IN (SELECT album_id FROM songs WHERE id IN (SELECT rowid FROM songs_fts WHERE songs_fts MATCH ?%1))")
                     .arg(binds.size() + 1);
        binds << Library::ftsQuery(m_search, QStringLiteral("album artist"));
    }
    const QString d = m_descending ? QStringLiteral(" DESC") : QString();
    QString order;
    if (m_sort == QLatin1String("artist")) order = QStringLiteral("ar.name COLLATE NOCASE") + d + QStringLiteral(", a.year, a.title COLLATE NOCASE");
    else if (m_sort == QLatin1String("year")) order = QStringLiteral("a.year") + d + QStringLiteral(", ar.name COLLATE NOCASE");
    else if (m_sort == QLatin1String("added")) order = QStringLiteral("max(s.added)") + (m_descending ? QString() : QStringLiteral(" DESC"));
    else if (m_sort == QLatin1String("plays"))
        order = QStringLiteral("coalesce(sum(p.count), 0)") + (m_descending ? QString() : QStringLiteral(" DESC")) + QStringLiteral(", a.title COLLATE NOCASE");
    else order = QStringLiteral("a.title COLLATE NOCASE") + d;
    SqlQuery q(library()->db(), QStringLiteral(
        "SELECT a.id, a.title, ar.name, a.artist_id, a.year, a.art, count(s.id), sum(s.length), max(s.added), max(s.bits), max(s.rate), "
        "(SELECT codec FROM songs WHERE album_id = a.id GROUP BY codec ORDER BY count(*) DESC LIMIT 1), "
        "(SELECT genre FROM songs WHERE album_id = a.id AND genre != '' LIMIT 1) "
        "FROM albums a JOIN artists ar ON ar.id = a.artist_id JOIN songs s ON s.album_id = a.id LEFT JOIN plays p ON p.path = s.path "
        "%1 GROUP BY a.id ORDER BY %2")
                              .arg(where.isEmpty() ? QString() : QStringLiteral("WHERE ") + where.join(QStringLiteral(" AND ")), order));
    q.bindAll(binds);
    while (q.next()) {
        const QString art = q.text(5);
        m_rows << QVariantMap{{"albumId", q.i64(0)}, {"title", q.text(1)}, {"artist", q.text(2)}, {"artistId", q.i64(3)}, {"year", q.i64(4)},
                              {"artUrl", ArtCache::url(art, 128)}, {"artUrlLarge", ArtCache::url(art, 512)}, {"songs", q.i64(6)},
                              {"length", q.dbl(7)}, {"lengthText", clockText(q.dbl(7))}, {"added", q.i64(8)},
                              {"badge", qualityBadge(q.text(11), int(q.i64(9)), int(q.i64(10)))}, {"genre", q.text(12)}};
    }
}

int AlbumsModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_rows.size()); }

QVariant AlbumsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    static const char *keys[] = {"albumId", "title", "artist", "artistId", "year", "artUrl", "artUrlLarge", "songs", "length", "lengthText", "added", "badge", "genre"};
    if (role == Qt::DisplayRole) role = TitleRole;
    const int i = role - AlbumIdRole;
    return i >= 0 && i < int(std::size(keys)) ? m_rows.at(index.row()).value(QLatin1String(keys[i])) : QVariant();
}

QHash<int, QByteArray> AlbumsModel::roleNames() const
{
    return {{AlbumIdRole, "albumId"}, {TitleRole, "title"}, {ArtistRole, "artist"}, {ArtistIdRole, "artistId"}, {YearRole, "year"},
            {ArtUrlRole, "artUrl"}, {ArtUrlLargeRole, "artUrlLarge"}, {SongsRole, "songs"}, {LengthRole, "length"},
            {LengthTextRole, "lengthText"}, {AddedRole, "added"}, {BadgeRole, "badge"}, {GenreRole, "genre"}};
}

QVariantMap AlbumsModel::get(int row) const { return row >= 0 && row < m_rows.size() ? m_rows.at(row) : QVariantMap(); }

// ---- artists ---------------------------------------------------------------------------------------

ArtistsModel::ArtistsModel(QObject *parent) : LibraryListModel(parent) {}

void ArtistsModel::setSearch(const QString &s) { if (s != m_search) { m_search = s; emit filterChanged(); reloadSoon(); } }

void ArtistsModel::fetch()
{
    m_rows.clear();
    const QString filter = m_search.trimmed().isEmpty() ? QString() : QStringLiteral("WHERE ar.name LIKE '%' || ?1 || '%' ");
    SqlQuery q(library()->db(), QStringLiteral(
        "SELECT ar.id, ar.name, count(DISTINCT s.album_id), count(s.id), "
        "(SELECT art FROM songs WHERE artist_id = ar.id AND art != '' ORDER BY year DESC LIMIT 1) "
        "FROM artists ar JOIN songs s ON s.artist_id = ar.id %1GROUP BY ar.id ORDER BY ar.name COLLATE NOCASE").arg(filter));
    if (!filter.isEmpty()) q.bind(1, m_search.trimmed());
    while (q.next())
        m_rows << QVariantMap{{"artistId", q.i64(0)}, {"name", q.text(1)}, {"albums", q.i64(2)}, {"songs", q.i64(3)},
                              {"artUrl", ArtCache::url(q.text(4), 128)}, {"artUrlLarge", ArtCache::url(q.text(4), 512)}};
}

int ArtistsModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_rows.size()); }

QVariant ArtistsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    static const char *keys[] = {"artistId", "name", "albums", "songs", "artUrl", "artUrlLarge"};
    if (role == Qt::DisplayRole) role = NameRole;
    const int i = role - ArtistIdRole;
    return i >= 0 && i < int(std::size(keys)) ? m_rows.at(index.row()).value(QLatin1String(keys[i])) : QVariant();
}

QHash<int, QByteArray> ArtistsModel::roleNames() const
{
    return {{ArtistIdRole, "artistId"}, {NameRole, "name"}, {AlbumsRole, "albums"}, {SongsRole, "songs"}, {ArtUrlRole, "artUrl"},
            {ArtUrlLargeRole, "artUrlLarge"}};
}

QVariantMap ArtistsModel::get(int row) const { return row >= 0 && row < m_rows.size() ? m_rows.at(row) : QVariantMap(); }

// ---- playlists -------------------------------------------------------------------------------------

PlaylistsModel::PlaylistsModel(QObject *parent) : LibraryListModel(parent)
{
    if (Library *lib = library()) connect(lib, &Library::playlistsChanged, this, &PlaylistsModel::reloadSoon);
}

void PlaylistsModel::fetch() { m_rows = library()->playlists(); }

int PlaylistsModel::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_rows.size()); }

QVariant PlaylistsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) return {};
    static const char *keys[] = {"playlist", "name", "count", "length", "lengthText", "artUrl", "artUrlLarge"};
    if (role == Qt::DisplayRole) role = NameRole;
    const int i = role - PlaylistRole;
    return i >= 0 && i < int(std::size(keys)) ? m_rows.at(index.row()).toMap().value(QLatin1String(keys[i])) : QVariant();
}

QHash<int, QByteArray> PlaylistsModel::roleNames() const
{
    return {{PlaylistRole, "playlist"}, {NameRole, "name"}, {CountRole, "count"}, {LengthRole, "length"}, {LengthTextRole, "lengthText"},
            {ArtUrlRole, "artUrl"}, {ArtUrlLargeRole, "artUrlLarge"}};
}

QVariantMap PlaylistsModel::get(int row) const { return row >= 0 && row < m_rows.size() ? m_rows.at(row).toMap() : QVariantMap(); }
}
