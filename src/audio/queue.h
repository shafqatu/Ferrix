#pragma once
// The queue: what plays now and next. It is mpv's own playlist underneath
// (so songs follow each other without a gap); this is that list for QML,
// with each song's title, artist and cover, and the queue's commands: play
// next, add, reorder, remove, clear, shuffle (the song playing stays first)
// and repeat off, all or one. The app saves it between runs (state()).
#include "song.h"

#include <QAbstractListModel>
#include <QJsonObject>
#include <QQmlEngine>
#include <QSet>

namespace Audio
{
class Library;
class Player;

class QueueModel : public QAbstractListModel
{
    Q_OBJECT
    QML_NAMED_ELEMENT(QueueModel)
    QML_UNCREATABLE("Use AudioApp.queue")
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentChanged)
    Q_PROPERTY(QString currentPath READ currentPath NOTIFY currentChanged)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY shuffleChanged)
    Q_PROPERTY(QString repeat READ repeat WRITE setRepeat NOTIFY repeatChanged)    // off, all, one
    Q_PROPERTY(bool canGoNext READ canGoNext NOTIFY currentChanged)
    Q_PROPERTY(bool canGoPrevious READ canGoPrevious NOTIFY currentChanged)
    Q_PROPERTY(double totalLength READ totalLength NOTIFY countChanged)
    Q_PROPERTY(QString upNextText READ upNextText NOTIFY currentChanged)           // "6 songs · 24 min"

  public:
    enum Role {
        EntryIdRole = Qt::UserRole + 1, PathRole, TitleRole, ArtistRole, AlbumRole, LengthRole, LengthTextRole, ArtUrlRole, ArtUrlLargeRole,
        CurrentRole, PlayedRole, InLibraryRole, IndexRole, AddedByYouRole
    };
    QueueModel(Player *player, Library *library, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_entries.size()); }
    int currentIndex() const { return m_current; }
    QString currentPath() const { return m_current >= 0 && m_current < m_entries.size() ? m_entries[m_current].path : QString(); }
    bool shuffle() const { return m_shuffle; }
    void setShuffle(bool on);
    QString repeat() const { return m_repeat; }
    void setRepeat(const QString &mode);
    bool canGoNext() const { return m_current + 1 < m_entries.size() || (m_repeat == QLatin1String("all") && !m_entries.isEmpty()); }
    bool canGoPrevious() const { return m_current >= 0; }
    double totalLength() const;
    QString upNextText() const;

    /** These songs, as the queue, from `start` */
    Q_INVOKABLE void play(const QStringList &paths, int start = 0);
    /** These songs shuffled, from a random one */
    Q_INVOKABLE void shufflePlay(const QStringList &paths);
    Q_INVOKABLE void playIndex(int index);
    Q_INVOKABLE void playNext(const QStringList &paths);
    Q_INVOKABLE void add(const QStringList &paths);
    /** `to`: the row it ends up in */
    Q_INVOKABLE void move(int from, int to);
    Q_INVOKABLE void remove(int index);
    Q_INVOKABLE void clear();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE QStringList paths() const;
    Q_INVOKABLE QVariantMap get(int index) const;

    /** What's known about a song: the library's row, or the scanner's for a file from elsewhere */
    Song song(const QString &path) const;
    Song currentSong() const { return song(currentPath()); }
    void setOutsideInfo(const QString &path, const Song &s);
    const QHash<QString, Song> &outsideInfo() const { return m_outside; }
    /** The album a row's song is on ("" when none): the sleep timer's "end of the album" */
    QString albumKey(int index) const;
    /** The file of a queue entry (mpv's id), "" when it's gone */
    QString pathOfEntry(qint64 entryId) const;
    double lengthAt(int index) const;

    /** --screenshot: a queue as the design shows it, nothing loaded into mpv */
    void setDemo(const QStringList &paths, int current, const QList<int> &addedByYou);

    /** {paths, index, position, shuffle, repeat, order} */
    QJsonObject state() const;
    /** The queue as it was left, paused at its place */
    void restore(const QJsonObject &state);

  signals:
    void countChanged();
    void currentChanged();
    void shuffleChanged();
    void repeatChanged();
    /** The song playing is another one */
    void songChanged();

  private:
    struct Entry
    {
        qint64 id;
        QString path;
    };
    void sync();
    void reorder(const QList<qint64> &order);
    void forgetCache();
    QSet<qint64> ids() const;
    void markAdded(const QSet<qint64> &before);

    Player *m_player;
    Library *m_library;
    QList<Entry> m_entries;
    int m_current = -1;
    QString m_currentPath;
    bool m_shuffle = false, m_batch = false;
    bool m_demo = false;                      // --screenshot: mpv's (empty) playlist isn't followed
    QString m_repeat = QStringLiteral("off");
    QList<qint64> m_order;                    // the entries' order before shuffling
    QSet<qint64> m_added;                     // entries the person added (play next, add to queue)
    mutable QHash<QString, Song> m_cache;     // library rows, read once
    QHash<QString, Song> m_outside;
};
}
