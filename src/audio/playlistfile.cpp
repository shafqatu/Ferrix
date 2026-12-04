#include "playlistfile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringDecoder>
#include <QUrl>

namespace Audio::PlaylistFile
{
namespace
{
constexpr qint64 kMaxSize = 8 << 20;

QString text(const QByteArray &bytes, bool utf8Only)
{
    QByteArray b = bytes;
    if (b.startsWith("\xEF\xBB\xBF")) b.remove(0, 3);
    QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    const QString s = utf8.decode(b);
    if (utf8Only || !utf8.hasError()) return s;
    return QString::fromLatin1(b);
}

// One entry as written: a path (relative to the playlist's folder, or absolute) or a file:// URL
QString resolve(const QString &entry, const QDir &base)
{
    QString e = entry.trimmed();
    if (e.isEmpty()) return {};
    if (e.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) return QDir::cleanPath(QUrl(e).toLocalFile());
    static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]*://"));
    if (scheme.match(e).hasMatch()) return {};   // a web address: not played
    e.replace(u'\\', u'/');                       // written on Windows
    return QDir::cleanPath(QFileInfo(e).isAbsolute() ? e : base.absoluteFilePath(e));
}
}

QStringList read(const QString &file)
{
    QFile f(file);
    if (f.size() > kMaxSize || !f.open(QIODevice::ReadOnly)) return {};
    const QFileInfo info(file);
    const QDir base = info.absoluteDir();
    const QString suffix = info.suffix().toLower();
    const QString all = text(f.readAll(), suffix == QLatin1String("m3u8"));
    QStringList out;
    if (suffix == QLatin1String("pls")) {
        // File1=…, File2=…: in their numbers' order
        QMap<int, QString> entries;
        static const QRegularExpression line(QStringLiteral("^\\s*File(\\d+)\\s*=(.*)$"), QRegularExpression::CaseInsensitiveOption);
        for (const QString &l : all.split(u'\n')) {
            const auto m = line.match(l.trimmed());
            if (m.hasMatch()) entries.insert(m.captured(1).toInt(), m.captured(2));
        }
        for (const QString &e : std::as_const(entries))
            if (const QString p = resolve(e, base); !p.isEmpty()) out << p;
        return out;
    }
    for (const QString &l : all.split(u'\n')) {
        const QString t = l.trimmed();
        if (t.isEmpty() || t.startsWith(u'#')) continue;
        if (const QString p = resolve(t, base); !p.isEmpty()) out << p;
    }
    return out;
}

bool write(const QString &file, const QStringList &paths, const std::function<Info(const QString &)> &describe)
{
    const QDir base = QFileInfo(file).absoluteDir();
    // Relative inside the folder above the playlists' (the music folder), absolute elsewhere
    const QString music = QDir::cleanPath(base.absolutePath() + QStringLiteral("/..")) + u'/';
    QByteArray out = "#EXTM3U\n";
    for (const QString &p : paths) {
        if (describe) {
            const Info i = describe(p);
            if (!i.text.isEmpty()) out += QStringLiteral("#EXTINF:%1,%2\n").arg(i.seconds).arg(QString(i.text).replace(u'\n', u' ')).toUtf8();
        }
        out += (p.startsWith(music) ? base.relativeFilePath(p) : p).toUtf8() + '\n';
    }
    QDir().mkpath(base.absolutePath());
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(out);
    return f.commit();
}

QString name(const QString &file) { return QFileInfo(file).completeBaseName(); }
}
