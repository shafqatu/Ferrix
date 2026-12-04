#pragma once
// The library's lists for QML. Each reads Library::current() and reloads
// when the library changes.
//
//   SongsModel { source: "songs"; sort: "artist" }
//     source: songs (every song but recordings), album (key: albumId), artist (key: artistId),
//             playlist (key: its file), search (key: the words), recent (recently added),
//             loved, mostPlayed, recordings, paths (key: a list of paths)
//     sort:   "" (the source's own order), name, artist, album, year, added, plays, length, track
//   AlbumsModel { artistId: 0; search: ""; sort: "name" }       sort: name, artist, year, added
//   ArtistsModel { search: "" }
//   PlaylistsModel { }
#include "song.h"

#include <QAbstractListModel>
#include <QQmlEngine>
#include <QTimer>

namespace Audio
{
class Library;

// Shared by the four: reload when the library changes (soon, not at once)
class LibraryListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY countChanged)
  public:
    explicit LibraryListModel(QObject *parent = nullptr);
    int count() const { return rowCount(); }
    /** Reads the rows again now */
    Q_INVOKABLE void reload();

  signals:
    void countChanged();

  protected:
    virtual void fetch() = 0;   // fills the rows (between begin/endResetModel)
    void reloadSoon() { m_soon.start(); }
    Library *library() const;

  private:
    QTimer m_soon;
};

class SongsModel : public LibraryListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QVariant key READ key WRITE setKey NOTIFY sourceChanged)
    Q_PROPERTY(QString sort READ sort WRITE setSort NOTIFY sortChanged)
    Q_PROPERTY(bool descending READ descending WRITE setDescending NOTIFY sortChanged)
    Q_PROPERTY(int limit READ limit WRITE setLimit NOTIFY sourceChanged)        // 0: all
    Q_PROPERTY(double totalLength READ totalLength NOTIFY countChanged)
    Q_PROPERTY(QString totalText READ totalText NOTIFY countChanged)              // "12 songs · 48 min"

  public:
    enum Role {
        PathRole = Qt::UserRole + 1, SongIdRole, TitleRole, ArtistRole, AlbumRole, AlbumArtistRole, GenreRole, YearRole, TrackRole, DiscRole,
        LengthRole, LengthTextRole, ArtUrlRole, ArtUrlLargeRole, PlaysRole, LastPlayedRole, LovedRole, AddedRole, CodecRole, QualityRole,
        InLibraryRole, AlbumIdRole, ArtistIdRole
    };
    explicit SongsModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString source() const { return m_source; }
    void setSource(const QString &s);
    QVariant key() const { return m_key; }
    void setKey(const QVariant &k);
    QString sort() const { return m_sort; }
    void setSort(const QString &s);
    bool descending() const { return m_descending; }
    void setDescending(bool on);
    int limit() const { return m_limit; }
    void setLimit(int n);
    double totalLength() const;
    QString totalText() const;

    Q_INVOKABLE QVariantMap get(int row) const;
    Q_INVOKABLE QStringList paths() const;
    Q_INVOKABLE int indexOf(const QString &path) const;
    /** Songs from elsewhere (a playlist's) are shown with what the scanner said */
    void setOutsideInfo(const QHash<QString, Song> *info) { m_outside = info; }

  signals:
    void sourceChanged();
    void sortChanged();

  protected:
    void fetch() override;

  private:
    QString orderBy() const;
    void statsChanged(const QString &path);
    QList<Song> m_rows;
    QString m_source = QStringLiteral("songs"), m_sort;
    QVariant m_key;
    bool m_descending = false;
    int m_limit = 0;
    const QHash<QString, Song> *m_outside = nullptr;
};

class AlbumsModel : public LibraryListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qint64 artistId READ artistId WRITE setArtistId NOTIFY filterChanged)   // 0: every artist
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY filterChanged)
    Q_PROPERTY(QString sort READ sort WRITE setSort NOTIFY filterChanged)             // name, artist, year, added, plays
    Q_PROPERTY(bool descending READ descending WRITE setDescending NOTIFY filterChanged)

  public:
    enum Role {
        AlbumIdRole = Qt::UserRole + 1, TitleRole, ArtistRole, ArtistIdRole, YearRole, ArtUrlRole, ArtUrlLargeRole, SongsRole, LengthRole,
        LengthTextRole, AddedRole, BadgeRole, GenreRole
    };
    explicit AlbumsModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    qint64 artistId() const { return m_artistId; }
    void setArtistId(qint64 id);
    QString search() const { return m_search; }
    void setSearch(const QString &s);
    QString sort() const { return m_sort; }
    void setSort(const QString &s);
    bool descending() const { return m_descending; }
    void setDescending(bool on);
    Q_INVOKABLE QVariantMap get(int row) const;

  signals:
    void filterChanged();

  protected:
    void fetch() override;

  private:
    QList<QVariantMap> m_rows;
    qint64 m_artistId = 0;
    QString m_search, m_sort = QStringLiteral("name");
    bool m_descending = false;
};

class ArtistsModel : public LibraryListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY filterChanged)

  public:
    enum Role { ArtistIdRole = Qt::UserRole + 1, NameRole, AlbumsRole, SongsRole, ArtUrlRole, ArtUrlLargeRole };
    explicit ArtistsModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    QString search() const { return m_search; }
    void setSearch(const QString &s);
    Q_INVOKABLE QVariantMap get(int row) const;

  signals:
    void filterChanged();

  protected:
    void fetch() override;

  private:
    QList<QVariantMap> m_rows;
    QString m_search;
};

class PlaylistsModel : public LibraryListModel
{
    Q_OBJECT
    QML_ELEMENT

  public:
    enum Role { PlaylistRole = Qt::UserRole + 1, NameRole, CountRole, LengthRole, LengthTextRole, ArtUrlRole, ArtUrlLargeRole };
    explicit PlaylistsModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    Q_INVOKABLE QVariantMap get(int row) const;

  protected:
    void fetch() override;

  private:
    QVariantList m_rows;
};

/** "Hi-Res" (24-bit over 48 kHz, or DSD), "Lossless" or "" for an album or song */
QString qualityBadge(const QString &codec, int bits, int rate);
}
