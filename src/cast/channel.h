#pragma once
// One CASTV2 link to a Google Cast device: TLS on port 8009, each message a
// 4-byte big-endian length and a CastMessage (protobuf, see pb.h), at most
// 64 KiB. First the device proves it is genuine (deviceauth.h), then we
// CONNECT to the platform ("receiver-0") and keep the link alive with PINGs.
//
// Messages are JSON on named namespaces; a request carries a requestId and
// the device's answer echoes it, so request() calls back with the answer.
#include "deviceauth.h"

#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QJsonObject>
#include <QObject>
#include <QSslSocket>
#include <QTimer>

#include <functional>

namespace castns
{
inline const QString Connection = QStringLiteral("urn:x-cast:com.google.cast.tp.connection");
inline const QString Heartbeat = QStringLiteral("urn:x-cast:com.google.cast.tp.heartbeat");
inline const QString DeviceAuth = QStringLiteral("urn:x-cast:com.google.cast.tp.deviceauth");
inline const QString Receiver = QStringLiteral("urn:x-cast:com.google.cast.receiver");
inline const QString Media = QStringLiteral("urn:x-cast:com.google.cast.media");
}

class CastChannel : public QObject
{
    Q_OBJECT

  public:
    enum State { Idle, Connecting, Proving, Open, Closed };
    using Reply = std::function<void(const QJsonObject &answer)>;   // empty object: no answer in time

    explicit CastChannel(QObject *parent = nullptr);
    ~CastChannel() override;

    void open(const QHostAddress &address, quint16 port);
    void close();
    State state() const { return m_state; }
    /** Where this computer is, as the device sees it (the address the TV fetches from). */
    QHostAddress localAddress() const;
    QHostAddress peerAddress() const { return m_address; }
    const deviceauth::Result &proof() const { return m_proof; }
    QString senderId() const { return m_senderId; }

    /** CONNECT a virtual connection to an app on the device (its transportId), once. */
    void connectTo(const QString &destination);
    /** A message without an answer to wait for. */
    void send(const QString &destination, const QString &ns, QJsonObject message);
    /** A request: its requestId is filled in; reply is called with the answer, or {} after timeoutMs. */
    void request(const QString &destination, const QString &ns, QJsonObject message, Reply reply, int timeoutMs = 10000);

  signals:
    /** Genuine or not, the link is usable now (open() → this or closed()). */
    void opened();
    /** Any JSON message from the device that wasn't an answer we waited for. */
    void message(const QString &source, const QString &ns, const QJsonObject &body);
    void closed(const QString &why);

  private:
    void onEncrypted();
    void onReadyRead();
    void onFrame(const QByteArray &frame);
    void writeFrame(const QString &source, const QString &destination, const QString &ns, const QByteArray &payload, bool binary);
    void fail(const QString &why);
    void finishProof(const deviceauth::Result &r);

    QSslSocket m_socket;
    QHostAddress m_address;
    State m_state = Idle;
    QByteArray m_buffer;
    QByteArray m_nonce, m_peerCert;
    deviceauth::Result m_proof;
    QString m_senderId;
    qint64 m_nextRequest = 1;
    struct Waiting
    {
        Reply reply;
        QTimer *timer = nullptr;
    };
    QHash<qint64, Waiting> m_waiting;
    QStringList m_connected;
    QTimer m_ping, m_silence, m_proofTimer;
};
