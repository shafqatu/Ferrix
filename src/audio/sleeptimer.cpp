#include "sleeptimer.h"

#include "player.h"
#include "queue.h"
#include "song.h"

#include <QDateTime>
#include <QLocale>

namespace Audio
{
SleepTimer::SleepTimer(Player *player, QueueModel *queue, QObject *parent) : QObject(parent), m_player(player), m_queue(queue)
{
    m_timer.setInterval(100);
    connect(&m_timer, &QTimer::timeout, this, &SleepTimer::update);
}

QString SleepTimer::endsAt() const
{
    if (m_remaining < 0) return {};
    QString format = QLocale().timeFormat(QLocale::ShortFormat);
    format.remove(QStringLiteral(":ss"));
    return QLocale().toString(QDateTime::currentDateTime().addSecs(qint64(std::ceil(m_remaining))).time(), format);
}

QString SleepTimer::remainingText() const { return m_remaining < 0 ? QString() : clockText(std::ceil(m_remaining)); }

void SleepTimer::startMinutes(double minutes)
{
    if (minutes <= 0) {
        cancel();
        return;
    }
    m_minutes = minutes;
    startSeconds(minutes * 60);
}

void SleepTimer::startSeconds(double seconds)
{
    cancel();
    m_mode = QStringLiteral("minutes");
    m_deadline = QDateTime::currentMSecsSinceEpoch() + qint64(seconds * 1000);
    m_timer.start();
    update();
    emit changed();
}

void SleepTimer::endOfSong()
{
    cancel();
    if (m_queue->currentIndex() < 0) return;
    m_mode = QStringLiteral("song");
    m_entryAtStart = m_queue->currentIndex();
    m_timer.start();
    update();
    emit changed();
}

void SleepTimer::endOfAlbum()
{
    cancel();
    m_album = m_queue->albumKey(m_queue->currentIndex());
    // A song on no album: the end of the song is the end of its "album"
    if (m_album.isEmpty()) {
        endOfSong();
        return;
    }
    m_mode = QStringLiteral("album");
    m_timer.start();
    update();
    emit changed();
}

void SleepTimer::cancel()
{
    const bool was = active();
    m_timer.stop();
    m_mode.clear();
    m_remaining = -1;
    m_fading = false;
    m_player->setFade(1);
    if (was) {
        emit changed();
        emit tick();
    }
}

double SleepTimer::songLeft() const
{
    const double d = m_player->duration();
    if (d <= 0) return -1;
    return std::max(0.0, d - m_player->position()) / std::max(0.5, m_player->speed());
}

void SleepTimer::update()
{
    if (m_mode == QLatin1String("minutes")) {
        m_remaining = std::max(0.0, (m_deadline - QDateTime::currentMSecsSinceEpoch()) / 1000.0);
    } else if (m_mode == QLatin1String("song")) {
        // Already on to the next one (the end came between two looks): stop there
        if (m_queue->currentIndex() != m_entryAtStart) {
            finish();
            return;
        }
        m_remaining = songLeft();
    } else if (m_mode == QLatin1String("album")) {
        const int at = m_queue->currentIndex();
        if (m_queue->albumKey(at) != m_album) {
            finish();
            return;
        }
        double left = songLeft();
        for (int i = at + 1; left >= 0 && i < m_queue->count() && m_queue->albumKey(i) == m_album; ++i)
            left += m_queue->lengthAt(i) / std::max(0.5, m_player->speed());
        m_remaining = left;
    } else {
        return;
    }
    // Paused: nothing fades; the time still runs for minutes
    if (m_remaining >= 0 && m_remaining <= m_fadeLength && m_player->playing()) {
        m_fading = true;
        m_player->setFade(m_remaining / std::max(0.1, m_fadeLength));
    }
    emit tick();
    const double end = m_mode == QLatin1String("minutes") ? 0.0 : 0.15;
    if (m_remaining >= 0 && m_remaining <= end) finish();
}

void SleepTimer::finish()
{
    m_timer.stop();
    const QString mode = m_mode;
    m_player->setFade(0);
    m_player->setPaused(true);
    if (mode == QLatin1String("song") || mode == QLatin1String("album")) {
        const bool movedOn = mode == QLatin1String("song") ? m_queue->currentIndex() != m_entryAtStart
                                                           : m_queue->albumKey(m_queue->currentIndex()) != m_album;
        // Next time, play goes on with what comes after
        if (movedOn) m_player->seekTo(0);
        else if (m_queue->currentIndex() + 1 < m_queue->count()) m_queue->next();
    }
    m_mode.clear();
    m_remaining = -1;
    m_fading = false;
    // The volume comes back once the sound has stopped (the output still holds a moment of it)
    QTimer::singleShot(700, this, [this] { if (!active()) m_player->setFade(1); });
    emit changed();
    emit tick();
    emit stopped();
}
}
