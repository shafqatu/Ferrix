#pragma once
// Editing tags, in the app, with TagLib: one song or many at once (a field
// all of them share shows its value; one they don't is "mixed" and stays as
// each has it unless typed over). Title, artist, album, album artist,
// track and disc (of how many), year, genre, composer, comment, lyrics,
// the cover (set or removed) and ReplayGain. MP3 is written as ID3v2.4; M4A,
// FLAC, Ogg Vorbis and Opus, WMA, APE, WavPack, AIFF, WAV and DSF in their
// own kinds of tag.
//
// "Even out loudness" measures the songs with the sealed scanner's loudness
// pass (each album as a whole) and writes the REPLAYGAIN_* tags.
#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantMap>

namespace Audio
{
class ScanClient;

class TagEditor : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList paths READ paths WRITE setPaths NOTIFY pathsChanged)
    Q_PROPERTY(int count READ count NOTIFY pathsChanged)
    // field → {value, mixed (the songs differ), changed}
    Q_PROPERTY(QVariantMap fields READ fields NOTIFY fieldsChanged)
    Q_PROPERTY(QStringList fieldNames READ fieldNames CONSTANT)
    // {url, mixed, present, changed, removed}
    Q_PROPERTY(QVariantMap art READ art NOTIFY fieldsChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY fieldsChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(int done READ done NOTIFY busyChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    // The songs' ReplayGain now: {track: "−6.2 dB" or "mixed" or "", album: …}
    Q_PROPERTY(QVariantMap loudness READ loudness NOTIFY fieldsChanged)
    // Each song, for "Each song": [{path, title, artist, track, disc, lyrics, changed}]
    Q_PROPERTY(QVariantList songs READ songs NOTIFY fieldsChanged)
    // After "Even out loudness": "album −6.2 dB, songs −4.9 to −7.8 dB" ("" before)
    Q_PROPERTY(QString loudnessSummary READ loudnessSummary NOTIFY fieldsChanged)

  public:
    explicit TagEditor(QObject *parent = nullptr);
    ~TagEditor() override;

    QStringList paths() const { return m_paths; }
    void setPaths(const QStringList &paths);
    int count() const { return int(m_paths.size()); }
    QVariantMap fields() const;
    QStringList fieldNames() const;
    QVariantMap art() const;
    bool dirty() const;
    bool busy() const { return m_busy; }
    int done() const { return m_done; }
    QString error() const { return m_error; }
    QVariantMap loudness() const;
    QVariantList songs() const;
    QString loudnessSummary() const { return m_loudnessSummary; }

    /** A field typed in ("" clears it in every song) */
    Q_INVOKABLE void set(const QString &field, const QVariant &value);
    Q_INVOKABLE void reset();
    /** One song's own field ("Each song", "Lyrics") */
    Q_INVOKABLE void setForSong(int index, const QString &field, const QVariant &value);
    /** Track numbers 1…n in the order the songs are in, of n */
    Q_INVOKABLE void numberTracks();
    /** A picture file the person chose, as the cover */
    Q_INVOKABLE bool setArtFile(const QString &path);
    Q_INVOKABLE void removeArt();
    /** Writes what changed to every song; false (and error) if any couldn't be written */
    Q_INVOKABLE bool save();
    /** Measures (album by album) and writes ReplayGain; loudnessDone when finished */
    Q_INVOKABLE void evenLoudness();

    /** A song's fields as its tags have them (TagLib, in the app) */
    static QVariantMap read(const QString &path);
    /** Writes changed fields and, with `art`, the cover (an empty one removes it) */
    static bool write(const QString &path, const QVariantMap &changes, const QByteArray *art, QString *error);

  signals:
    void pathsChanged();
    void fieldsChanged();
    void busyChanged();
    void errorChanged();
    void saved(const QStringList &paths);
    void loudnessDone(bool ok, const QString &message);

  private:
    enum ArtChange { ArtKeep, ArtSet, ArtRemove };
    void load();
    void setError(const QString &text);
    void setBusy(bool on);

    QStringList m_paths;
    QList<QVariantMap> m_read;        // each song's fields
    QVariantMap m_changes;
    QList<QVariantMap> m_songChanges;   // each song's own, over the shared ones
    QString m_loudnessSummary;
    ArtChange m_artChange = ArtKeep;
    QByteArray m_newArt;
    QString m_newArtKey;
    bool m_busy = false;
    int m_done = 0;
    QString m_error;
    ScanClient *m_scanner = nullptr;
};
}
