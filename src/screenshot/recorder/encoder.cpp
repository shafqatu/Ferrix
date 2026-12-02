#include "encoder.h"

#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <unistd.h>

namespace rec {
namespace {
// Sound waiting longer than this (ffmpeg stuck) is let go rather than kept in memory.
constexpr size_t kMaxQueuedAudio = 3000;   // 20 ms blocks per track: ~30 s
}

Encoder::Encoder(QObject *parent)
    : QObject(parent)
{
    m_process.setProcessChannelMode(QProcess::SeparateChannels);
    m_process.setStandardOutputFile(QProcess::nullDevice());
    connect(&m_process, &QProcess::readyReadStandardError, this, [this] {
        QMutexLocker lock(&m_mutex);
        m_stderr += m_process.readAllStandardError();
        if (m_stderr.size() > 4096) m_stderr = m_stderr.right(4096);
    });
    connect(&m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        m_killTimer.stop();
        // ffmpeg is gone: wake the writer if it still waits on the pipe.
        m_broken = true;
        m_wake.wakeAll();
        if (m_writer.joinable()) m_writer.join();
        if (m_reported) return;
        m_reported = true;
        const bool ok = status == QProcess::NormalExit && code == 0 && !m_abort;
        emit finished(ok, ok ? QString() : errorText());
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart || m_reported) return;
        m_reported = true;
        emit finished(false, tr("ffmpeg could not be started (%1).").arg(m_process.errorString()));
    });
    m_killTimer.setSingleShot(true);
    connect(&m_killTimer, &QTimer::timeout, this, [this] {
        if (m_process.state() == QProcess::NotRunning) return;
        m_process.terminate();
        if (!m_process.waitForFinished(3000)) m_process.kill();
    });
}

Encoder::~Encoder()
{
    m_abort = true;
    m_wake.wakeAll();
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(2000);
    }
    if (m_writer.joinable()) m_writer.join();
    if (m_fd >= 0) ::close(m_fd);
}

bool Encoder::start(const QString &program, const QStringList &args, QSize size, int fps,
                    const QList<mkv::AudioTrack> &audio)
{
    int fds[2];
    if (::pipe2(fds, O_CLOEXEC) != 0) {
        m_stderr = QByteArray("pipe: ") + strerror(errno);
        return false;
    }
    // A bigger pipe means fewer wake-ups per frame (a frame is megabytes).
    ::fcntl(fds[1], F_SETPIPE_SZ, 1 << 20);
    const int readEnd = fds[0];
    // QProcess gives the child an empty stdin; the pipe's read end replaces
    // it just before ffmpeg starts (dup2 drops close-on-exec on the copy).
    m_process.setStandardInputFile(QProcess::nullDevice());
    m_process.setChildProcessModifier([readEnd] { ::dup2(readEnd, 0); });
    m_reported = true;   // a failure to start is answered here, not through finished()
    m_process.start(program, args);
    ::close(readEnd);
    if (!m_process.waitForStarted(5000)) {
        ::close(fds[1]);
        m_stderr = m_process.errorString().toUtf8();
        return false;
    }
    m_reported = false;
    m_fd = fds[1];
    ::fcntl(m_fd, F_SETFL, ::fcntl(m_fd, F_GETFL) | O_NONBLOCK);
    m_size = size;
    m_header = mkv::header(size.width(), size.height(), fps, audio);
    m_writer = std::thread([this] { writerLoop(); });
    return true;
}

void Encoder::pushVideo(const QImage &frame, qint64 timestampMs)
{
    QMutexLocker lock(&m_mutex);
    if (m_finishing) return;
    if (!m_frame.isNull()) m_dropped++;
    m_frame = frame;
    m_frameTs = timestampMs;
    m_wake.wakeAll();
}

void Encoder::pushAudio(int track, qint64 timestampMs, const QByteArray &pcm)
{
    QMutexLocker lock(&m_mutex);
    if (m_broken) return;
    if (m_audio.size() >= kMaxQueuedAudio) m_audio.pop_front();
    m_audio.push_back({track, timestampMs, pcm});
    m_wake.wakeAll();
}

void Encoder::finish()
{
    {
        QMutexLocker lock(&m_mutex);
        if (m_finishing) return;
        m_finishing = true;
        m_wake.wakeAll();
    }
    // ffmpeg ends by itself once the pipe closes; a long wait means it hangs.
    m_killTimer.start(60000);
}

void Encoder::waitForExit(int ms)
{
    // The writer closes the pipe once the queue is out; then ffmpeg ends.
    if (m_writer.joinable()) m_writer.join();
    if (m_process.state() != QProcess::NotRunning && !m_process.waitForFinished(ms)) m_process.kill();
}

void Encoder::abort()
{
    m_abort = true;
    m_wake.wakeAll();
    if (m_process.state() != QProcess::NotRunning) m_process.kill();
}

QString Encoder::errorText() const
{
    QMutexLocker lock(&m_mutex);
    const QStringList lines = QString::fromUtf8(m_stderr).trimmed().split('\n', Qt::SkipEmptyParts);
    return lines.isEmpty() ? QString() : lines.mid(qMax(0, lines.size() - 3)).join('\n');
}

void Encoder::writerLoop()
{
    // A write to a pipe whose reader died raises SIGPIPE in the writing
    // thread; blocked here, write() returns EPIPE instead of killing the app.
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &set, nullptr);

    QByteArray header;
    {
        QMutexLocker lock(&m_mutex);
        header = m_header;
    }
    bool ok = writeAll(header.constData(), header.size());
    while (ok) {
        AudioBlock block{0, 0, {}};
        QImage frame;
        qint64 frameTs = 0;
        {
            QMutexLocker lock(&m_mutex);
            while (!m_abort && !m_broken && m_audio.empty() && m_frame.isNull() && !m_finishing)
                m_wake.wait(&m_mutex);
            if (m_abort || m_broken) break;
            // Sound first: it is small, and it must not wait behind frames.
            if (!m_audio.empty()) {
                block = std::move(m_audio.front());
                m_audio.pop_front();
            } else if (!m_frame.isNull()) {
                frame = m_frame;
                frameTs = m_frameTs;
                m_frame = QImage();
            } else {
                break;   // finishing and nothing left
            }
        }
        if (!block.pcm.isEmpty()) {
            const QByteArray prefix = mkv::blockPrefix(block.track, block.ts, block.pcm.size());
            ok = writeAll(prefix.constData(), prefix.size()) && writeAll(block.pcm.constData(), block.pcm.size());
        } else if (!frame.isNull()) {
            ok = writeFrame(frame, frameTs);
        }
    }
    ::close(m_fd);
    m_fd = -1;
}

bool Encoder::writeFrame(const QImage &frame, qint64 ts)
{
    if (frame.size() != m_size || frame.depth() != 32) return true;   // the frame thread fits frames first
    if (ts <= m_lastFrameTs) ts = m_lastFrameTs + 1;
    m_lastFrameTs = ts;
    const qint64 row = qint64(m_size.width()) * 4;
    const qint64 total = row * m_size.height();
    const QByteArray prefix = mkv::blockPrefix(1, ts, total);
    if (!writeAll(prefix.constData(), prefix.size())) return false;
    if (frame.bytesPerLine() == row) {
        if (!writeAll(reinterpret_cast<const char *>(frame.constBits()), total)) return false;
    } else {
        for (int y = 0; y < m_size.height(); ++y)
            if (!writeAll(reinterpret_cast<const char *>(frame.constScanLine(y)), row)) return false;
    }
    m_written++;
    return true;
}

bool Encoder::writeAll(const char *data, qint64 size)
{
    while (size > 0) {
        if (m_abort || m_broken) return false;
        const ssize_t n = ::write(m_fd, data, size_t(size));
        if (n > 0) {
            data += n;
            size -= n;
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && errno == EAGAIN) {
            // ffmpeg is busy; look again now and then so abort() is heard.
            pollfd p{m_fd, POLLOUT, 0};
            ::poll(&p, 1, 200);
            continue;
        }
        m_broken = true;   // EPIPE: ffmpeg is gone
        return false;
    }
    return true;
}

}
