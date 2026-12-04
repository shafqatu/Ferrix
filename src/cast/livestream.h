#pragma once
// A live picture (the screen or a window) as fragmented MP4, handed to every
// TV connection that asks for it. ffmpeg writes the start of the file (ftyp,
// moov) once and then a moof+mdat fragment per keyframe; a connection that
// joins late gets the start and then fragments from the next one on, and a
// connection that falls behind skips whole fragments rather than drifting
// further behind (each fragment starts with a keyframe, so it can).
#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QTcpSocket>

class PipeReader;

class LiveStream : public QObject
{
    Q_OBJECT

  public:
    /** Reads fragmented MP4 from this descriptor (taken). */
    explicit LiveStream(int fd, QObject *parent = nullptr);
    /** Or from a reader made elsewhere (a PipedProcess's output). */
    explicit LiveStream(PipeReader *reader, QObject *parent = nullptr);
    ~LiveStream() override;

    /** Takes the socket, whose response headers are already written. */
    void addClient(QTcpSocket *socket);
    int clients() const { return int(m_clients.size()); }
    bool isEnded() const { return m_ended; }
    qint64 bytesIn() const { return m_bytesIn; }
    int fragmentsSkipped() const { return m_skipped; }

  signals:
    void ended();
    /** The first fragment arrived: there's a picture to show. */
    void ready();

  private:
    void attach(PipeReader *reader);
    void feed(const QByteArray &data);
    void onBox(const QByteArray &type, const QByteArray &box);
    void broadcast(const QByteArray &fragment);

    PipeReader *m_reader = nullptr;
    QByteArray m_pending;     // bytes not yet a whole box
    QByteArray m_init;        // ftyp + moov
    QByteArray m_fragment;    // moof waiting for its mdat
    bool m_initDone = false;
    bool m_ended = false;
    bool m_readyEmitted = false;
    qint64 m_bytesIn = 0;
    int m_skipped = 0;
    struct Client
    {
        QPointer<QTcpSocket> socket;
        bool started = false;
    };
    QList<Client> m_clients;
};
