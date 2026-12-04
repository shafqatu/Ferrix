#pragma once
// LocalSend's protocol, version 2 (the spec at github.com/localsend/protocol,
// 2.2 as of August 2026): the parts Nearby Share speaks.
//
//   finding each other   UDP multicast 224.0.0.167:53317, a JSON "announcement";
//                        an answer by POST /api/localsend/v2/register (or multicast)
//   sending              POST /api/localsend/v2/prepare-upload[?pin=]  → sessionId and a token per file
//                        POST /api/localsend/v2/upload?sessionId=&fileId=&token=   the file's bytes
//                        POST /api/localsend/v2/cancel?sessionId=
//
// Everything goes over HTTPS with each device's own self-signed certificate;
// Nearby Share never speaks the protocol's plain-HTTP mode.
#include <QHostAddress>
#include <QJsonObject>
#include <QString>

namespace localsend
{
constexpr quint16 kPort = 53317;
inline const char *kGroup = "224.0.0.167";
inline const char *kVersion = "2.2";
inline const char *kApi = "/api/localsend/v2/";

/** What a device says about itself (announcement, register, prepare-upload's "info"). */
struct DeviceInfo
{
    QString alias;              // "Sam’s phone"
    QString version;            // protocol version, "2.2" (LocalSend 1.18+) or "2.1"
    QString deviceModel;        // "iPhone", "Samsung", "Windows", "Linux"… (may be empty)
    QString deviceType;         // mobile | desktop | web | headless | server
    QString fingerprint;        // SHA-256 of its certificate (HTTPS)
    quint16 port = kPort;
    QString protocol = QStringLiteral("https");
    bool download = false;      // it serves its own files for download (we never do)
    bool announce = false;      // multicast only: true = "answer me", false = an answer

    QJsonObject toJson(bool multicast) const;
    static DeviceInfo fromJson(const QJsonObject &o);
    bool valid() const { return !alias.isEmpty() && !fingerprint.isEmpty() && fingerprint.size() <= 128; }
};

/** One file offered in prepare-upload. */
struct FileOffer
{
    QString id, fileName, fileType, sha256, preview;
    qint64 size = 0;
    QString modified;           // metadata.modified, ISO 8601, may be empty

    QJsonObject toJson() const;
    static FileOffer fromJson(const QJsonObject &o);
    /** A text message: LocalSend sends text as one text/plain "file" whose words are in preview. */
    bool isMessage() const { return !preview.isEmpty() && fileType.startsWith(QLatin1String("text/plain")); }
};

/** A device type as people say it, for cards: "phone", "computer"… */
QString kindWord(const QString &deviceType, const QString &deviceModel);
/** A platform word from the model LocalSend sends: Android, iOS, Windows, macOS, Linux, or "". */
QString platformOf(const QString &deviceType, const QString &deviceModel);
}
