#pragma once
// The ffmpeg process that encodes a recording, and the thread that feeds it.
//
// Frames and sound blocks arrive from other threads and are written to
// ffmpeg's stdin as a live Matroska stream (mkvstream.h). Sound is never
// dropped; a frame that hasn't been written yet when the next one arrives is
// replaced by it. So when the machine can't keep up, the recording loses
// frames (ffmpeg repeats the last one) instead of falling behind the sound.
#include "mkvstream.h"

#include <QImage>
#include <QMutex>
#include <QObject>
#include <QProcess>
#include <QWaitCondition>
#include <QTimer>
#include <atomic>
#include <deque>
#include <thread>

namespace rec {

class Encoder : public QObject
{
    Q_OBJECT

public:
    explicit Encoder(QObject *parent = nullptr);
    ~Encoder() override;

    // Starts `program args` with the stream on its stdin and queues the
    // stream's header. False (and errorText()) when it couldn't start.
    bool start(const QString &program, const QStringList &args, QSize size, int fps,
               const QList<mkv::AudioTrack> &audio);

    // Any thread. Timestamps in ms on the recording's timeline.
    void pushVideo(const QImage &frame, qint64 timestampMs);
    void pushAudio(int track, qint64 timestampMs, const QByteArray &pcm);

    // Ends the stream: what's queued is written, then the pipe closes and
    // ffmpeg finishes the file; finished() follows.
    void finish();
    // Stops at once; the file is left as it is.
    void abort();
    // After finish(), when there's no event loop to wait in (the app is quitting).
    void waitForExit(int ms);

    QSize size() const { return m_size; }
    int framesWritten() const { return m_written.load(); }
    int framesDropped() const { return m_dropped.load(); }
    QString errorText() const;
    bool running() const { return m_process.state() != QProcess::NotRunning; }

signals:
    void finished(bool ok, const QString &error);

private:
    struct AudioBlock { int track; qint64 ts; QByteArray pcm; };
    void writerLoop();
    bool writeAll(const char *data, qint64 size);
    bool writeFrame(const QImage &frame, qint64 ts);

    QProcess m_process;
    QSize m_size;
    int m_fd = -1;                 // write end of ffmpeg's stdin
    std::thread m_writer;
    mutable QMutex m_mutex;
    QWaitCondition m_wake;
    QByteArray m_header;
    std::deque<AudioBlock> m_audio;
    QImage m_frame;                // the next frame to write, if any
    qint64 m_frameTs = 0;
    qint64 m_lastFrameTs = -1;     // each track's stamps must go forward
    bool m_finishing = false;
    std::atomic<bool> m_abort{false};
    std::atomic<bool> m_broken{false};
    std::atomic<int> m_written{0}, m_dropped{0};
    QByteArray m_stderr;
    QTimer m_killTimer;
    bool m_reported = false;
};

}
