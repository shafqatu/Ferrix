#pragma once
// One screen share: a worker thread with its own capture client grabs the
// window or screen at the rate the reader asked for and hands each picture to
// the PipeWire node. Capturing happens only while someone reads the stream,
// so the shell's "Sharing with …" light is on only then.
#include "grabber.h"

#include <QMutex>
#include <QObject>
#include <QRect>
#include <QThread>
#include <QWaitCondition>

#include <atomic>

namespace portal
{
class PwStream;

class ShareStream : public QObject
{
    Q_OBJECT

  public:
    /**
     * label: what the shell's light says ("Meetly"); description: the PipeWire
     * node's description. flags: GrabCursor for an embedded pointer.
     */
    ShareStream(GrabberFactory factory, const Target &target, int flags, const QString &label,
                const QString &description, QObject *parent = nullptr);
    ~ShareStream() override;

    /** Takes a first picture to learn the size, then makes the node: ready() or failed(). */
    void start();
    void stop();
    PwStream *stream() const { return m_stream; }
    QRect logical() const { return m_logical; }
    QSize pixels() const { return m_pixels; }

  signals:
    void ready(quint32 nodeId);
    void failed(const QString &why);
    /** After ready: the window closed, the screen went, or PipeWire stopped. */
    void ended(const QString &why);

  private:
    class Worker;
    void onFirstFrame(QSize pixels, QRect logical);

    GrabberFactory m_factory;
    Target m_target;
    int m_flags;
    QString m_label, m_description;
    PwStream *m_stream = nullptr;
    Worker *m_worker = nullptr;
    QRect m_logical;
    QSize m_pixels;
    bool m_ready = false;
};

class ShareStream::Worker : public QThread
{
    Q_OBJECT

  public:
    Worker(ShareStream *owner);
    void requestStop();
    void wake();

  signals:
    void firstFrame(QSize pixels, QRect logical);
    void firstFailed(const QString &why);
    void ended(const QString &why);

  protected:
    void run() override;

  private:
    bool sleepFor(int ms);   // false when asked to stop

    GrabberFactory m_factory;
    Target m_target;
    int m_flags;
    QString m_label;
    PwStream *m_stream;
    std::atomic<bool> m_stop{false};
    QMutex m_lock;
    QWaitCondition m_wake;
};
}
