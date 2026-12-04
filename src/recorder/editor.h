#pragma once
// Editing one recording, for the Edit, Noise and Details panels: trim to a
// selection, cut a part out, split at the playhead, undo, rename, tags,
// markers, and noise reduction with a before/after preview. Each change runs
// on a worker thread (edits.h) and keeps the recordings list up to date.
#include "basics.h"

#include <QObject>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>
#include <functional>
#include <memory>

namespace Rec
{
class EditorSession : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY loaded)
    Q_PROPERTY(bool valid READ valid NOTIFY loaded)
    Q_PROPERTY(QString name READ name NOTIFY loaded)
    Q_PROPERTY(double duration READ duration NOTIFY loaded)
    Q_PROPERTY(QString summary READ summary NOTIFY loaded)          // "14:32 · Voice · 1.9 MB"
    Q_PROPERTY(QString kindText READ kindText NOTIFY loaded)        // "Opus · mono · 24 kbit/s"
    Q_PROPERTY(QString sizeText READ sizeText NOTIFY loaded)
    Q_PROPERTY(QString where READ where CONSTANT)                   // "Music › Recordings"
    Q_PROPERTY(QString cutNote READ cutNote NOTIFY loaded)          // how a cut treats this format
    Q_PROPERTY(QByteArray peaks READ peaks NOTIFY loaded)
    Q_PROPERTY(QVariantList markers READ markers NOTIFY loaded)
    Q_PROPERTY(QVariantMap tags READ tags NOTIFY loaded)            // title, artist, album, date, comment
    Q_PROPERTY(double selectionFrom READ selectionFrom WRITE setSelectionFrom NOTIFY selectionChanged)   // −1: none
    Q_PROPERTY(double selectionTo READ selectionTo WRITE setSelectionTo NOTIFY selectionChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoChanged)
    Q_PROPERTY(QString undoText READ undoText NOTIFY undoChanged)   // "Undo the trim"
    // Noise reduction
    Q_PROPERTY(QString noiseStrength READ noiseStrength WRITE setNoiseStrength NOTIFY noiseChanged)   // light, medium, strong
    Q_PROPERTY(bool rumbleCut READ rumbleCut WRITE setRumbleCut NOTIFY noiseChanged)
    Q_PROPERTY(double noiseFrom READ noiseFrom WRITE setNoiseFrom NOTIFY noiseChanged)   // the quiet stretch; −1: found by itself
    Q_PROPERTY(double noiseTo READ noiseTo WRITE setNoiseTo NOTIFY noiseChanged)
    Q_PROPERTY(bool noisePicked READ noisePicked NOTIFY noiseChanged)                   // chosen by the person
    Q_PROPERTY(QString noiseAt READ noiseAt NOTIFY noiseChanged)                        // "0:03"
    Q_PROPERTY(double previewAt READ previewAt NOTIFY previewChanged)
    Q_PROPERTY(bool previewReady READ previewReady NOTIFY previewChanged)
    Q_PROPERTY(QString previewBefore READ previewBefore NOTIFY previewChanged)          // WAV files to listen to
    Q_PROPERTY(QString previewAfter READ previewAfter NOTIFY previewChanged)
    Q_PROPERTY(QByteArray previewBeforePeaks READ previewBeforePeaks NOTIFY previewChanged)
    Q_PROPERTY(QByteArray previewAfterPeaks READ previewAfterPeaks NOTIFY previewChanged)
    Q_PROPERTY(double noiseBeforeDb READ noiseBeforeDb NOTIFY previewChanged)           // hiss and hum
    Q_PROPERTY(double noiseAfterDb READ noiseAfterDb NOTIFY previewChanged)
    Q_PROPERTY(double voiceBeforeDb READ voiceBeforeDb NOTIFY previewChanged)
    Q_PROPERTY(double voiceAfterDb READ voiceAfterDb NOTIFY previewChanged)

  public:
    explicit EditorSession(QObject *parent = nullptr);
    ~EditorSession() override;

    QString path() const { return m_path; }
    void setPath(const QString &path);
    bool valid() const { return !m_path.isEmpty(); }
    QString name() const { return m_name; }
    double duration() const { return m_duration; }
    QString summary() const;
    QString kindText() const { return m_kindText; }
    QString sizeText() const;
    QString where() const;
    QString cutNote() const;
    QByteArray peaks() const { return m_peaks; }
    QVariantList markers() const { return markersToVariant(m_markers); }
    QVariantMap tags() const { return m_tags; }
    double selectionFrom() const { return m_selFrom; }
    void setSelectionFrom(double v);
    double selectionTo() const { return m_selTo; }
    void setSelectionTo(double v);
    bool busy() const { return m_busy; }
    double progress() const { return m_progress; }
    QString error() const { return m_error; }
    bool canUndo() const { return !m_undo.isEmpty(); }
    QString undoText() const;
    QString noiseStrength() const { return m_strength; }
    void setNoiseStrength(const QString &s);
    bool rumbleCut() const { return m_rumble; }
    void setRumbleCut(bool on);
    double noiseFrom() const { return m_noiseFrom; }
    void setNoiseFrom(double v);
    double noiseTo() const { return m_noiseTo; }
    void setNoiseTo(double v);
    bool noisePicked() const { return m_noisePicked; }
    QString noiseAt() const;
    double previewAt() const { return m_previewAt; }
    bool previewReady() const { return !m_previewAfter.isEmpty(); }
    QString previewBefore() const { return m_previewBefore; }
    QString previewAfter() const { return m_previewAfter; }
    QByteArray previewBeforePeaks() const { return m_beforePeaks; }
    QByteArray previewAfterPeaks() const { return m_afterPeaks; }
    double noiseBeforeDb() const { return m_levels[0]; }
    double noiseAfterDb() const { return m_levels[1]; }
    double voiceBeforeDb() const { return m_levels[2]; }
    double voiceAfterDb() const { return m_levels[3]; }

    Q_INVOKABLE void select(double from, double to);
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE void trimToSelection();
    Q_INVOKABLE void cutSelection();
    Q_INVOKABLE void splitAt(double seconds);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void rename(const QString &newName);
    // One tag (title renames the file too), or several
    Q_INVOKABLE void setTag(const QString &key, const QString &value);
    Q_INVOKABLE void setTags(const QVariantMap &tags);
    Q_INVOKABLE void addMarker(double seconds, const QString &name = {});
    Q_INVOKABLE void renameMarker(int index, const QString &name);
    Q_INVOKABLE void removeMarker(int index);
    // Noise: the quiet stretch found again by itself, a preview, and applying it
    Q_INVOKABLE void findQuietStretch();
    Q_INVOKABLE void makePreview(double at = -1);
    Q_INVOKABLE void applyNoiseReduction();
    Q_INVOKABLE void share();
    Q_INVOKABLE void showInFiles();
    Q_INVOKABLE void openInAudio();
    // Screenshots: a made-up recording (no file)
    void setDemo(const QString &name, double duration, const QByteArray &peaks, const Markers &markers, const QVariantMap &tags,
                 const QString &kindText, qint64 size);
    void setDemoPreview(const QByteArray &before, const QByteArray &after, double at, double noiseFrom, double noiseTo, const QList<double> &levels);
    // Tests: wait for the worker
    bool waitUntilDone(int timeoutMs);

  signals:
    void loaded();
    void selectionChanged();
    void busyChanged();
    void progressChanged();
    void errorChanged();
    void undoChanged();
    void noiseChanged();
    void previewChanged();
    // what: trim, cut, split, undo, rename, tags, markers, noise, preview
    void done(const QString &what, bool ok, const QString &message);

  private:
    struct Undo
    {
        QString what;          // trim, cut, split, noise, rename
        QString path;          // the recording as it is after the edit
        QString trashed;       // the old version in the Trash
        QString extra;         // split: the second part; rename: the old path
    };
    struct Outcome;
    void reload();
    void run(const QString &what, std::function<Outcome()> job);
    void setError(const QString &e);

    QString m_path, m_name, m_kindText;
    double m_duration = 0;
    qint64 m_size = 0;
    QByteArray m_peaks;
    Markers m_markers;
    QVariantMap m_tags;
    QString m_preset;
    double m_selFrom = -1, m_selTo = -1;
    bool m_busy = false;
    double m_progress = 0;
    QString m_error;
    QList<Undo> m_undo;
    QString m_strength = QStringLiteral("medium");
    bool m_rumble = false, m_noisePicked = false;
    double m_noiseFrom = -1, m_noiseTo = -1;
    double m_previewAt = 0;
    QString m_previewBefore, m_previewAfter;
    QByteArray m_beforePeaks, m_afterPeaks;
    double m_levels[4] = {-90, -90, -90, -90};
    std::unique_ptr<QTemporaryDir> m_temp;
    bool m_demo = false;
};
}
