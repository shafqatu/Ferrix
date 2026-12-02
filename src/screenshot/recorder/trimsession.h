#pragma once
// What the trim window (TrimWindow.qml) works with: one recording, its
// facts (ffprobe), a strip of frames (ffmpeg), and Save, Copy and Delete.
//
// Options passed by the window, as a map:
//   { start, end (seconds kept), format: "mp4"|"webm"|"gif",
//     quality: "smaller"|"balanced"|"best", mic: bool, app: bool }
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QSize>
#include <QStringList>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <memory>

class TrimSession : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QUrl sourceUrl READ sourceUrl NOTIFY sourceChanged)
    Q_PROPERTY(QString title READ title NOTIFY sourceChanged)          // the file's name without extension
    Q_PROPERTY(QString formatNow READ formatNow NOTIFY sourceChanged)  // the file's own: mp4, webm, mkv…
    Q_PROPERTY(bool ready READ ready NOTIFY infoChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY infoChanged)        // the file couldn't be read
    Q_PROPERTY(double duration READ duration NOTIFY infoChanged)
    Q_PROPERTY(QSize videoSize READ videoSize NOTIFY infoChanged)
    Q_PROPERTY(double fps READ fps NOTIFY infoChanged)
    Q_PROPERTY(qint64 fileSize READ fileSize NOTIFY infoChanged)
    Q_PROPERTY(bool hasAudio READ hasAudio NOTIFY infoChanged)
    // Which sounds the recording has, and whether they were kept apart (then
    // each switch works on its own; else the sound goes or stays as a whole).
    Q_PROPERTY(bool micRecorded READ micRecorded NOTIFY infoChanged)
    Q_PROPERTY(bool appRecorded READ appRecorded NOTIFY infoChanged)
    Q_PROPERTY(bool soundKnown READ soundKnown NOTIFY infoChanged)
    Q_PROPERTY(bool separate READ separate NOTIFY infoChanged)
    Q_PROPERTY(int thumbnailCount READ thumbnailCount WRITE setThumbnailCount NOTIFY thumbnailsChanged)
    Q_PROPERTY(QStringList thumbnails READ thumbnails NOTIFY thumbnailsChanged)   // file URLs, "" until made
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString busyWhat READ busyWhat NOTIFY busyChanged)      // "save" | "copy"
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)   // 0…1
    Q_PROPERTY(QString folderLabel READ folderLabel CONSTANT)          // "Videos › Screen recordings"

public:
    explicit TrimSession(QObject *parent = nullptr);
    ~TrimSession() override;

    QString source() const { return m_source; }
    void setSource(const QString &source);
    QUrl sourceUrl() const { return QUrl::fromLocalFile(m_source); }
    QString title() const;
    QString formatNow() const;
    bool ready() const { return m_ready; }
    QString problem() const { return m_problem; }
    double duration() const { return m_duration; }
    QSize videoSize() const { return m_videoSize; }
    double fps() const { return m_fps; }
    qint64 fileSize() const { return m_fileSize; }
    bool hasAudio() const { return m_hasAudio; }
    bool micRecorded() const { return m_mic; }
    bool appRecorded() const { return m_app; }
    bool soundKnown() const { return m_soundKnown; }
    bool separate() const { return !m_stems.isEmpty(); }
    int thumbnailCount() const { return m_thumbCount; }
    void setThumbnailCount(int n);
    QStringList thumbnails() const { return m_thumbs; }
    bool busy() const { return m_job != nullptr; }
    QString busyWhat() const { return m_jobKind; }
    double progress() const { return m_progress; }
    QString folderLabel() const;

    // Nothing to do: the whole recording, as it is.
    Q_INVOKABLE bool unchanged(const QVariantMap &options) const;
    // About how big the file will be, in bytes.
    Q_INVOKABLE double estimate(const QVariantMap &options) const;
    // Into Videos › Screen recordings; a trimmed or converted copy replaces
    // the recording, which goes to the Trash (so nothing is lost for good).
    Q_INVOKABLE void save(const QVariantMap &options);
    // The file (made first if anything changed) onto the clipboard, for
    // pasting into Files or a chat.
    Q_INVOKABLE void copy(const QVariantMap &options);
    // The recording to the Trash.
    Q_INVOKABLE bool remove();
    Q_INVOKABLE void cancel();
    // "1:08", "12:03", "1:02:03"
    Q_INVOKABLE QString clock(double seconds) const;
    Q_INVOKABLE QString sizeText(double bytes) const;

signals:
    void sourceChanged();
    void infoChanged();
    void thumbnailsChanged();
    void busyChanged();
    void progressChanged();
    void saved(const QString &path);
    void copied(const QString &path);
    void removed();
    void failed(const QString &message);

private:
    void probe();
    void makeThumbnails();
    void nextThumbnail();
    void stopThumbnails();
    void runExport(const QVariantMap &options, const QString &output, const QString &kind);
    void exportDone(bool ok);
    void putOnClipboard(const QString &path);
    int soundFor(const QVariantMap &options) const;

    QString m_source;
    bool m_ready = false;
    QString m_problem;
    double m_duration = 0;
    QSize m_videoSize;
    double m_fps = 0;
    qint64 m_fileSize = 0;
    bool m_hasAudio = false;
    bool m_mic = false, m_app = false, m_soundKnown = false;
    QString m_stems;
    int m_thumbCount = 12;
    QStringList m_thumbs;
    int m_thumbNext = 0, m_thumbRunning = 0;
    quint64 m_thumbGeneration = 0;
    QList<QPointer<QProcess>> m_thumbJobs;
    std::unique_ptr<QTemporaryDir> m_thumbDir;
    QPointer<QProcess> m_probe;
    QProcess *m_job = nullptr;
    QString m_jobKind, m_jobTemp, m_jobOutput;
    QVariantMap m_jobOptions;
    double m_jobLength = 0;
    double m_progress = 0;
};
