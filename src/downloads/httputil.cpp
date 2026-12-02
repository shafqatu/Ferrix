#include "httputil.h"

#include <QDateTime>
#include <QFileInfo>
#include <QObject>
#include <QRegularExpression>
#include <QStringList>

namespace dl
{
QString nameFromDisposition(const QByteArray &header)
{
    if (header.isEmpty()) return {};
    const QString h = QString::fromLatin1(header);
    // filename*=UTF-8''na%C3%AFve.txt (RFC 6266 / 8187)
    static const QRegularExpression ext(QStringLiteral("filename\\*\\s*=\\s*([^']*)'[^']*'([^;]+)"), QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatch m = ext.match(h);
    if (m.hasMatch()) {
        const QByteArray raw = QByteArray::fromPercentEncoding(m.captured(2).trimmed().toLatin1());
        const QString charset = m.captured(1).trimmed().toLower();
        const QString name = charset == QLatin1String("utf-8") ? QString::fromUtf8(raw) : QString::fromLatin1(raw);
        if (!name.isEmpty()) return name;
    }
    static const QRegularExpression quoted(QStringLiteral("filename\\s*=\\s*\"((?:[^\"\\\\]|\\\\.)*)\""), QRegularExpression::CaseInsensitiveOption);
    m = quoted.match(h);
    if (m.hasMatch()) return QString::fromUtf8(header.mid(m.capturedStart(1), m.capturedLength(1))).replace(QStringLiteral("\\\""), QStringLiteral("\""));
    static const QRegularExpression plain(QStringLiteral("filename\\s*=\\s*([^;]+)"), QRegularExpression::CaseInsensitiveOption);
    m = plain.match(h);
    if (m.hasMatch()) return QString::fromUtf8(header.mid(m.capturedStart(1), m.capturedLength(1))).trimmed();
    return {};
}

QString nameFromUrl(const QUrl &url)
{
    const QString path = url.path(QUrl::FullyDecoded);
    const int slash = path.lastIndexOf(u'/');
    return slash >= 0 ? path.mid(slash + 1) : path;
}

QString safeName(const QString &name)
{
    QString n = name;
    // Only the last part of anything path-like, and nothing that hides or climbs
    n.replace(u'\\', u'/');
    n = n.mid(n.lastIndexOf(u'/') + 1);
    n.remove(QChar(0));
    for (QChar &c : n)
        if (c.unicode() < 0x20 || c == u'\x7f') c = u'_';
    n = n.trimmed();
    while (n.startsWith(u'.')) n.remove(0, 1);
    if (n.isEmpty() || n == QLatin1String("..")) n = QStringLiteral("download");
    // 255 bytes is the most a Linux file name holds
    while (n.toUtf8().size() > 240) {
        const int dot = n.lastIndexOf(u'.');
        if (dot > 0 && n.size() - dot <= 12) n.remove(dot - 1, 1);
        else n.chop(1);
    }
    return n;
}

QString uniquePath(const QString &folder, const QString &name)
{
    QString path = folder + u'/' + name;
    if (!QFileInfo::exists(path)) return path;
    QString stem = name, ext;
    // "photos.tar.gz" → "photos (2).tar.gz"
    static const QRegularExpression twoPart(QStringLiteral("(\\.tar\\.[a-z0-9]{1,4}|\\.[A-Za-z0-9]{1,8})$"));
    const QRegularExpressionMatch m = twoPart.match(name);
    if (m.hasMatch() && m.capturedStart() > 0) {
        stem = name.left(m.capturedStart());
        ext = m.captured(1);
    }
    for (int i = 2; i < 10000; ++i) {
        path = folder + u'/' + stem + QStringLiteral(" (%1)").arg(i) + ext;
        if (!QFileInfo::exists(path)) return path;
    }
    return folder + u'/' + stem + QStringLiteral(" (%1)").arg(QDateTime::currentMSecsSinceEpoch()) + ext;
}

bool parseContentRange(const QByteArray &header, qint64 &first, qint64 &last, qint64 &total)
{
    static const QRegularExpression re(QStringLiteral("^\\s*bytes\\s+(\\d+)-(\\d+)/(\\d+|\\*)\\s*$"), QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = re.match(QString::fromLatin1(header));
    if (!m.hasMatch()) return false;
    bool ok1 = false, ok2 = false;
    first = m.captured(1).toLongLong(&ok1);
    last = m.captured(2).toLongLong(&ok2);
    total = m.captured(3) == QLatin1String("*") ? -1 : m.captured(3).toLongLong();
    return ok1 && ok2 && last >= first;
}

QString normalizeChecksum(const QString &text, QString *algo)
{
    QString t = text.trimmed();
    QString a;
    static const QRegularExpression prefixed(QStringLiteral("^(sha-?256|sha-?512)\\s*[:=]?\\s*([0-9A-Fa-f]+)$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression bsd(QStringLiteral("^(SHA-?256|SHA-?512)\\s*\\([^)]*\\)\\s*=\\s*([0-9A-Fa-f]+)$"), QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatch m = prefixed.match(t);
    if (!m.hasMatch()) m = bsd.match(t);
    QString hex;
    if (m.hasMatch()) {
        a = m.captured(1).toLower().remove(u'-');
        hex = m.captured(2);
    } else {
        // "<hex>  name" or a bare hex value
        static const QRegularExpression bare(QStringLiteral("^([0-9A-Fa-f]{64}|[0-9A-Fa-f]{128})(\\s.*)?$"));
        m = bare.match(t);
        if (!m.hasMatch()) return {};
        hex = m.captured(1);
    }
    hex = hex.toLower();
    const QString fromLength = hex.size() == 64 ? QStringLiteral("sha256") : hex.size() == 128 ? QStringLiteral("sha512") : QString();
    if (fromLength.isEmpty() || (!a.isEmpty() && a != fromLength)) return {};
    if (algo) *algo = fromLength;
    return hex;
}

QString checksumFor(const QByteArray &text, const QString &fileName, QString *algo)
{
    const QStringList lines = QString::fromUtf8(text).split(u'\n');
    QString only;
    QString onlyAlgo;
    int hexLines = 0;
    static const QRegularExpression gnu(QStringLiteral("^([0-9A-Fa-f]{64}|[0-9A-Fa-f]{128})\\s+[ *]?(.+)$"));
    static const QRegularExpression bsd(QStringLiteral("^(SHA-?256|SHA-?512)\\s*\\((.+)\\)\\s*=\\s*([0-9A-Fa-f]+)$"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression bare(QStringLiteral("^([0-9A-Fa-f]{64}|[0-9A-Fa-f]{128})$"));
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(u'#')) continue;
        QRegularExpressionMatch m = gnu.match(line);
        if (m.hasMatch()) {
            ++hexLines;
            QString name = m.captured(2).trimmed();
            if (name.startsWith(QLatin1String("./"))) name = name.mid(2);
            if (name == fileName || name.endsWith(u'/' + fileName)) return normalizeChecksum(m.captured(1), algo);
            continue;
        }
        m = bsd.match(line);
        if (m.hasMatch()) {
            ++hexLines;
            QString name = m.captured(2).trimmed();
            if (name == fileName || name.endsWith(u'/' + fileName)) return normalizeChecksum(m.captured(3), algo);
            continue;
        }
        m = bare.match(line);
        if (m.hasMatch()) {
            ++hexLines;
            only = normalizeChecksum(m.captured(1), &onlyAlgo);
        }
    }
    // name.sha256 holding just the value
    if (hexLines == 1 && !only.isEmpty()) {
        if (algo) *algo = onlyAlgo;
        return only;
    }
    return {};
}

QString kindOf(const QString &name, const QString &mime)
{
    const QString n = name.toLower();
    auto ends = [&](std::initializer_list<const char *> exts) {
        for (const char *e : exts)
            if (n.endsWith(QLatin1String(e))) return true;
        return false;
    };
    if (ends({".iso", ".img", ".raw", ".raw.xz", ".img.xz", ".qcow2", ".vdi", ".vmdk", ".dmg"})) return QStringLiteral("disk");
    if (ends({".mp4", ".mkv", ".webm", ".mov", ".avi", ".m4v"}) || mime.startsWith(QLatin1String("video/"))) return QStringLiteral("video");
    if (ends({".mp3", ".flac", ".ogg", ".opus", ".wav", ".m4a", ".aac"}) || mime.startsWith(QLatin1String("audio/"))) return QStringLiteral("audio");
    if (ends({".png", ".jpg", ".jpeg", ".gif", ".webp", ".svg", ".tif", ".tiff", ".heic", ".avif"}) || mime.startsWith(QLatin1String("image/"))) return QStringLiteral("image");
    if (ends({".pdf"}) || mime == QLatin1String("application/pdf")) return QStringLiteral("pdf");
    if (ends({".ttf", ".otf", ".woff", ".woff2"}) || n.contains(QLatin1String("font"))) return QStringLiteral("font");
    if (ends({".deb", ".rpm", ".appimage", ".flatpak", ".flatpakref", ".exe", ".msi", ".sh", ".run", ".bin"})) return QStringLiteral("program");
    if (ends({".zip", ".tar", ".gz", ".tgz", ".xz", ".bz2", ".zst", ".7z", ".rar"})) return QStringLiteral("archive");
    if (ends({".txt", ".md", ".doc", ".docx", ".odt", ".rtf", ".csv", ".xlsx", ".ods", ".pptx", ".odp", ".epub"})) return QStringLiteral("doc");
    return QStringLiteral("other");
}

QString size(qint64 bytes)
{
    if (bytes < 0) return QObject::tr("size not given");
    if (bytes < 1000) return QObject::tr("%1 bytes").arg(bytes);
    const char *units[] = {"KB", "MB", "GB", "TB"};
    double v = bytes;
    int u = -1;
    while (v >= 1000 && u < 3) { v /= 1000; ++u; }
    const int decimals = v < 10 ? 1 : 0;
    return QStringLiteral("%1 %2").arg(QString::number(v, 'f', decimals), QLatin1String(units[u]));
}

QString speed(double bps)
{
    if (bps < 1) return QStringLiteral("0 KB/s");
    if (bps < 1000 * 1000) return QStringLiteral("%1 KB/s").arg(qRound(bps / 1000));
    return QStringLiteral("%1 MB/s").arg(QString::number(bps / 1e6, 'f', bps < 100e6 ? 1 : 0));
}

QString duration(qint64 s)
{
    if (s < 0) return {};
    if (s < 60) return QObject::tr("%1 s").arg(s);
    if (s < 600) return s % 60 ? QObject::tr("%1 min %2 s").arg(s / 60).arg(s % 60) : QObject::tr("%1 min").arg(s / 60);
    if (s < 3600) return QObject::tr("%1 min").arg((s + 30) / 60);
    const qint64 m = (s + 30) / 60;
    return m % 60 ? QObject::tr("%1 h %2 min").arg(m / 60).arg(m % 60) : QObject::tr("%1 h").arg(m / 60);
}
}
