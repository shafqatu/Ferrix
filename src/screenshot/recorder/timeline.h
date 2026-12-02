#pragma once
// The recording's own clock, shared by the frame thread and the sound
// thread: microseconds since the recording began, with pauses cut out, so
// the picture and the sound stamp their blocks on the same timeline.
#include <QMutex>
#include <QMutexLocker>
#include <chrono>

namespace rec {

class Timeline
{
public:
    void start()
    {
        QMutexLocker lock(&m_mutex);
        m_start = now();
        m_pausedTotal = 0;
        m_pausedAt = -1;
    }
    // Recording time now; while paused, the moment the pause began.
    qint64 nowUs() const
    {
        QMutexLocker lock(&m_mutex);
        const qint64 t = m_pausedAt >= 0 ? m_pausedAt : now();
        return t - m_start - m_pausedTotal;
    }
    bool paused() const
    {
        QMutexLocker lock(&m_mutex);
        return m_pausedAt >= 0;
    }
    void pause()
    {
        QMutexLocker lock(&m_mutex);
        if (m_pausedAt < 0) m_pausedAt = now();
    }
    void resume()
    {
        QMutexLocker lock(&m_mutex);
        if (m_pausedAt < 0) return;
        m_pausedTotal += now() - m_pausedAt;
        m_pausedAt = -1;
    }

private:
    static qint64 now()
    {
        using namespace std::chrono;
        return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
    }
    mutable QMutex m_mutex;
    qint64 m_start = 0;
    qint64 m_pausedTotal = 0;
    qint64 m_pausedAt = -1;
};

}
