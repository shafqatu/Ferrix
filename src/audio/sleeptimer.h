#pragma once
// The sleep timer: stop after some minutes, at the end of this song or at
// the end of the album, fading the sound out over the last 10 seconds. The
// volume comes back (for next time) once it has stopped.
#include <QObject>
#include <QQmlEngine>
#include <QTimer>

namespace Audio
{
class Player;
class QueueModel;

class SleepTimer : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(SleepTimer)
    QML_UNCREATABLE("Use AudioApp.sleep")
    Q_PROPERTY(QString mode READ mode NOTIFY changed)               // "", minutes, song, album
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(double minutes READ minutes NOTIFY changed)          // what was chosen (minutes mode)
    Q_PROPERTY(double remaining READ remaining NOTIFY tick)         // seconds until it stops, -1 when not known
    Q_PROPERTY(QString remainingText READ remainingText NOTIFY tick)
    Q_PROPERTY(bool fading READ fading NOTIFY tick)
    Q_PROPERTY(QString endsAt READ endsAt NOTIFY tick)              // "23:14", the clock time it stops

  public:
    SleepTimer(Player *player, QueueModel *queue, QObject *parent = nullptr);

    QString mode() const { return m_mode; }
    bool active() const { return !m_mode.isEmpty(); }
    double minutes() const { return m_minutes; }
    double remaining() const { return m_remaining; }
    QString remainingText() const;
    bool fading() const { return m_fading; }
    QString endsAt() const;

    Q_INVOKABLE void startMinutes(double minutes);
    Q_INVOKABLE void endOfSong();
    Q_INVOKABLE void endOfAlbum();
    Q_INVOKABLE void cancel();
    /** For the self-test: a shorter fade */
    void setFadeSeconds(double s) { m_fadeLength = s; }
    void startSeconds(double seconds);

  signals:
    void changed();
    void tick();
    void stopped();   // it put the music to sleep

  private:
    void update();
    void finish();
    double songLeft() const;

    Player *m_player;
    QueueModel *m_queue;
    QTimer m_timer;
    QString m_mode;
    double m_minutes = 0, m_remaining = -1, m_fadeLength = 10;
    qint64 m_deadline = 0;       // minutes mode: when, in ms since the epoch
    int m_entryAtStart = -1;     // song mode: the queue row that was playing
    QString m_album;             // album mode: the album playing
    bool m_fading = false;
};
}
