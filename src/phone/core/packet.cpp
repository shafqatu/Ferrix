#include "packet.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QRegularExpression>

namespace phone
{
QByteArray Packet::serialize() const
{
    QJsonObject o{{"id", QDateTime::currentMSecsSinceEpoch()}, {"type", type}, {"body", body}};
    if (payloadSize > 0) {
        o.insert(QStringLiteral("payloadSize"), payloadSize);
        o.insert(QStringLiteral("payloadTransferInfo"), transfer);
    }
    QByteArray out = QJsonDocument(o).toJson(QJsonDocument::Compact);
    out.append('\n');
    return out;
}

bool Packet::parse(const QByteArray &line, Packet *out)
{
    if (line.size() > kMaxPacket) return false;
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(line.trimmed(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return false;
    const QJsonObject o = doc.object();
    const QString type = o.value(QLatin1String("type")).toString();
    if (type.isEmpty() || type.size() > 128) return false;
    out->type = type;
    out->body = o.value(QLatin1String("body")).toObject();
    out->payloadSize = o.value(QLatin1String("payloadSize")).toInteger();
    out->transfer = o.value(QLatin1String("payloadTransferInfo")).toObject();
    if (out->payloadSize < 0) out->payloadSize = 0;
    return true;
}

bool validDeviceId(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^[a-zA-Z0-9_-]{32,38}$"));
    return re.match(id).hasMatch();
}

QString cleanName(QString name)
{
    static const QRegularExpression bad(QStringLiteral("[\"',;:.!?()\\[\\]<>\\x00-\\x1f\\x7f]"));
    return name.remove(bad).trimmed().left(32);
}
}
