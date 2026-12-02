#pragma once
// A PipeWire video source for one screen share: a node other programs can
// read, with SHM (memfd) buffers in BGRx or BGRA at the shared window's or
// screen's size. The node drives itself: each submitted frame starts a cycle,
// so the rate is whatever the capture thread manages, up to the rate the
// reader asked for.
//
// PipeWire runs on its own thread (one connection for the whole program,
// PwCore); the stream's callbacks run there. submit() may be called from any
// thread; the signals arrive in the thread that owns the PwStream.
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QSize>

#include <atomic>
#include <cstdint>

struct pw_stream;
struct pw_buffer;
struct pw_thread_loop;
struct pw_context;
struct pw_core;
struct spa_pod;
struct spa_hook;

namespace portal
{
class PwCore;

class PwStream : public QObject
{
    Q_OBJECT

  public:
    explicit PwStream(QObject *parent = nullptr);
    ~PwStream() override;

    /**
     * Makes the node, offering frames of this size (pixels) at up to maxFps.
     * ready() follows once PipeWire has given it a number, or failed().
     * Safe from any thread.
     */
    bool start(const QString &name, const QString &description, QSize size, int maxFps, QString *error = nullptr);
    void stop();

    quint32 nodeId() const { return m_nodeId.load(); }
    /** A reader is connected and takes frames. */
    bool streaming() const { return m_streaming.load(); }
    /** The rate the reader settled on (frames per second). */
    int frameRate() const { return m_fps.load(); }
    /** Frames sent so far (tests). */
    quint64 framesSent() const { return m_sent.load(); }
    /** The size agreed with the reader (pixels), invalid before. */
    QSize negotiatedSize() const;

    /**
     * The next picture (ARGB32, premultiplied or not). A new size is offered
     * to the reader; until it agrees the picture is fitted into the old size.
     */
    void submit(const QImage &frame);

  signals:
    void ready(quint32 nodeId);
    void failed(const QString &error);
    void streamingChanged(bool on);

  private:
    struct Callbacks;
    void onState(int oldState, int state, const char *error);
    void onParam(uint32_t id, const spa_pod *param);
    void onAddBuffer(pw_buffer *buffer);
    void onRemoveBuffer(pw_buffer *buffer);
    void onProcess();
    void offerFormats(QSize size);   // with the loop locked

    PwCore *m_pw = nullptr;
    pw_stream *m_stream = nullptr;
    spa_hook *m_listener = nullptr;
    int m_maxFps = 60;
    QSize m_offered;                 // what EnumFormat names now (loop locked)
    qint64 m_offeredAt = 0;
    QSize m_size;                    // agreed (loop thread; read under m_frameLock)
    uint32_t m_format = 0;
    uint64_t m_seq = 0;
    bool m_readySent = false;
    std::atomic<quint32> m_nodeId;
    std::atomic<bool> m_streaming{false};
    std::atomic<int> m_fps{30};
    std::atomic<quint64> m_sent{0};
    mutable QMutex m_frameLock;
    QImage m_frame;
    bool m_fresh = false;
};

/** The program's one connection to PipeWire, on its own thread. */
class PwCore
{
  public:
    /** Connects the first time; nullptr (and why) when PipeWire can't be reached. */
    static PwCore *get(QString *error = nullptr);
    ::pw_thread_loop *loop = nullptr;
    ::pw_context *context = nullptr;
    ::pw_core *core = nullptr;
    std::atomic<bool> broken{false};
    std::atomic<int> streams{0};

  private:
    bool connect(QString *error);
    void disconnect();
    spa_hook *m_listener = nullptr;
};
}
