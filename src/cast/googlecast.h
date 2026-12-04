#pragma once
// Casting to one Google Cast device: the link (channel.h), the genuine-device
// check's outcome, the Default Media Receiver (Google's own player app on
// every Cast device, id CC1AD845) and what it plays, fetched from this
// computer (httpserver.h). Videos and music play from the file; photos as a
// still video; the screen or a window as a live stream.
#include "discovery.h"
#include "media.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>

class CastChannel;
class Door;
class LiveStream;
class MediaServer;

class GoogleCastSession : public QObject
{
    Q_OBJECT

  public:
    enum Phase { Connecting, NotProven, Launching, Loading, Playing, Ended };

    GoogleCastSession(const Screen &screen, const QString &id, QObject *parent = nullptr);
    ~GoogleCastSession() override;

    QString id() const { return m_id; }
    const Screen &screen() const { return m_screen; }
    Phase phase() const { return m_phase; }
    /** Stopped because the TV couldn't prove it's genuine (and wasn't trusted anyway). */
    bool notProven() const { return m_notProven; }
    /** The genuine-device check: "yes", "no", or "" before the TV answered. */
    QString proof() const;
    /** Start talking to the TV. A device that can't prove it's genuine stops at NotProven unless trusted. */
    void start(bool trustUnproven);

    // What to show. Each replaces what the TV shows now.
    void playFile(const QString &path, double position, const QString &subtitleId, int audioIndex, bool autoplay);
    void showPhotos(const QStringList &paths, int index, int slideshowSeconds);
    void showPhoto(int index);
    /** The screen or a window: what is "screen" or "window". Takes the stream. */
    void playLive(LiveStream *live, const QString &what, const QString &title);

    void play();
    void pause();
    void seek(double seconds);
    void setVolume(double level);
    void setMuted(bool muted);
    void setSubtitle(const QString &id);   // "" = off
    /** Ends it: the TV goes back to its own screen. */
    void stop(const QString &why = QString());

    /** {id, screen, screenName, model, kind, what, title, file, phase, state, position, duration, volume, muted,
     *   since, genuine, why, steps, subtitles, subtitle, photo:{index,count}} */
    QJsonObject status() const;

  signals:
    void changed();
    /** Finished for good (stopped here, by the TV, or failed); why is for people. */
    void ended(const QString &why);

  private:
    void onOpened();
    void onMessage(const QString &source, const QString &ns, const QJsonObject &body);
    void launchReceiver();
    void whenReady(std::function<void()> fn);
    void readReceiverStatus(const QJsonObject &status);
    void readMediaStatus(const QJsonObject &body);
    bool ensureServer();
    void load(const QString &url, const QString &mime, bool live, double position, bool autoplay, const QJsonObject &metadata,
              const QJsonArray &tracks, const QJsonArray &activeTracks);
    void loadCurrentFile(double position, bool autoplay);
    void loadSubtitleThen(double shift, std::function<void(QString url)> then);
    void fail(const QString &why);
    void mediaCommand(const QString &type, QJsonObject extra = {});
    double position() const;

    QString m_id;
    Screen m_screen;
    Phase m_phase = Connecting;
    bool m_trust = false;
    bool m_notProven = false;
    CastChannel *m_channel = nullptr;
    MediaServer *m_server = nullptr;
    Door *m_door = nullptr;
    QString m_transport, m_receiverSession;
    QList<std::function<void()>> m_pending;
    QString m_failure;
    QDateTime m_since;

    // What plays
    QString m_what;             // video, music, photo, screen, window
    QString m_title, m_file;
    media::Plan m_plan;
    media::Capabilities m_caps;
    QString m_subtitle;         // id, "" = off
    QByteArray m_vtt;           // the whole subtitle as WebVTT, from the start of the file
    double m_offset = 0;        // remux/convert: where the stream the TV plays starts in the file
    QPointer<LiveStream> m_live;
    QStringList m_photos;
    int m_photo = -1;
    QString m_photoDir;
    QTimer m_slideshow;

    // What the TV says
    qint64 m_mediaSession = -1;
    QString m_state = QStringLiteral("IDLE");   // PLAYING, PAUSED, BUFFERING, IDLE
    double m_time = 0, m_duration = 0;
    qint64 m_timeAt = 0;        // when m_time was reported (ms since epoch)
    double m_volume = 1;
    bool m_muted = false;
    bool m_loading = false;
};
