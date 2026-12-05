#pragma once
// A KDE Connect packet (protocol 8): one line of JSON,
//   {"id": <ms>, "type": "kdeconnect.<plugin>[.<what>]", "body": {…}[, "payloadSize": n,
//    "payloadTransferInfo": {"port": p}]}\n
// A payload (a file, a picture) comes over a second TLS connection to that
// port; the packet only says how big it is.
#include <QByteArray>
#include <QJsonObject>
#include <QString>

namespace phone
{
// The longest line taken from a phone: SMS lists come many to a packet, and a
// picture to send goes base64 in the body
constexpr qsizetype kMaxPacket = 32 * 1024 * 1024;
// An identity packet is small; anything bigger before TLS is refused
constexpr qsizetype kMaxIdentity = 8192;
constexpr int kProtocol = 8;
constexpr quint16 kUdpPort = 1716;
constexpr quint16 kMinTcpPort = 1716;
constexpr quint16 kMaxTcpPort = 1764;
constexpr quint16 kMinPayloadPort = 1739;
constexpr quint16 kMaxPayloadPort = 1764;

struct Packet
{
    QString type;
    QJsonObject body;
    qint64 payloadSize = 0;
    QJsonObject transfer;   // payloadTransferInfo

    Packet() = default;
    Packet(const QString &t, const QJsonObject &b = {}) : type(t), body(b) {}

    bool hasPayload() const { return payloadSize > 0 && transfer.contains(QLatin1String("port")); }
    QByteArray serialize() const;
    /** One line (with or without its \n). False for anything that isn't a packet. */
    static bool parse(const QByteArray &line, Packet *out);
};

/** A device id as protocol 8 allows: 32–38 of a-z A-Z 0-9 _ - */
bool validDeviceId(const QString &id);
/** A device name as phones show it: without "',;:.!?()[]<>, at most 32 characters. */
QString cleanName(QString name);
}
