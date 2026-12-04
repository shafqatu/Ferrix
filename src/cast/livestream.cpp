#include "livestream.h"

#include "pipereader.h"

#include <QtEndian>

namespace
{
// A connection more than this behind skips the next fragment
constexpr qint64 kBehind = 3 * 1024 * 1024;
// No sane fragment is larger; anything bigger means the stream is broken
constexpr qint64 kMaxBox = 64 * 1024 * 1024;
}

LiveStream::LiveStream(int fd, QObject *parent)
    : QObject(parent)
{
    attach(new PipeReader(fd, this));
}

LiveStream::LiveStream(PipeReader *reader, QObject *parent)
    : QObject(parent)
{
    attach(reader);
}

LiveStream::~LiveStream()
{
    for (const Client &c : std::as_const(m_clients))
        if (c.socket) c.socket->deleteLater();
}

void LiveStream::attach(PipeReader *reader)
{
    m_reader = reader;
    m_reader->onData = [this](const QByteArray &d) { feed(d); };
    connect(m_reader, &PipeReader::finished, this, [this] {
        m_ended = true;
        for (const Client &c : std::as_const(m_clients))
            if (c.socket) c.socket->disconnectFromHost();
        emit ended();
    });
}

void LiveStream::addClient(QTcpSocket *socket)
{
    socket->setParent(this);
    connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    if (m_ended) {
        socket->disconnectFromHost();
        return;
    }
    Client c{socket, false};
    // Joins at the next fragment; the start of the file goes first
    if (m_initDone) {
        socket->write(m_init);
        c.started = true;
    }
    m_clients.append(c);
}

void LiveStream::feed(const QByteArray &data)
{
    m_bytesIn += data.size();
    m_pending += data;
    while (m_pending.size() >= 8) {
        quint64 size = qFromBigEndian<quint32>(m_pending.constData());
        const QByteArray type = m_pending.mid(4, 4);
        qsizetype header = 8;
        if (size == 1) {   // 64-bit size follows
            if (m_pending.size() < 16) return;
            size = qFromBigEndian<quint64>(m_pending.constData() + 8);
            header = 16;
        }
        if (size < quint64(header) || size > quint64(kMaxBox)) {
            qWarning("cast: the live picture isn't MP4 any more (box %s, %llu bytes); stopping it", type.constData(),
                     static_cast<unsigned long long>(size));
            m_reader->pause();
            m_ended = true;
            emit ended();
            return;
        }
        if (quint64(m_pending.size()) < size) return;
        const QByteArray box = m_pending.left(qsizetype(size));
        m_pending.remove(0, qsizetype(size));
        onBox(type, box);
    }
}

void LiveStream::onBox(const QByteArray &type, const QByteArray &box)
{
    if (type == "ftyp" || type == "moov") {
        if (!m_initDone) m_init += box;
        return;
    }
    if (type == "moof") {
        if (!m_initDone && !m_init.isEmpty()) {
            m_initDone = true;
            for (Client &c : m_clients)
                if (c.socket && !c.started) {
                    c.socket->write(m_init);
                    c.started = true;
                }
        }
        m_fragment = box;
        return;
    }
    if (type == "mdat" && !m_fragment.isEmpty()) {
        m_fragment += box;
        broadcast(m_fragment);
        m_fragment.clear();
        if (!m_readyEmitted) {
            m_readyEmitted = true;
            emit ready();
        }
    }
    // styp, sidx, free, mfra: nothing a progressive reader needs
}

void LiveStream::broadcast(const QByteArray &fragment)
{
    for (qsizetype i = m_clients.size() - 1; i >= 0; --i) {
        Client &c = m_clients[i];
        if (!c.socket || c.socket->state() != QAbstractSocket::ConnectedState) {
            m_clients.removeAt(i);
            continue;
        }
        if (!c.started) continue;
        if (c.socket->bytesToWrite() > kBehind) {
            ++m_skipped;
            continue;
        }
        c.socket->write(fragment);
    }
}
